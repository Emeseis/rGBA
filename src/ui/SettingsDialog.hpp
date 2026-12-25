#pragma once

#include "config/AppSettings.hpp"
#include "retroarch/RetroAchievementsAuth.hpp"

#include <QDialog>
#include <QMap>
#include <QPushButton>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;
class QSlider;
class QSpinBox;
class QStackedWidget;

namespace rgba {

class KeyCaptureButton final : public QPushButton {
    Q_OBJECT

public:
    explicit KeyCaptureButton(InputAction action, const QString& raKey, QWidget* parent = nullptr);

    InputAction action() const { return m_action; }
    QString retroArchKey() const { return m_raKey; }
    void setRetroArchKey(const QString& raKey);
    void setConflictHighlight(bool hasConflict);

signals:
    void keyChanged(rgba::InputAction action, const QString& raKey);
    void reservedKeyAttempted(const QString& raKey);

protected:
    bool event(QEvent* ev) override;
    void focusOutEvent(QFocusEvent* ev) override;

private:
    void startCapture();
    void stopCapture();
    void refreshLabel();

    InputAction m_action;
    QString m_raKey;
    bool m_capturing = false;
    bool m_conflict = false;
};

class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    enum Tab {
        TabRetroAchievements = 0,
        TabControls = 1,
        TabSpeed = 2,
        TabPathsAndBios = 3,
        TabAudioVideo = 4,
    };

    explicit SettingsDialog(const AppSettings& initialSettings,
                            int initialTab = TabRetroAchievements,
                            QWidget* parent = nullptr);

    void setActiveVideo(const QString& driver, int targetFps);
    AppSettings resultSettings() const { return m_settings; }

signals:
    void testUnlockSoundRequested();

private slots:
    void onTestLoginClicked();
    void onLogoutClicked();
    void onLoginFinished(const rgba::LoginResult& result);
    void onSaveClicked();
    void refreshBiosStatus();
    void updateSavesInputState();
    void updateControlConflicts();
    void restoreDefaultControls();
    void updateSpeedUiState();

private:
    QWidget* createRetroAchievementsPage();
    QWidget* createControlsPage();
    QWidget* createSpeedPage();
    QWidget* createPathsAndBiosPage();
    QWidget* createAudioVideoPage();
    bool validSavesDirectory() const;
    void applyUiToSettings();
    void updateAuthStatusUi();
    void setAuthControlsBusy(bool busy);

    AppSettings m_settings;
    RetroAchievementsAuth* m_auth = nullptr;
    bool m_saveAfterAuth = false;

    QListWidget* m_sidebar = nullptr;
    QStackedWidget* m_pages = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // RetroAchievements tab
    QCheckBox* m_enableCheevosCheck = nullptr;
    QCheckBox* m_hardcoreCheck = nullptr;
    QCheckBox* m_achievementSoundCheck = nullptr;
    QLineEdit* m_usernameEdit = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QPushButton* m_testLoginBtn = nullptr;
    QPushButton* m_logoutBtn = nullptr;
    QLabel* m_authStatusLabel = nullptr;

    // Controls tab
    QMap<InputAction, KeyCaptureButton*> m_keyButtons;
    QLabel* m_controlsWarningLabel = nullptr;
    QCheckBox* m_gamepadEnabledCheck = nullptr;
    QSpinBox* m_gamepadIndexSpin = nullptr;

    // Speed tab
    QRadioButton* m_nativeSpeedRadio = nullptr;
    QRadioButton* m_customSpeedRadio = nullptr;
    QSpinBox* m_targetBaseFpsSpin = nullptr;
    QLabel* m_targetBasePercentLabel = nullptr;
    QCheckBox* m_ffUnlimitedCheck = nullptr;
    QSpinBox* m_ffLimitFpsSpin = nullptr;
    QLabel* m_speedNoteLabel = nullptr;

    // Paths & BIOS tab
    QLineEdit* m_romDirEdit = nullptr;
    QLineEdit* m_biosFileEdit = nullptr;
    QLabel* m_biosStatusLabel = nullptr;
    QCheckBox* m_useBiosCheck = nullptr;
    QCheckBox* m_skipBiosIntroCheck = nullptr;
    QLineEdit* m_skipBiosPatternsEdit = nullptr;
    QRadioButton* m_customSavesRadio = nullptr;
    QLabel* m_savesErrorLabel = nullptr;
    QPushButton* m_openSavesBtn = nullptr;
    QCheckBox* m_autoBackupSavesCheck = nullptr;
    QLineEdit* m_savesDirEdit = nullptr;
    QPushButton* m_savesDirBrowseBtn = nullptr;
    QLineEdit* m_retroArchBinEdit = nullptr;
    QLineEdit* m_mgbaCoreEdit = nullptr;

    // Audio & Video / Interface tab
    QComboBox* m_languageCombo = nullptr;
    QComboBox* m_videoDriverCombo = nullptr;
    QLabel* m_driverNote = nullptr;
    QString m_activeVideo;
    QComboBox* m_defaultScaleCombo = nullptr;
    QCheckBox* m_showFpsCounterCheck = nullptr;
    QSlider* m_gameVolume = nullptr;
    QCheckBox* m_muteOnStartCheck = nullptr;
};

} // namespace rgba
