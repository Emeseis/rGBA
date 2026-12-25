#pragma once

#include "config/AppPaths.hpp"
#include "config/AppSettings.hpp"
#include "session/SessionController.hpp"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QString>

class QAction;
class QActionGroup;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QMenu;
class QMoveEvent;
class QResizeEvent;
class QStackedWidget;
class QSlider;
class QVBoxLayout;
class QWidget;

namespace rgba {

class AchievementsDialog;

class AspectRatioHost final : public QWidget {
    Q_OBJECT

public:
    explicit AspectRatioHost(QWidget* parent = nullptr);

    void setEmbeddedWidget(QWidget* widget);
    void clearEmbeddedWidget();
    void forceRelayout();

signals:
    void embeddedGeometryUpdated(const QSize& logicalSize);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void layoutEmbedded();

    QPointer<QWidget> m_embedded;
    static constexpr int kGbaWidth = 240;
    static constexpr int kGbaHeight = 160;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(WindowHost* windowHost, QWidget* parent = nullptr);
    ~MainWindow() override;

    void openRomPath(const QString& romPath);

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void openRomDialog();
    void closeCurrentGame();
    void togglePause();
    void resetGame();
    void applyGameAudio();
    void playAchievementSound();
    void toggleFastForward();
    void openRetroArchMenu();
    void openAchievementsDialog();
    void toggleFullscreenMode();
    void applyScaleMultiplier(int scale);
    void openSettingsDialog(int initialTab = 0);
    void showDiagnosticsDialog();
    void showAboutDialog();

    void onSessionStateChanged(rgba::SessionState state);
    void onCheevosStateChanged(rgba::CheevosState state);
    void onGameTitleDetected(const QString& title);
    void onGameIdentified(int gameId, const QString& romHash, const QString& title);
    void onAchievementUnlocked(int achievementId);
    void onAchievementSummaryDetected(const QString& summary);
    void onGameWidgetReady(QWidget* widget);
    void onGameWidgetCleared();
    void onSessionError(const QString& message);
    void onHostShortcutTriggered(rgba::HostShortcut shortcut);

private:
    void setupUi();
    void setupMenus();
    void rebuildRecentUi();
    RetroArchSessionConfig buildSessionConfig(const QString& romPath) const;
    void updateActionStates();
    void updateWindowTitle();
    void updateCheevosStatusBar();
    void updateSessionStatus();

    WindowHost* m_windowHost = nullptr;
    SessionController* m_session = nullptr;
    AppSettings m_settings;

    QStackedWidget* m_stack = nullptr;
    QWidget* m_emptyPage = nullptr;
    QVBoxLayout* m_recentButtonsLayout = nullptr;
    AspectRatioHost* m_gameHost = nullptr;

    QLabel* m_statusLabel = nullptr;
    QLabel* m_cheevosLabel = nullptr;

    QMenu* m_recentMenu = nullptr;
    QAction* m_actionOpenRom = nullptr;
    QAction* m_actionCloseGame = nullptr;
    QAction* m_actionPause = nullptr;
    QAction* m_actionReset = nullptr;
    QAction* m_actionFastForward = nullptr;
    QAction* m_actionAchievementSound = nullptr;
    bool m_volumeDirty = false;
    QAction* m_actionMute = nullptr;
    QSlider* m_gameVolume = nullptr;
    QAction* m_actionShowFps = nullptr;
    QAction* m_actionFullscreen = nullptr;
    QAction* m_actionShowAchievements = nullptr;
    QAction* m_actionRetroArchMenu = nullptr;
    QActionGroup* m_videoDriverGroup = nullptr;
    QPointer<AchievementsDialog> m_achievementsDialog;

    QString m_detectedGameTitle;
    QString m_achievementSummary;
    QString m_lastRomDir;
    QElapsedTimer m_fullscreenToggleTimer;
    bool m_isFullscreen = false;
    bool m_closingAfterStop = false;
};

} // namespace rgba
