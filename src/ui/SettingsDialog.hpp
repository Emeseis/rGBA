#pragma once

#include "config/AppSettings.hpp"
#include "retroarch/RetroAchievementsAuth.hpp"

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace rgba {

class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    enum Tab {
        TabRetroAchievements = 0,
        TabPathsAndBios = 1,
        TabAudioVideo = 2,
    };

    explicit SettingsDialog(const AppSettings& initialSettings,
                            int initialTab = TabRetroAchievements,
                            QWidget* parent = nullptr);

    AppSettings resultSettings() const { return m_settings; }

private slots:
    void onTestLoginClicked();
    void onLogoutClicked();
    void onLoginFinished(const rgba::LoginResult& result);
    void onSaveClicked();
    void refreshBiosStatus();
    void updateSavesInputState();

private:
    QWidget* createRetroAchievementsPage();
    QWidget* createPathsAndBiosPage();
    QWidget* createAudioVideoPage();
    void applyUiToSettings();
    void updateAuthStatusUi();
    void setAuthControlsBusy(bool busy);

    AppSettings m_settings;
    RetroAchievementsAuth* m_auth = nullptr;
    bool m_saveAfterAuth = false;

    QListWidget* m_sidebar = nullptr;
    QStackedWidget* m_pages = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;

    // Aba RetroAchievements
    QCheckBox* m_enableCheevosCheck = nullptr;
    QCheckBox* m_hardcoreCheck = nullptr;
    QLineEdit* m_usernameEdit = nullptr;
    QLineEdit* m_passwordEdit = nullptr;
    QPushButton* m_testLoginBtn = nullptr;
    QPushButton* m_logoutBtn = nullptr;
    QLabel* m_authStatusLabel = nullptr;

    // Aba Diretorios e BIOS
    QLineEdit* m_romDirEdit = nullptr;
    QLineEdit* m_biosDirEdit = nullptr;
    QLabel* m_biosStatusLabel = nullptr;
    QCheckBox* m_isolatedSavesCheck = nullptr;
    QLineEdit* m_savesDirEdit = nullptr;
    QPushButton* m_savesDirBrowseBtn = nullptr;
    QLineEdit* m_retroArchBinEdit = nullptr;
    QLineEdit* m_mgbaCoreEdit = nullptr;

    // Aba Audio e Video
    QComboBox* m_videoDriverCombo = nullptr;
    QComboBox* m_defaultScaleCombo = nullptr;
    QCheckBox* m_muteOnStartCheck = nullptr;
};

} // namespace rgba
