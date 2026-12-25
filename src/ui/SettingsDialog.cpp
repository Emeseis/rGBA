#include "ui/SettingsDialog.hpp"
#include "ui/GameVolumeControl.hpp"
#include "config/AppPaths.hpp"
#include "retroarch/VideoDrivers.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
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
    setText(tr("Press a key..."));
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

    // Prevent Tab from moving dialog focus while capturing a key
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
    setWindowTitle(tr("Settings — rGBA"));
    resize(800, 560);

    connect(m_auth, &RetroAchievementsAuth::loginFinished,
            this, &SettingsDialog::onLoginFinished);

    auto* rootLayout = new QVBoxLayout(this);
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(12);

    m_sidebar = new QListWidget(this);
    m_sidebar->setFixedWidth(185);
    m_sidebar->addItem(tr("RetroAchievements"));
    m_sidebar->addItem(tr("Controls"));
    m_sidebar->addItem(tr("Speed"));
    m_sidebar->addItem(tr("Paths & BIOS"));
    m_sidebar->addItem(tr("Audio & Video"));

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
    m_buttonBox->button(QDialogButtonBox::Save)->setText(tr("Save"));
    m_buttonBox->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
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

    auto* modeGroup = new QGroupBox(tr("Achievement mode"), page);
    auto* modeLayout = new QVBoxLayout(modeGroup);
    m_enableCheevosCheck = new QCheckBox(tr("Enable RetroAchievements during gameplay"), modeGroup);
    m_enableCheevosCheck->setChecked(m_settings.enableCheevos);
    m_hardcoreCheck = new QCheckBox(
        tr("Hardcore mode (blocks save states, rewind, and cheats)"), modeGroup);
    m_hardcoreCheck->setChecked(m_settings.hardcoreMode);
    modeLayout->addWidget(m_enableCheevosCheck);
    modeLayout->addWidget(m_hardcoreCheck);
    auto* soundRow = new QHBoxLayout;
    m_achievementSoundCheck = new QCheckBox(tr("Play sound when an achievement is unlocked"), modeGroup);
    m_achievementSoundCheck->setObjectName(QStringLiteral("achievementSound"));
    m_achievementSoundCheck->setChecked(m_settings.achievementSound);
    auto* preview = new QPushButton(tr("Test unlock sound"), modeGroup);
    preview->setObjectName(QStringLiteral("testUnlockSound"));
    preview->setAutoDefault(false);
    connect(preview, &QPushButton::clicked, this, &SettingsDialog::testUnlockSoundRequested);
    soundRow->addWidget(m_achievementSoundCheck);
    soundRow->addStretch();
    soundRow->addWidget(preview);
    modeLayout->addLayout(soundRow);
    layout->addWidget(modeGroup);

    auto* accountGroup = new QGroupBox(tr("RetroAchievements account"), page);
    auto* form = makeResponsiveForm(accountGroup);

    m_usernameEdit = new QLineEdit(m_settings.cheevosUsername, accountGroup);
    m_usernameEdit->setPlaceholderText(tr("Your RetroAchievements username"));

    m_passwordEdit = new QLineEdit(accountGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(
        tr("Password (used only to obtain a token; never saved to disk)"));

    form->addRow(tr("Username:"), m_usernameEdit);
    form->addRow(tr("Password:"), m_passwordEdit);

    auto* actionRow = new QHBoxLayout();
    m_testLoginBtn = new QPushButton(tr("Test login"), accountGroup);
    m_logoutBtn = new QPushButton(tr("Disconnect"), accountGroup);
    connect(m_testLoginBtn, &QPushButton::clicked, this, &SettingsDialog::onTestLoginClicked);
    connect(m_logoutBtn, &QPushButton::clicked, this, &SettingsDialog::onLogoutClicked);
    actionRow->addWidget(m_testLoginBtn);
    actionRow->addWidget(m_logoutBtn);
    actionRow->addStretch(1);
    form->addRow(QString(), actionRow);

    m_authStatusLabel = makeResponsiveLabel(accountGroup);
    form->addRow(tr("Status:"), m_authStatusLabel);

    layout->addWidget(accountGroup);

    auto* noteLabel = makeResponsiveLabel(page);
    noteLabel->setText(
        tr("Account changes take effect when opening or reopening a ROM. "
           "Only your username and session token are stored locally (0600 permissions)."));
    layout->addWidget(noteLabel);
    layout->addStretch(1);

    return page;
}

QWidget* SettingsDialog::createControlsPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* kbGroup = new QGroupBox(
        tr("Keyboard mapping (click to change · Esc cancels · Del clears)"), page);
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
                        tr("Key %1 is reserved for rGBA host window shortcuts.")
                            .arg(InputConfig::displayNameForRetroArchKey(raKey)));
                });

        grid->addWidget(lbl, row, colGroup * 2);
        grid->addWidget(btn, row, colGroup * 2 + 1);
    }

    auto* kbFooter = new QHBoxLayout();
    auto* restoreBtn = new QPushButton(tr("Restore defaults"), kbGroup);
    connect(restoreBtn, &QPushButton::clicked, this, &SettingsDialog::restoreDefaultControls);
    kbFooter->addWidget(restoreBtn);
    kbFooter->addStretch(1);
    grid->addLayout(kbFooter, half, 0, 1, 4);

    layout->addWidget(kbGroup);

    m_controlsWarningLabel = makeResponsiveLabel(page);
    layout->addWidget(m_controlsWarningLabel);

    auto* padGroup = new QGroupBox(tr("Physical controller (gamepad)"), page);
    auto* padForm = makeResponsiveForm(padGroup);

    m_gamepadEnabledCheck = new QCheckBox(
        tr("Enable physical controller autoconfig (Xbox, DualSense, 8BitDo, etc.)"), padGroup);
    m_gamepadEnabledCheck->setChecked(m_settings.input.gamepadEnabled);

    m_gamepadIndexSpin = new QSpinBox(padGroup);
    m_gamepadIndexSpin->setRange(0, 7);
    m_gamepadIndexSpin->setValue(m_settings.input.gamepadIndex);
    m_gamepadIndexSpin->setEnabled(m_settings.input.gamepadEnabled);
    connect(m_gamepadEnabledCheck, &QCheckBox::toggled, m_gamepadIndexSpin, &QWidget::setEnabled);

    padForm->addRow(QString(), m_gamepadEnabledCheck);
    padForm->addRow(tr("Controller index (Player 1):"), m_gamepadIndexSpin);
    layout->addWidget(padGroup);

    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::createSpeedPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* baseGroup = new QGroupBox(tr("Base speed (target FPS)"), page);
    auto* baseLayout = new QVBoxLayout(baseGroup);

    m_nativeSpeedRadio = new QRadioButton(tr("Original GBA speed (1× ≈ 59.73 FPS)"), baseGroup);
    m_customSpeedRadio = new QRadioButton(
        tr("Custom target FPS (separate from fast-forward)"), baseGroup);
    m_nativeSpeedRadio->setChecked(!m_settings.useCustomBaseFps);
    m_customSpeedRadio->setObjectName(QStringLiteral("customSpeed"));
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
    fpsRow->addWidget(new QLabel(tr("Target:"), baseGroup));
    fpsRow->addWidget(m_targetBaseFpsSpin);
    fpsRow->addWidget(m_targetBasePercentLabel);
    fpsRow->addStretch(1);
    baseLayout->addLayout(fpsRow);

    auto* presetsRow = new QHBoxLayout();
    presetsRow->setContentsMargins(24, 0, 0, 4);
    presetsRow->addWidget(new QLabel(tr("Presets:"), baseGroup));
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

    auto* ffGroup = new QGroupBox(tr("Fast-forward (Space / Tab)"), page);
    auto* ffForm = makeResponsiveForm(ffGroup);

    m_ffUnlimitedCheck = new QCheckBox(tr("Unlimited speed (maximum CPU speed)"), ffGroup);
    m_ffUnlimitedCheck->setChecked(m_settings.fastForwardLimitFps == 0);
    connect(m_ffUnlimitedCheck, &QCheckBox::toggled, this, &SettingsDialog::updateSpeedUiState);

    m_ffLimitFpsSpin = new QSpinBox(ffGroup);
    m_ffLimitFpsSpin->setRange(60, 2000);
    m_ffLimitFpsSpin->setSuffix(QStringLiteral(" FPS"));
    m_ffLimitFpsSpin->setValue(m_settings.fastForwardLimitFps > 0 ? m_settings.fastForwardLimitFps : 300);

    ffForm->addRow(QString(), m_ffUnlimitedCheck);
    ffForm->addRow(tr("Fast-forward FPS limit:"), m_ffLimitFpsSpin);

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

    auto* gamesGroup = new QGroupBox(tr("Games"), page);
    auto* gamesForm = makeResponsiveForm(gamesGroup);

    m_romDirEdit = new QLineEdit(m_settings.romDir, gamesGroup);
    auto* romBrowse = new QPushButton(tr("Browse..."), gamesGroup);
    connect(romBrowse, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select GBA ROMs directory"), m_romDirEdit->text());
        if (!dir.isEmpty()) {
            m_romDirEdit->setText(dir);
        }
    });
    gamesForm->addRow(tr("GBA ROMs:"), makeBrowseRow(m_romDirEdit, romBrowse));

    layout->addWidget(gamesGroup);

    auto* savesGroup = new QGroupBox(tr("Save files"), page);
    auto* savesLayout = new QVBoxLayout(savesGroup);
    auto* internal = new QRadioButton(tr("Use rGBA’s internal folder (recommended)"), savesGroup);
    internal->setObjectName(QStringLiteral("internalSaves"));
    internal->setToolTip(QDir::toNativeSeparators(m_settings.internalSavesDir()));
    m_customSavesRadio = new QRadioButton(tr("Use a custom directory"), savesGroup);
    m_customSavesRadio->setObjectName(QStringLiteral("customSaves"));
    internal->setChecked(m_settings.useInternalSaves);
    m_customSavesRadio->setChecked(!m_settings.useInternalSaves);
    savesLayout->addWidget(internal);
    savesLayout->addWidget(m_customSavesRadio);

    m_savesDirEdit = new QLineEdit(savesGroup);
    m_savesDirEdit->setObjectName(QStringLiteral("savesDirectory"));
    m_savesDirEdit->setAccessibleName(tr("Saves (.srm):"));
    // Keep the active path readable when the internal folder is selected.
    auto palette = m_savesDirEdit->palette();
    palette.setColor(QPalette::Disabled, QPalette::Text, palette.color(QPalette::Active, QPalette::Text));
    m_savesDirEdit->setPalette(palette);
    m_savesDirBrowseBtn = new QPushButton(tr("Browse..."), savesGroup);
    m_savesDirBrowseBtn->setObjectName(QStringLiteral("browseSaves"));
    m_openSavesBtn = new QPushButton(tr("Open folder"), savesGroup);
    auto* savesRow = makeBrowseRow(m_savesDirEdit, m_savesDirBrowseBtn);
    savesRow->addWidget(m_openSavesBtn);
    savesLayout->addLayout(savesRow);
    m_savesErrorLabel = makeResponsiveLabel(savesGroup);
    m_savesErrorLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
    m_savesErrorLabel->hide();
    savesLayout->addWidget(m_savesErrorLabel);

    connect(m_customSavesRadio, &QRadioButton::toggled, this, [this](bool custom) {
        m_savesDirEdit->setText(custom ? m_settings.savesDir : m_settings.internalSavesDir());
        updateSavesInputState();
    });
    connect(m_savesDirEdit, &QLineEdit::textChanged, this, [this](const QString& path) {
        if (m_customSavesRadio->isChecked()) {
            m_settings.savesDir = path;
        }
        updateSavesInputState();
    });
    m_savesDirEdit->setText(m_settings.useInternalSaves ? m_settings.internalSavesDir() : m_settings.savesDir);
    connect(m_savesDirBrowseBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Select saves (.srm) directory"), m_savesDirEdit->text());
        if (!dir.isEmpty()) {
            m_savesDirEdit->setText(dir);
        }
    });
    connect(m_openSavesBtn, &QPushButton::clicked, this, [this]() {
        const QString target = m_savesDirEdit->text().trimmed();
        if (!QDir().mkpath(target) || !QDesktopServices::openUrl(QUrl::fromLocalFile(target))) {
            m_savesErrorLabel->setText(tr("Could not access saves directory: %1").arg(target));
            m_savesErrorLabel->show();
        }
    });

    m_autoBackupSavesCheck = new QCheckBox(tr("Back up saves automatically (keep the last 3 per game)"), savesGroup);
    m_autoBackupSavesCheck->setChecked(m_settings.autoBackupSaves);
    savesLayout->addWidget(m_autoBackupSavesCheck);
    layout->addWidget(savesGroup);

    auto* biosGroup = new QGroupBox(tr("BIOS"), page);
    auto* biosForm = makeResponsiveForm(biosGroup);
    m_biosFileEdit = new QLineEdit(m_settings.biosFile, biosGroup);
    m_biosFileEdit->setPlaceholderText(tr("Optional (e.g. gba_bios.bin or open_gba_bios.bin)"));
    connect(m_biosFileEdit, &QLineEdit::textChanged, this, &SettingsDialog::refreshBiosStatus);
    auto* biosBrowse = new QPushButton(tr("Browse..."), biosGroup);
    connect(biosBrowse, &QPushButton::clicked, this, [this]() {
        const QString current = m_biosFileEdit->text().trimmed();
        const QString startDir = !current.isEmpty()
                                     ? QFileInfo(current).absolutePath()
                                     : m_romDirEdit->text().trimmed();
        const QString file = QFileDialog::getOpenFileName(
            this,
            tr("Select GBA BIOS file"),
            startDir,
            tr("GBA BIOS (*.bin);;All files (*)"));
        if (!file.isEmpty()) {
            m_biosFileEdit->setText(file);
        }
    });
    auto* biosClear = new QPushButton(tr("Clear"), biosGroup);
    connect(biosClear, &QPushButton::clicked, m_biosFileEdit, &QLineEdit::clear);
    auto* biosRow = new QHBoxLayout();
    biosRow->setContentsMargins(0, 0, 0, 0);
    biosRow->addWidget(m_biosFileEdit, 1);
    biosRow->addWidget(biosBrowse);
    biosRow->addWidget(biosClear);
    biosForm->addRow(tr("GBA BIOS file:"), biosRow);

    m_biosStatusLabel = makeResponsiveLabel(biosGroup);
    biosForm->addRow(m_biosStatusLabel);

    m_useBiosCheck = new QCheckBox(
        tr("Use external BIOS when available"), biosGroup);
    m_useBiosCheck->setChecked(m_settings.useBios);
    biosForm->addRow(m_useBiosCheck);

    m_skipBiosIntroCheck = new QCheckBox(
        tr("Skip BIOS intro in all games"), biosGroup);
    m_skipBiosIntroCheck->setChecked(m_settings.skipBiosIntro);
    biosForm->addRow(m_skipBiosIntroCheck);

    m_skipBiosPatternsEdit = new QLineEdit(
        m_settings.skipBiosRomPatterns.join(QStringLiteral(", ")), biosGroup);
    m_skipBiosPatternsEdit->setPlaceholderText(tr("e.g. Professor Oak, FireRed Hack"));
    biosForm->addRow(tr("Skip intro for:"), m_skipBiosPatternsEdit);

    layout->addWidget(biosGroup);

    auto* engineGroup = new QGroupBox(tr("RetroArch engine and mGBA core"), page);
    auto* engineForm = makeResponsiveForm(engineGroup);

    m_retroArchBinEdit = new QLineEdit(m_settings.retroArchBinary, engineGroup);
    auto* raBrowse = new QPushButton(tr("Browse..."), engineGroup);
    connect(raBrowse, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Select RetroArch executable"), m_retroArchBinEdit->text());
        if (!file.isEmpty()) {
            m_retroArchBinEdit->setText(file);
        }
    });
    engineForm->addRow(QStringLiteral("RetroArch:"), makeBrowseRow(m_retroArchBinEdit, raBrowse));

    m_mgbaCoreEdit = new QLineEdit(m_settings.mgbaCorePath, engineGroup);
    auto* coreBrowse = new QPushButton(tr("Browse..."), engineGroup);
    connect(coreBrowse, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(
            this,
            tr("Select mgba_libretro core"),
            m_mgbaCoreEdit->text(),
            tr("Libretro cores (*.so *.dll);;All files (*)"));
        if (!file.isEmpty()) {
            m_mgbaCoreEdit->setText(file);
        }
    });
    engineForm->addRow(tr("mGBA core:"), makeBrowseRow(m_mgbaCoreEdit, coreBrowse));
    layout->addWidget(engineGroup);
    layout->addStretch(1);

    scroll->setWidget(page);
    return scroll;
}

QWidget* SettingsDialog::createAudioVideoPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* uiGroup = new QGroupBox(tr("Interface language"), page);
    auto* uiForm = makeResponsiveForm(uiGroup);

    m_languageCombo = new QComboBox(uiGroup);
    m_languageCombo->addItem(tr("Automatic (System)"), QStringLiteral("auto"));
    m_languageCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_languageCombo->addItem(QStringLiteral("Português (Brasil)"), QStringLiteral("pt_BR"));
    const int langIdx = m_languageCombo->findData(m_settings.language);
    if (langIdx >= 0) {
        m_languageCombo->setCurrentIndex(langIdx);
    }
    uiForm->addRow(tr("Language:"), m_languageCombo);

    auto* langNote = makeResponsiveLabel(uiGroup);
    langNote->setText(
        tr("Also syncs RetroArch's in-game notification language. Restart rGBA after changing the UI language."));
    uiForm->addRow(QString(), langNote);
    layout->addWidget(uiGroup);

    auto* avGroup = new QGroupBox(tr("Display and audio"), page);
    auto* form = makeResponsiveForm(avGroup);

    m_videoDriverCombo = new QComboBox(avGroup);
    m_videoDriverCombo->setObjectName(QStringLiteral("videoDriver"));
    m_videoDriverCombo->addItem(VideoDrivers::label(QStringLiteral("auto")), QStringLiteral("auto"));
    for (const auto& driver : VideoDrivers::available()) {
        m_videoDriverCombo->addItem(VideoDrivers::label(driver), driver);
    }
    m_videoDriverCombo->setCurrentIndex(qMax(0, m_videoDriverCombo->findData(m_settings.videoDriver)));
    form->addRow(tr("Video driver:"), m_videoDriverCombo);
    m_driverNote = makeResponsiveLabel(avGroup);
    m_driverNote->setObjectName(QStringLiteral("videoDriverNote"));
    form->addRow(m_driverNote);
    connect(m_videoDriverCombo, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateSpeedUiState);

    m_defaultScaleCombo = new QComboBox(avGroup);
    m_defaultScaleCombo->addItem(tr("Automatic (5× if it fits, otherwise 3×)"), 0);
    for (int scale = 1; scale <= 8; ++scale) {
        m_defaultScaleCombo->addItem(
            QStringLiteral("%1× (%2 × %3)").arg(scale).arg(240 * scale).arg(160 * scale), scale);
    }
    const int scaleIdx = m_defaultScaleCombo->findData(m_settings.defaultScale);
    if (scaleIdx >= 0) {
        m_defaultScaleCombo->setCurrentIndex(scaleIdx);
    }
    form->addRow(tr("Initial window scale:"), m_defaultScaleCombo);

    m_showFpsCounterCheck = new QCheckBox(tr("Show emulation FPS counter inside the game"), avGroup);
    m_showFpsCounterCheck->setObjectName(QStringLiteral("showFpsCounter"));
    m_showFpsCounterCheck->setChecked(m_settings.showFpsCounter);
    form->addRow(m_showFpsCounterCheck);

    auto* volumeRow = new QHBoxLayout;
    m_gameVolume = addGameVolumeControl(volumeRow, m_settings.gameVolume, tr("Game volume"));
    form->addRow(volumeRow);

    m_muteOnStartCheck = new QCheckBox(tr("Start games muted"), avGroup);
    m_muteOnStartCheck->setObjectName(QStringLiteral("muteOnStart"));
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
        m_authStatusLabel->setText(tr("Authenticating with RetroAchievements..."));
        m_auth->loginWithPassword(user, pass);
        return;
    }

    if (m_settings.hasCheevosCredentials()
        && user.compare(m_settings.cheevosUsername, Qt::CaseInsensitive) == 0) {
        setAuthControlsBusy(true);
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(tr("Verifying saved RetroAchievements token..."));
        m_auth->verifyToken(m_settings.cheevosUsername, m_settings.cheevosToken);
        return;
    }

    m_authStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
    m_authStatusLabel->setText(tr("Enter your username and password to test login."));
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
        m_authStatusLabel->setText(tr("Login failed: %1").arg(result.errorMessage));
        return;
    }

    m_settings.cheevosUsername = result.user;
    m_settings.cheevosToken = result.token;
    m_usernameEdit->setText(result.user);
    m_passwordEdit->clear();
    m_logoutBtn->setEnabled(true);

    m_authStatusLabel->setStyleSheet(QStringLiteral("color: #4ec970; font-weight: bold;"));
    m_authStatusLabel->setText(
        tr("Login verified! User: %1 · %2 Hardcore pts (token ready to save).")
            .arg(result.user)
            .arg(result.hardcoreScore));

    if (m_saveAfterAuth) {
        m_saveAfterAuth = false;
        applyUiToSettings();
        accept();
    }
}

void SettingsDialog::onSaveClicked() {
    if (!validSavesDirectory()) {
        m_sidebar->setCurrentRow(TabPathsAndBios);
        m_savesDirEdit->setFocus();
        return;
    }

    // Prevent saving duplicate key bindings
    if (!m_settings.input.findConflicts().isEmpty()) {
        m_sidebar->setCurrentRow(TabControls);
        updateControlConflicts();
        return;
    }

    const QString typedUser = m_usernameEdit->text().trimmed();
    const QString typedPass = m_passwordEdit->text();

    // If a new password was typed without clicking "Test login", authenticate before saving.
    if (!typedPass.isEmpty()) {
        m_saveAfterAuth = true;
        setAuthControlsBusy(true);
        m_sidebar->setCurrentRow(TabRetroAchievements);
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(tr("Verifying login before saving..."));
        m_auth->loginWithPassword(typedUser, typedPass);
        return;
    }

    // Clear saved token if the username field was emptied
    if (typedUser.isEmpty()) {
        m_settings.cheevosUsername.clear();
        m_settings.cheevosToken.clear();
    } else if (typedUser.compare(m_settings.cheevosUsername, Qt::CaseInsensitive) != 0) {
        m_sidebar->setCurrentRow(TabRetroAchievements);
        m_authStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
        m_authStatusLabel->setText(
            tr("You changed the username. Enter the password to authenticate the new account."));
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
    m_settings.biosFile = m_biosFileEdit->text().trimmed();
    m_settings.useBios = m_useBiosCheck->isChecked();
    m_settings.skipBiosIntro = m_skipBiosIntroCheck->isChecked();
    m_settings.skipBiosRomPatterns.clear();
    for (const QString& part : m_skipBiosPatternsEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            m_settings.skipBiosRomPatterns.append(trimmed);
        }
    }
    m_settings.useInternalSaves = !m_customSavesRadio->isChecked();
    m_settings.autoBackupSaves = m_autoBackupSavesCheck->isChecked();
    if (!m_settings.useInternalSaves) {
        m_settings.savesDir = m_savesDirEdit->text().trimmed();
    }
    m_settings.retroArchBinary = m_retroArchBinEdit->text().trimmed();
    m_settings.mgbaCorePath = m_mgbaCoreEdit->text().trimmed();

    m_settings.language = m_languageCombo->currentData().toString();
    m_settings.videoDriver = m_videoDriverCombo->currentData().toString();
    m_settings.defaultScale = m_defaultScaleCombo->currentData().toInt();
    m_settings.achievementSound = m_achievementSoundCheck->isChecked();
    m_settings.gameVolume = m_gameVolume->value();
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
            tr("No key conflicts detected. Changes apply when reopening the ROM."));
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
        tr("Key conflict: %1. Resolve conflicts before saving.").arg(parts.join(QStringLiteral("; "))));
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

void SettingsDialog::setActiveVideo(const QString& driver, int targetFps) {
    m_activeVideo.clear();
    if (!driver.isEmpty()) {
        m_activeVideo = targetFps > 0
            ? tr("Current session: %1 · Target %2 FPS").arg(VideoDrivers::label(driver)).arg(targetFps)
            : tr("Current session: %1 · Native speed").arg(VideoDrivers::label(driver));
        m_activeVideo += QLatin1Char('\n');
    }
    updateSpeedUiState();
}

void SettingsDialog::updateSpeedUiState() {
    const bool custom = m_customSpeedRadio->isChecked();
    m_targetBaseFpsSpin->setEnabled(custom);
    m_ffLimitFpsSpin->setEnabled(!m_ffUnlimitedCheck->isChecked());

    const int fps = m_targetBaseFpsSpin->value();
    const int percent = qRound((static_cast<double>(fps) / 59.7275) * 100.0);
    m_targetBasePercentLabel->setText(tr("(~%1% of GBA)").arg(percent));

    const bool limited = custom && !AppPaths::findFpsLimiterLibrary().isEmpty();
    const auto preferred = m_videoDriverCombo->currentData().toString();
    const auto driver = VideoDrivers::attempts(preferred, limited).first();
    QString next = limited ? tr("Next launch: %1 · Target %2 FPS").arg(VideoDrivers::label(driver)).arg(fps)
                           : tr("Next launch: %1 · Native speed").arg(VideoDrivers::label(driver));
    if (custom && !limited) {
        next += QLatin1Char('\n') + tr("FPS limiter not found. Using native speed.");
    } else if (limited && preferred != QStringLiteral("auto") && preferred != driver) {
        next += QLatin1Char('\n') + tr("Custom FPS requires a different driver. Your selection is preserved.");
    }
    m_driverNote->setText(m_activeVideo + next);
    const QString hint = custom
        ? tr("Target FPS changes apply live when the limiter is active. Space/Tab control fast-forward.")
        : tr("Uses the exact native GBA clock (~59.73 FPS) with Space/Tab for fast-forward.");
    m_speedNoteLabel->setText(m_activeVideo + next + QStringLiteral("\n\n") + hint);
}

void SettingsDialog::updateAuthStatusUi() {
    if (m_settings.hasCheevosCredentials()) {
        m_authStatusLabel->setStyleSheet(QStringLiteral("color: #4ec970;"));
        m_authStatusLabel->setText(
            tr("Connected as %1 (token saved locally).").arg(m_settings.cheevosUsername));
        m_logoutBtn->setEnabled(true);
    } else {
        m_authStatusLabel->setStyleSheet(QString());
        m_authStatusLabel->setText(tr("No account connected."));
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
    const auto status = AppSettings::inspectGbaBiosFile(m_biosFileEdit->text(), &msg);
    switch (status) {
        case AppSettings::BiosStatus::OfficialVerified:
            m_biosStatusLabel->setStyleSheet(QStringLiteral("color: #4ec970;"));
            break;
        case AppSettings::BiosStatus::AlternativeValid:
            m_biosStatusLabel->setStyleSheet(QStringLiteral("color: #61afef;"));
            break;
        case AppSettings::BiosStatus::Invalid:
            m_biosStatusLabel->setStyleSheet(QStringLiteral("color: #e06c75;"));
            break;
        case AppSettings::BiosStatus::NotConfigured:
            m_biosStatusLabel->setStyleSheet(QString());
            break;
    }
    m_biosStatusLabel->setText(msg);
}

bool SettingsDialog::validSavesDirectory() const {
    if (!m_customSavesRadio->isChecked()) {
        return true;
    }
    const QString path = m_savesDirEdit->text().trimmed();
    const QFileInfo info(path);
    return !path.isEmpty() && (!info.exists() || info.isDir());
}

void SettingsDialog::updateSavesInputState() {
    const bool custom = m_customSavesRadio->isChecked();
    m_savesDirEdit->setEnabled(custom);
    m_savesDirBrowseBtn->setEnabled(custom);
    const bool invalid = !validSavesDirectory();
    m_openSavesBtn->setEnabled(!invalid);
    m_savesErrorLabel->setText(tr("Choose a directory for your saves."));
    m_savesErrorLabel->setVisible(invalid);
}

} // namespace rgba
