#include "ui/SettingsDialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace rgba {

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
    resize(740, 470);

    connect(m_auth, &RetroAchievementsAuth::loginFinished,
            this, &SettingsDialog::onLoginFinished);

    auto* rootLayout = new QVBoxLayout(this);
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(12);

    m_sidebar = new QListWidget(this);
    m_sidebar->setFixedWidth(185);
    m_sidebar->addItem(QStringLiteral("RetroAchievements"));
    m_sidebar->addItem(QStringLiteral("Diretórios e BIOS"));
    m_sidebar->addItem(QStringLiteral("Áudio e Vídeo"));

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(createRetroAchievementsPage());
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

QWidget* SettingsDialog::createPathsAndBiosPage() {
    auto* page = new QWidget(this);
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

    m_isolatedSavesCheck = new QCheckBox(
        QStringLiteral("Usar pasta isolada de testes (protege seus saves .srm originais)"), gamesGroup);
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
    gamesForm->addRow(QStringLiteral("Saves (.srm):"), makeBrowseRow(m_savesDirEdit, m_savesDirBrowseBtn));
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

    return page;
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

    m_settings.romDir = m_romDirEdit->text().trimmed();
    m_settings.biosDir = m_biosDirEdit->text().trimmed();
    m_settings.useIsolatedPocSaves = m_isolatedSavesCheck->isChecked();
    m_settings.savesDir = m_savesDirEdit->text().trimmed();
    m_settings.retroArchBinary = m_retroArchBinEdit->text().trimmed();
    m_settings.mgbaCorePath = m_mgbaCoreEdit->text().trimmed();

    m_settings.videoDriver = m_videoDriverCombo->currentText();
    m_settings.defaultScale = m_defaultScaleCombo->currentData().toInt();
    m_settings.muteAudioOnStart = m_muteOnStartCheck->isChecked();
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
