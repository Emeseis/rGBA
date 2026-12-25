#pragma once

#include "retroarch/RetroAchievementsClient.hpp"
#include "session/SessionState.hpp"

#include <QDialog>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;

namespace rgba {

class AchievementsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit AchievementsDialog(QWidget* parent = nullptr, QNetworkAccessManager* network = nullptr);

    void setSessionContext(const QString& username,
                           const QString& token,
                           const QString& romHash,
                           int gameId,
                           const QString& fallbackTitle,
                           CheevosState cheevosState);

    void setCheevosState(CheevosState state);
    void markAchievementUnlocked(int achievementId);
    void refresh();

private slots:
    void onDataLoaded(const rgba::GameAchievementsData& data);
    void onBadgeReady(const QString& url, const QPixmap& pixmap);
    void rebuildList();
    void openSubsetsWebPage();

private:
    void populateSetSelector();
    void updateHeaderSummary();
    void updateToggleLabels();
    QWidget* createAchievementRowWidget(const AchievementItem& item,
                                        const QString& setTitle,
                                        bool showSetTag);

    RetroAchievementsClient* m_client = nullptr;
    GameAchievementsData m_data;

    QString m_username;
    QString m_token;
    QString m_romHash;
    int m_gameId = 0;
    QString m_fallbackTitle;
    CheevosState m_cheevosState = CheevosState::Unknown;

    QLabel* m_gameIconLabel = nullptr;
    QLabel* m_gameTitleLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_modeBadgeLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;

    QComboBox* m_setCombo = nullptr;
    QComboBox* m_sortCombo = nullptr;
    QPushButton* m_missableOnlyBtn = nullptr;
    QPushButton* m_lockedOnlyBtn = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QPushButton* m_subsetsBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;

    QLabel* m_statusBanner = nullptr;
    QListWidget* m_listWidget = nullptr;

    // Maps badge URL -> visible labels awaiting the downloaded pixmap
    QHash<QString, QList<QPointer<QLabel>>> m_badgeTargets;
};

} // namespace rgba
