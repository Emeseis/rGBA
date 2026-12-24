#include "ui/SettingsDialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFocusEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace rgba {

KeyCaptureButton::KeyCaptureButton(InputAction action, const QString& raKey, QWidget* parent)
    : QPushButton(parent), m_action(action), m_raKey(raKey) {
    setMinimumWidth(145);
    setFocusPolicy(Qt::StrongFocus);
    connect(this, &QPushButton::clicked, this, [this]() {
        if (!m_capturing) {
            startCapture();
        }
    });
    refreshLabel();
}

void KeyCaptureButton::setRetroArchKey(const QString& raKey) {
    m_raKey = raKey;
    refreshLabel();
}

void KeyCaptureButton::setConflictHighlight(bool hasConflict) {
    m_conflict = hasConflict;
    refreshLabel();
}

void KeyCaptureButton::startCapture() {
    m_capturing = true;
    setText(QStringLiteral("Pressione uma tecla..."));
    setStyleSheet(QStringLiteral("font-weight: bold; border: 1px solid #61afef;"));
    setFocus(Qt::MouseFocusReason);
}

void KeyCaptureButton::stopCapture() {
    if (!m_capturing) {
        return;
    }
    m_capturing = false;
    refreshLabel();
}

void KeyCaptureButton::refreshLabel() {
    setText(InputConfig::displayNameForRetroArchKey(m_raKey));
    if (m_conflict) {
        setStyleSheet(QStringLiteral("border: 1px solid #e06c75; color: #e06c75; font-weight: bold;"));
    } else {
        setStyleSheet(QString());
    }
}

bool KeyCaptureButton::event(QEvent* ev) {
    if (m_capturing && ev->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(ev);
        const int key = keyEvent->key();

        if (key == Qt::Key_Escape) {
            stopCapture();
            return true;
        }
        if (key == Qt::Key_Delete) {
            m_raKey = QStringLiteral("nul");
            stopCapture();
            emit keyChanged(m_action, m_raKey);
            return true;
        }

        const QString raName = InputConfig::qtKeyToRetroArchName(key);
        if (raName.isEmpty()) {
            return true;
        }
        if (InputConfig::isReservedHostKey(raName)) {
            stopCapture();
            emit reservedKeyAttempted(raName);
            return true;
        }

        m_raKey = raName;
        stopCapture();
        emit keyChanged(m_action, m_raKey);
        return true;
    }

    // Impede que Tab mova o foco para outro widget durante a captura
    if (m_capturing && ev->type() == QEvent::ShortcutOverride) {
        ev->accept();
        return true;
    }

    return QPushButton::event(ev);
}

void KeyCaptureButton::focusOutEvent(QFocusEvent* ev) {
    stopCapture();
    QPushButton::focusOutEvent(ev);
}

namespace {

QLabel* makeResponsiveLabel(QWidget* parent) {
    auto* label = new QLabel(parent);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return label;
}

QFormLayout* makeResponsiveForm(QWidget* parent) {
    auto* form = new QFormLayout(parent);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    return form;
}

QHBoxLayout* makeBrowseRow(QLineEdit* edit, QPushButton* browseBtn) {
    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(edit, 1);
    row->addWidget(browseBtn);
    return row;
}

} // namespace

SettingsDialog::SettingsDialog(const AppSettings& initialSettings,
                               int initialTab,
                               QWidget* parent)
    : QDialog(parent),
      m_settings(initialSettings),
      m_auth(new RetroAchievementsAuth(this)) {
    setWindowTitle(QStringLiteral("Configurações — rGBA"));
    resize(800, 560);

    connect(m_auth, &RetroAchievementsAuth::loginFinished,
            this, &SettingsDialog::onLoginFinished);

    auto* rootLayout = new QVBoxLayout(this);
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(12);

    m_sidebar = new QListWidget(this);
    m_sidebar->setFixedWidth(185);
    m_sidebar->addItem(QStringLiteral("RetroAchievements"));
    m_sidebar->addItem(QStringLiteral("Controles"));
    m_sidebar->addItem(QStringLiteral("Velocidade"));
    m_sidebar->addItem(QStringLiteral("Diretórios e BIOS"));
    m_sidebar->addItem(QStringLiteral("Áudio e Vídeo"));

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createRetroAchievementsPage());
    m_pages->addWidget(createControlsPage());
    m_pages->addWidget(createSpeedPage());
    m_pages->addWidget(createPathsAndBiosPage());
    m_pages->addWidget(createAudioVideoPage());

    connect(m_sidebar, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);

    bodyLayout->addWidget(m_sidebar);
    bodyLayout->addWidget(m_pages, 1);
    rootLayout->addLayout(bodyLayout, 1);

    m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    m_buttonBox->button(QDialogButtonBox::Save)->setText(QStringLiteral("Salvar"));
    m_buttonBox->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancelar"));
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &SettingsDialog::onSaveClicked);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    rootLayout->addWidget(m_buttonBox);

    const int safeTab = qBound(0, initialTab, m_sidebar->count() - 1);
    m_sidebar->setCurrentRow(safeTab);

    updateAuthStatusUi();
    updateControlConflicts();
    updateSpeedUiState();
    refreshBiosStatus();
    updateSavesInputState();
}

QWidget* SettingsDialog::createRetroAchievementsPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* modeGroup = new QGroupBox(QStringLiteral("Modo de conquistas"), page);
    auto* modeLayout = new QVBoxLayout(modeGroup);
    m_enableCheevosCheck = new QCheckBox(QStringLiteral("Ativar RetroAchievements nas partidas"), modeGroup);
    m_enableCheevosCheck->setChecked(m_settings.enableCheevos);
    m_hardcoreCheck = new QCheckBox(
        QStringLiteral("Modo Hardcore (bloqueia save states, rewind e cheats)"), modeGroup);
    m_hardcoreCheck->setChecked(m_settings.hardcoreMode);
    modeLayout->addWidget(m_enableCheevosCheck);
    modeLayout->addWidget(m_hardcoreCheck);
    layout->addWidget(modeGroup);

    auto* accountGroup = new QGroupBox(QStringLiteral("Conta RetroAchievements"), page);
    auto* form = makeResponsiveForm(accountGroup);

    m_usernameEdit = new QLineEdit(m_settings.cheevosUsername, accountGroup);
    m_usernameEdit->setPlaceholderText(QStringLiteral("Seu nome de usuário no RetroAchievements"));

    m_passwordEdit = new QLineEdit(accountGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(
        QStringLiteral("Senha (usada apenas para gerar o token; não é salva em disco)"));

    form->addRow(QStringLiteral("Usuário:"), m_usernameEdit);
    form->addRow(QStringLiteral("Senha:"), m_passwordEdit);

    auto* actionRow = new QHBoxLayout();
    m_testLoginBtn = new QPushButton(QStringLiteral("Testar login"), accountGroup);
    m_logoutBtn = new QPushButton(QStringLiteral("Desconectar"), accountGroup);
    connect(m_testLoginBtn, &QPushButton::clicked, this, &SettingsDialog::onTestLoginClicked);
    connect(m_logoutBtn, &QPushButton::clicked, this, &SettingsDialog::onLogoutClicked);
    actionRow->addWidget(m_testLoginBtn);
    actionRow->addWidget(m_logoutBtn);
    actionRow->addStretch(1);
    form->addRow(QString(), actionRow);

    m_authStatusLabel = makeResponsiveLabel(accountGroup);
    form->addRow(QStringLiteral("Status:"), m_authStatusLabel);

    layout->addWidget(accountGroup);

    auto* noteLabel = makeResponsiveLabel(page);
    noteLabel->setText(
        QStringLiteral("As alterações de conta entram em vigor ao abrir ou reabrir uma ROM. "
                       "Apenas o usuário e o token de sessão ficam salvos localmente (permissão 0600)."));
    layout->addWidget(noteLabel);
    layout->addStretch(1);

    return page;
}

QWidget* SettingsDialog::createControlsPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* kbGroup = new QGroupBox(QStringLiteral("Mapeamento do teclado (clique para alterar · Esc cancela · Del limpa)"), page);
    auto* grid = new QGridLayout(kbGroup);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(6);

    const QList<InputAction> actions = InputConfig::allActions();
    const int half = (actions.size() + 1) / 2;

    for (int i = 0; i < actions.size(); ++i) {
        const InputAction action = actions[i];
        const int colGroup = (i < half) ? 0 : 1;
        const int row = (i < half) ? i : (i - half);

        auto* lbl = new QLabel(InputConfig::actionLabel(action) + QLatin1Char(':'), kbGroup);
        auto* btn = new KeyCaptureButton(action, m_settings.input.keyFor(action), kbGroup);
        m_keyButtons.insert(action, btn);

        connect(btn, &KeyCaptureButton::keyChanged, this,
                [this](InputAction act, const QString& raKey) {
                    m_settings.input.setKey(act, raKey);
                    updateControlConflicts();
                });
        connect(btn, &KeyCaptureButton::reservedKeyAttempted, this,
                [this](const QString& raKey) {
                    m_controlsWarningLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
                    m_controlsWarningLabel->setText(
                        QStringLiteral("A tecla %1 é reservada para atalhos da janela do rGBA.")
                            .arg(InputConfig::displayNameForRetroArchKey(raKey)));
                });

        grid->addWidget(lbl, row, colGroup * 2);
        grid->addWidget(btn, row, colGroup * 2 + 1);
    }

    auto* kbFooter = new QHBoxLayout();
    auto* restoreBtn = new QPushButton(QStringLiteral("Restaurar padrões"), kbGroup);
    connect(restoreBtn, &QPushButton::clicked, this, &SettingsDialog::restoreDefaultControls);
    kbFooter->addWidget(restoreBtn);
    kbFooter->addStretch(1);
    grid->addLayout(kbFooter, half, 0, 1, 4);

    layout->addWidget(kbGroup);

    m_controlsWarningLabel = makeResponsiveLabel(page);
    layout->addWidget(m_controlsWarningLabel);

    auto* padGroup = new QGroupBox(QStringLiteral("Controle físico (gamepad)"), page);
    auto* padForm = makeResponsiveForm(padGroup);

    m_gamepadEnabledCheck = new QCheckBox(
        QStringLiteral("Habilitar controle físico com detecção automática (Xbox, DualSense, 8BitDo, etc.)"),
        padGroup);
    m_gamepadEnabledCheck->setChecked(m_settings.input.gamepadEnabled);

    m_gamepadIndexSpin = new QSpinBox(padGroup);
    m_gamepadIndexSpin->setRange(0, 7);
    m_gamepadIndexSpin->setValue(m_settings.input.gamepadIndex);
    m_gamepadIndexSpin->setEnabled(m_settings.input.gamepadEnabled);
    connect(m_gamepadEnabledCheck, &QCheckBox::toggled, m_gamepadIndexSpin, &QWidget::setEnabled);

    padForm->addRow(QString(), m_gamepadEnabledCheck);
    padForm->addRow(QStringLiteral("Índice do controle (Jogador 1):"), m_gamepadIndexSpin);
    layout->addWidget(padGroup);

    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::createSpeedPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* baseGroup = new QGroupBox(QStringLiteral("Velocidade normal (FPS alvo)"), page);
    auto* baseLayout = new QVBoxLayout(baseGroup);

    m_nativeSpeedRadio = new QRadioButton(
        QStringLiteral("Velocidade original do GBA (1× ≈ 59,73 FPS)"), baseGroup);
    m_customSpeedRadio = new QRadioButton(
        QStringLiteral("FPS alvo personalizado (separado do avanço rápido)"), baseGroup);
    m_nativeSpeedRadio->setChecked(!m_settings.useCustomBaseFps);
    m_customSpeedRadio->setChecked(m_settings.useCustomBaseFps);

    connect(m_nativeSpeedRadio, &QRadioButton::toggled, this, &SettingsDialog::updateSpeedUiState);
    connect(m_customSpeedRadio, &QRadioButton::toggled, this, &SettingsDialog::updateSpeedUiState);

    baseLayout->addWidget(m_nativeSpeedRadio);
    baseLayout->addWidget(m_customSpeedRadio);

    auto* fpsRow = new QHBoxLayout();
    fpsRow->setContentsMargins(24, 4, 0, 4);
    m_targetBaseFpsSpin = new QSpinBox(baseGroup);
    m_targetBaseFpsSpin->setRange(61, 600);
    m_targetBaseFpsSpin->setSuffix(QStringLiteral(" FPS"));
    m_targetBaseFpsSpin->setValue(qMax(61, m_settings.targetBaseFps));
    connect(m_targetBaseFpsSpin, &QSpinBox::valueChanged, this, &SettingsDialog::updateSpeedUiState);

    m_targetBasePercentLabel = new QLabel(baseGroup);
    fpsRow->addWidget(new QLabel(QStringLiteral("Alvo:"), baseGroup));
    fpsRow->addWidget(m_targetBaseFpsSpin);
    fpsRow->addWidget(m_targetBasePercentLabel);
    fpsRow->addStretch(1);
    baseLayout->addLayout(fpsRow);

    auto* presetsRow = new QHBoxLayout();
    presetsRow->setContentsMargins(24, 0, 0, 4);
    presetsRow->addWidget(new QLabel(QStringLiteral("Atalhos:"), baseGroup));
    const QList<int> presets = {90, 120, 180, 240};
    for (int fps : presets) {
        auto* pBtn = new QPushButton(QStringLiteral("%1 FPS").arg(fps), baseGroup);
        pBtn->setMaximumWidth(78);
        connect(pBtn, &QPushButton::clicked, this, [this, fps]() {
            m_customSpeedRadio->setChecked(true);
            m_targetBaseFpsSpin->setValue(fps);
        });
        presetsRow->addWidget(pBtn);
    }
    presetsRow->addStretch(1);
    baseLayout->addLayout(presetsRow);

    layout->addWidget(baseGroup);

    auto* ffGroup = new QGroupBox(QStringLiteral("Avanço rápido (Espaço / Tab)"), page);
    auto* ffForm = makeResponsiveForm(ffGroup);

    m_ffUnlimitedCheck = new QCheckBox(
        QStringLiteral("Velocidade ilimitada (máximo suportado pela CPU)"), ffGroup);
    m_ffUnlimitedCheck->setChecked(m_settings.fastForwardLimitFps == 0);
    connect(m_ffUnlimitedCheck, &QCheckBox::toggled, this, &SettingsDialog::updateSpeedUiState);

    m_ffLimitFpsSpin = new QSpinBox(ffGroup);
    m_ffLimitFpsSpin->setRange(60, 2000);
    m_ffLimitFpsSpin->setSuffix(QStringLiteral(" FPS"));
    m_ffLimitFpsSpin->setValue(m_settings.fastForwardLimitFps > 0 ? m_settings.fastForwardLimitFps : 300);

    ffForm->addRow(QString(), m_ffUnlimitedCheck);
    ffForm->addRow(QStringLiteral("Limite do avanço rápido:"), m_ffLimitFpsSpin);

    m_showFpsCounterCheck = new QCheckBox(
        QStringLiteral("Exibir contador de FPS de emulação na tela do jogo"), ffGroup);
    m_showFpsCounterCheck->setChecked(m_settings.showFpsCounter);
    ffForm->addRow(QString(), m_showFpsCounterCheck);

    layout->addWidget(ffGroup);

    m_speedNoteLabel = makeResponsiveLabel(page);
    layout->addWidget(m_speedNoteLabel);
    layout->addStretch(1);

    return page;
}

QWidget* SettingsDialog::createPathsAndBiosPage() {
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* page = new QWidget(scroll);
    auto* layout = new QVBoxLayout(page);

    auto* gamesGroup = new QGroupBox(QStringLiteral("Pastas de jogos, BIOS e saves"), page);
    auto* gamesForm = makeResponsiveForm(gamesGroup);

    m_romDirEdit = new QLineEdit(m_settings.romDir, gamesGroup);
    auto* romBrowse = new QPushButton(QStringLiteral("Procurar..."), gamesGroup);
    connect(romBrowse, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Selecionar pasta de ROMs GBA"), m_romDirEdit->text());
        if (!dir.isEmpty()) {
            m_romDirEdit->setText(dir);
        }
    });
    gamesForm->addRow(QStringLiteral("ROMs GBA:"), makeBrowseRow(m_romDirEdit, romBrowse));

    m_biosDirEdit = new QLineEdit(m_settings.biosDir, gamesGroup);
    connect(m_biosDirEdit, &QLineEdit::textChanged, this, &SettingsDialog::refreshBiosStatus);
    auto* biosBrowse = new QPushButton(QStringLiteral("Procurar..."), gamesGroup);
    connect(biosBrowse, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Selecionar pasta de BIOS"), m_biosDirEdit->text());
        if (!dir.isEmpty()) {
            m_biosDirEdit->setText(dir);
        }
    });
    gamesForm->addRow(QStringLiteral("Pasta de BIOS:"), makeBrowseRow(m_biosDirEdit, biosBrowse));

    m_biosStatusLabel = makeResponsiveLabel(gamesGroup);
    gamesForm->addRow(QString(), m_biosStatusLabel);

    m_useBiosCheck = new QCheckBox(
        QStringLiteral("Usar BIOS oficial de GBA quando disponível (mgba_use_bios)"), gamesGroup);
    m_useBiosCheck->setChecked(m_settings.useBios);
    gamesForm->addRow(QString(), m_useBiosCheck);

    m_skipBiosIntroCheck = new QCheckBox(
        QStringLiteral("Pular animação inicial da BIOS em todos os jogos (mgba_skip_bios)"), gamesGroup);
    m_skipBiosIntroCheck->setChecked(m_settings.skipBiosIntro);
    gamesForm->addRow(QString(), m_skipBiosIntroCheck);

    m_skipBiosPatternsEdit = new QLineEdit(
        m_settings.skipBiosRomPatterns.join(QStringLiteral(", ")), gamesGroup);
    m_skipBiosPatternsEdit->setPlaceholderText(QStringLiteral("Ex.: Professor Oak, FireRed Hack"));
    gamesForm->addRow(QStringLiteral("Exceções p/ pular BIOS:"), m_skipBiosPatternsEdit);

    m_isolatedSavesCheck = new QCheckBox(
        QStringLiteral("Usar pasta isolada de testes (desmarque para usar sua pasta definitiva de .srm)"),
        gamesGroup);
    m_isolatedSavesCheck->setChecked(m_settings.useIsolatedPocSaves);
    connect(m_isolatedSavesCheck, &QCheckBox::toggled, this, &SettingsDialog::updateSavesInputState);
    gamesForm->addRow(QString(), m_isolatedSavesCheck);

    m_savesDirEdit = new QLineEdit(m_settings.savesDir, gamesGroup);
    m_savesDirBrowseBtn = new QPushButton(QStringLiteral("Procurar..."), gamesGroup);
    connect(m_savesDirBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Selecionar pasta de saves (.srm)"), m_savesDirEdit->text());
        if (!dir.isEmpty()) {
            m_savesDirEdit->setText(dir);
        }
    });
    auto* openSavesBtn = new QPushButton(QStringLiteral("Abrir pasta"), gamesGroup);
    connect(openSavesBtn, &QPushButton::clicked, this, [this]() {
        AppSettings tmp = m_settings;
        tmp.useIsolatedPocSaves = m_isolatedSavesCheck->isChecked();
        tmp.savesDir = m_savesDirEdit->text().trimmed();
        const QString target = tmp.effectiveSavesDir();
        QDir().mkpath(target);
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    });
    auto* savesRow = new QHBoxLayout();
    savesRow->setContentsMargins(0, 0, 0, 0);
    savesRow->addWidget(m_savesDirEdit, 1);
    savesRow->addWidget(m_savesDirBrowseBtn);
    savesRow->addWidget(openSavesBtn);
    gamesForm->addRow(QStringLiteral("Saves (.srm):"), savesRow);

    m_autoBackupSavesCheck = new QCheckBox(
        QStringLiteral("Criar backup automático do .srm antes de abrir o jogo (mantém últimos 3)"),
        gamesGroup);
    m_autoBackupSavesCheck->setChecked(m_settings.autoBackupSaves);
    gamesForm->addRow(QString(), m_autoBackupSavesCheck);

    layout->addWidget(gamesGroup);

    auto* engineGroup = new QGroupBox(QStringLiteral("Motor RetroArch e núcleo mGBA"), page);
    auto* engineForm = makeResponsiveForm(engineGroup);

    m_retroArchBinEdit = new QLineEdit(m_settings.retroArchBinary, engineGroup);
    auto* raBrowse = new QPushButton(QStringLiteral("Procurar..."), engineGroup);
    connect(raBrowse, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, QStringLiteral("Selecionar executável do RetroArch"), m_retroArchBinEdit->text());
        if (!file.isEmpty()) {
            m_retroArchBinEdit->setText(file);
        }
    });
    engineForm->addRow(QStringLiteral("RetroArch:"), makeBrowseRow(m_retroArchBinEdit, raBrowse));

    m_mgbaCoreEdit = new QLineEdit(m_settings.mgbaCorePath, engineGroup);
    auto* coreBrowse = new QPushButton(QStringLiteral("Procurar..."), engineGroup);
    connect(coreBrowse, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this,
            QStringLiteral("Selecionar núcleo mgba_libretro"),
            m_mgbaCoreEdit->text(),
            QStringLiteral("Núcleos Libretro (*.so *.dll);;Todos os arquivos (*)"));
        if (!file.isEmpty()) {
            m_mgbaCoreEdit->setText(file);
        }
    });
    engineForm->addRow(QStringLiteral("Núcleo mGBA:"), makeBrowseRow(m_mgbaCoreEdit, coreBrowse));
    layout->addWidget(engineGroup);
    layout->addStretch(1);

    scroll->setWidget(page);
    return scroll;
}

QWidget* SettingsDialog::createAudioVideoPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* avGroup = new QGroupBox(QStringLiteral("Apresentação e áudio"), page);
    auto* form = makeResponsiveForm(avGroup);

    m_videoDriverCombo = new QComboBox(avGroup);
#ifdef Q_OS_WIN
    m_videoDriverCombo->addItems({QStringLiteral("d3d11"), QStringLiteral("glcore"), QStringLiteral("vulkan")});
#else
    m_videoDriverCombo->addItems({QStringLiteral("glcore"), QStringLiteral("gl"), QStringLiteral("vulkan")});
#endif
    const int idx = m_videoDriverCombo->findText(m_settings.videoDriver);
    if (idx >= 0) {
        m_videoDriverCombo->setCurrentIndex(idx);
    }
    form->addRow(QStringLiteral("Driver de vídeo:"), m_videoDriverCombo);

    m_defaultScaleCombo = new QComboBox(avGroup);
    m_defaultScaleCombo->addItem(QStringLiteral("Automática (5× se couber, senão 3×)"), 0);
    for (int scale = 1; scale <= 5; ++scale) {
        m_defaultScaleCombo->addItem(
            QStringLiteral("%1× (%2 × %3)").arg(scale).arg(240 * scale).arg(160 * scale), scale);
    }
    const int scaleIdx = m_defaultScaleCombo->findData(m_settings.defaultScale);
    if (scaleIdx >= 0) {
        m_defaultScaleCombo->setCurrentIndex(scaleIdx);
    }
    form->addRow(QStringLiteral("Escala inicial:"), m_defaultScaleCombo);

    m_muteOnStartCheck = new QCheckBox(QStringLiteral("Iniciar partidas com o som desligado (mudo)"), avGroup);
    m_muteOnStartCheck->setChecked(m_settings.muteAudioOnStart);
    form->addRow(QString(), m_muteOnStartCheck);

    layout->addWidget(avGroup);
    layout->addStretch(1);

    return page;
}

void SettingsDialog::onTestLoginClicked() {
    m_saveAfterAuth = false;
    const QString user = m_usernameEdit->text().trimmed();
    const QString pass = m_passwordEdit->text();

    if (!pass.isEmpty()) {
        setAuthControlsBusy(true);
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(QStringLiteral("Autenticando no RetroAchievements..."));
        m_auth->loginWithPassword(user, pass);
        return;
    }

    if (m_settings.hasCheevosCredentials()
        && user.compare(m_settings.cheevosUsername, Qt::CaseInsensitive) == 0) {
        setAuthControlsBusy(true);
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(QStringLiteral("Verificando token salvo no RetroAchievements..."));
        m_auth->verifyToken(m_settings.cheevosUsername, m_settings.cheevosToken);
        return;
    }

    m_authStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
    m_authStatusLabel->setText(QStringLiteral("Informe usuário e senha para testar o login."));
}

void SettingsDialog::onLogoutClicked() {
    m_settings.cheevosUsername.clear();
    m_settings.cheevosToken.clear();
    m_usernameEdit->clear();
    m_passwordEdit->clear();
    updateAuthStatusUi();
}

void SettingsDialog::onLoginFinished(const LoginResult& result) {
    setAuthControlsBusy(false);

    if (!result.success) {
        m_saveAfterAuth = false;
        m_authStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
        m_authStatusLabel->setText(QStringLiteral("Falha no login: %1").arg(result.errorMessage));
        return;
    }

    m_settings.cheevosUsername = result.user;
    m_settings.cheevosToken = result.token;
    m_usernameEdit->setText(result.user);
    m_passwordEdit->clear();
    m_logoutBtn->setEnabled(true);

    m_authStatusLabel->setStyleSheet(QStringLiteral("color: #4ec970; font-weight: bold;"));
    m_authStatusLabel->setText(
        QStringLiteral("Login validado! Usuário: %1 · %2 pts Hardcore (token pronto para salvar).")
            .arg(result.user)
            .arg(result.hardcoreScore));

    if (m_saveAfterAuth) {
        m_saveAfterAuth = false;
        applyUiToSettings();
        accept();
    }
}

void SettingsDialog::onSaveClicked() {
    // Bloqueia salvamento se houver teclas duplicadas em Controles
    if (!m_settings.input.findConflicts().isEmpty()) {
        m_sidebar->setCurrentRow(TabControls);
        updateControlConflicts();
        return;
    }

    const QString typedUser = m_usernameEdit->text().trimmed();
    const QString typedPass = m_passwordEdit->text();

    // Se o usuario digitou uma senha nova e clicou direto em Salvar, valida e troca pelo token antes.
    if (!typedPass.isEmpty()) {
        m_saveAfterAuth = true;
        setAuthControlsBusy(true);
        m_sidebar->setCurrentRow(TabRetroAchievements);
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(QStringLiteral("Validando login antes de salvar..."));
        m_auth->loginWithPassword(typedUser, typedPass);
        return;
    }

    // Se o nome de usuario foi apagado, limpa tambem o token salvo
    if (typedUser.isEmpty()) {
        m_settings.cheevosUsername.clear();
        m_settings.cheevosToken.clear();
    } else if (typedUser.compare(m_settings.cheevosUsername, Qt::CaseInsensitive) != 0) {
        m_sidebar->setCurrentRow(TabRetroAchievements);
        m_authStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
        m_authStatusLabel->setText(
            QStringLiteral("Você alterou o usuário. Digite a senha para autenticar a nova conta."));
        return;
    }

    applyUiToSettings();
    accept();
}

void SettingsDialog::applyUiToSettings() {
    m_settings.enableCheevos = m_enableCheevosCheck->isChecked();
    m_settings.hardcoreMode = m_hardcoreCheck->isChecked();

    m_settings.input.gamepadEnabled = m_gamepadEnabledCheck->isChecked();
    m_settings.input.gamepadIndex = m_gamepadIndexSpin->value();

    m_settings.useCustomBaseFps = m_customSpeedRadio->isChecked();
    m_settings.targetBaseFps = m_targetBaseFpsSpin->value();
    m_settings.fastForwardLimitFps = m_ffUnlimitedCheck->isChecked() ? 0 : m_ffLimitFpsSpin->value();
    m_settings.showFpsCounter = m_showFpsCounterCheck->isChecked();

    m_settings.romDir = m_romDirEdit->text().trimmed();
    m_settings.biosDir = m_biosDirEdit->text().trimmed();
    m_settings.useBios = m_useBiosCheck->isChecked();
    m_settings.skipBiosIntro = m_skipBiosIntroCheck->isChecked();
    m_settings.skipBiosRomPatterns.clear();
    for (const QString& part : m_skipBiosPatternsEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            m_settings.skipBiosRomPatterns.append(trimmed);
        }
    }
    m_settings.useIsolatedPocSaves = m_isolatedSavesCheck->isChecked();
    m_settings.autoBackupSaves = m_autoBackupSavesCheck->isChecked();
    m_settings.savesDir = m_savesDirEdit->text().trimmed();
    m_settings.retroArchBinary = m_retroArchBinEdit->text().trimmed();
    m_settings.mgbaCorePath = m_mgbaCoreEdit->text().trimmed();

    m_settings.videoDriver = m_videoDriverCombo->currentText();
    m_settings.defaultScale = m_defaultScaleCombo->currentData().toInt();
    m_settings.muteAudioOnStart = m_muteOnStartCheck->isChecked();
}

void SettingsDialog::updateControlConflicts() {
    const auto conflicts = m_settings.input.findConflicts();

    for (auto it = m_keyButtons.cbegin(); it != m_keyButtons.cend(); ++it) {
        const QString key = m_settings.input.keyFor(it.key()).toLower();
        it.value()->setConflictHighlight(conflicts.contains(key));
    }

    if (conflicts.isEmpty()) {
        m_controlsWarningLabel->setStyleSheet(QString());
        m_controlsWarningLabel->setText(
            QStringLiteral("Nenhum conflito de teclas detectado. Alterações valem ao reabrir a ROM."));
        return;
    }

    QStringList parts;
    for (auto it = conflicts.cbegin(); it != conflicts.cend(); ++it) {
        QStringList names;
        for (InputAction act : it.value()) {
            names.append(InputConfig::actionLabel(act));
        }
        parts.append(QStringLiteral("%1 (%2)")
                         .arg(InputConfig::displayNameForRetroArchKey(it.key()),
                              names.join(QStringLiteral(" / "))));
    }
    m_controlsWarningLabel->setStyleSheet(QStringLiteral("color: #e06c75; font-weight: bold;"));
    m_controlsWarningLabel->setText(
        QStringLiteral("Conflito de teclas: %1. Resolva antes de salvar.").arg(parts.join(QStringLiteral("; "))));
}

void SettingsDialog::restoreDefaultControls() {
    m_settings.input = InputConfig::defaults();
    for (auto it = m_keyButtons.cbegin(); it != m_keyButtons.cend(); ++it) {
        it.value()->setRetroArchKey(m_settings.input.keyFor(it.key()));
    }
    m_gamepadEnabledCheck->setChecked(m_settings.input.gamepadEnabled);
    m_gamepadIndexSpin->setValue(m_settings.input.gamepadIndex);
    updateControlConflicts();
}

void SettingsDialog::updateSpeedUiState() {
    const bool custom = m_customSpeedRadio->isChecked();
    m_targetBaseFpsSpin->setEnabled(custom);
    m_ffLimitFpsSpin->setEnabled(!m_ffUnlimitedCheck->isChecked());

    const int fps = m_targetBaseFpsSpin->value();
    const int percent = qRound((static_cast<double>(fps) / 59.7275) * 100.0);
    m_targetBasePercentLabel->setText(QStringLiteral("(~%1% do GBA)").arg(percent));

    if (custom) {
#if defined(Q_OS_LINUX)
        m_speedNoteLabel->setText(
            QStringLiteral("No Linux, o FPS alvo personalizado usa o limitador GLX/EGL embutido no rGBA "
                           "(selecionando glcore se Vulkan estiver ativo) e mantém Espaço/Tab livres para "
                           "avanço rápido ilimitado. Alterações valem ao abrir/reabrir a ROM."));
#else
        m_speedNoteLabel->setText(
            QStringLiteral("No Windows, o limitador de velocidade base personalizado será ativado na etapa W3."));
#endif
    } else {
        m_speedNoteLabel->setText(
            QStringLiteral("Usa o relógio nativo exato do GBA (~59,73 FPS) com Espaço/Tab para avanço rápido."));
    }
}

void SettingsDialog::updateAuthStatusUi() {
    if (m_settings.hasCheevosCredentials()) {
        m_authStatusLabel->setStyleSheet(QStringLiteral("color: #4ec970;"));
        m_authStatusLabel->setText(
            QStringLiteral("Conectado como %1 (token salvo localmente).").arg(m_settings.cheevosUsername));
        m_logoutBtn->setEnabled(true);
    } else {
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(QStringLiteral("Nenhuma conta conectada."));
        m_logoutBtn->setEnabled(false);
    }
}

void SettingsDialog::setAuthControlsBusy(bool busy) {
    m_testLoginBtn->setEnabled(!busy);
    m_logoutBtn->setEnabled(!busy && m_settings.hasCheevosCredentials());
    m_usernameEdit->setEnabled(!busy);
    m_passwordEdit->setEnabled(!busy);
    m_buttonBox->button(QDialogButtonBox::Save)->setEnabled(!busy);
}

void SettingsDialog::refreshBiosStatus() {
    QString msg;
    const bool valid = AppSettings::verifyOfficialGbaBios(m_biosDirEdit->text().trimmed(), &msg);
    m_biosStatusLabel->setStyleSheet(valid ? QStringLiteral("color: #4ec970;") : QString());
    m_biosStatusLabel->setText(msg);
}

void SettingsDialog::updateSavesInputState() {
    const bool isolated = m_isolatedSavesCheck->isChecked();
    m_savesDirEdit->setEnabled(!isolated);
    m_savesDirBrowseBtn->setEnabled(!isolated);
}

} // namespace rgba
