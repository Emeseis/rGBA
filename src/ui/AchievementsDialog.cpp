#include "ui/AchievementsDialog.hpp"

#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace rgba {

namespace {

enum SortMode {
    SortDefault = 0,
    SortUnlockedFirst = 1,
    SortLockedFirst = 2,
    SortPointsDesc = 3,
    SortPointsAsc = 4,
    SortTitleAsc = 5,
};

QString toggleButtonStyle(const QString& accentHex) {
    return QStringLiteral(
               "QPushButton { padding: 4px 10px; border: 1px solid rgba(255,255,255,0.20); border-radius: 4px; }"
               "QPushButton:checked { background-color: rgba(255,255,255,0.08); "
               "border: 1px solid %1; color: %1; font-weight: bold; }")
        .arg(accentHex);
}

QString typeTagLabel(const QString& type) {
    if (type == QStringLiteral("missable")) {
        return QCoreApplication::translate("rGBA", "Missable");
    }
    if (type == QStringLiteral("progression")) {
        return QCoreApplication::translate("rGBA", "Progression");
    }
    if (type == QStringLiteral("win_condition")) {
        return QCoreApplication::translate("rGBA", "Win Condition");
    }
    return {};
}

QString typeTagStyle(const QString& type) {
    if (type == QStringLiteral("missable")) {
        return QStringLiteral(
            "background-color: rgba(229, 192, 123, 0.20); color: #e5c07b; "
            "border: 1px solid #e5c07b; border-radius: 3px; padding: 1px 5px; font-size: 11px;");
    }
    if (type == QStringLiteral("progression")) {
        return QStringLiteral(
            "background-color: rgba(97, 175, 239, 0.20); color: #61afef; "
            "border: 1px solid #61afef; border-radius: 3px; padding: 1px 5px; font-size: 11px;");
    }
    if (type == QStringLiteral("win_condition")) {
        return QStringLiteral(
            "background-color: rgba(78, 201, 112, 0.20); color: #4ec970; "
            "border: 1px solid #4ec970; border-radius: 3px; padding: 1px 5px; font-size: 11px;");
    }
    return {};
}

} // namespace

AchievementsDialog::AchievementsDialog(QWidget* parent, QNetworkAccessManager* network)
    : QDialog(parent), m_client(new RetroAchievementsClient(this, network)) {
    setWindowTitle(tr("Achievements — rGBA"));
    resize(780, 620);

    connect(m_client, &RetroAchievementsClient::gameAchievementsLoaded,
            this, &AchievementsDialog::onDataLoaded);
    connect(m_client, &RetroAchievementsClient::badgeReady,
            this, &AchievementsDialog::onBadgeReady);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);

    // Game header
    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(12);

    m_gameIconLabel = new QLabel(this);
    m_gameIconLabel->setObjectName(QStringLiteral("gameIcon"));
    m_gameIconLabel->setFixedSize(56, 56);
    m_gameIconLabel->setAlignment(Qt::AlignCenter);
    m_gameIconLabel->setStyleSheet(
        QStringLiteral("background-color: rgba(255,255,255,0.06); border-radius: 6px;"));
    headerRow->addWidget(m_gameIconLabel);

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(3);

    auto* titleTopRow = new QHBoxLayout();
    m_gameTitleLabel = new QLabel(tr("Game Achievements"), this);
    QFont titleFont = m_gameTitleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 3);
    titleFont.setBold(true);
    m_gameTitleLabel->setFont(titleFont);

    m_modeBadgeLabel = new QLabel(this);
    titleTopRow->addWidget(m_gameTitleLabel, 1);
    titleTopRow->addWidget(m_modeBadgeLabel);
    titleCol->addLayout(titleTopRow);

    m_summaryLabel = new QLabel(tr("Open a recognized ROM to view achievements."), this);
    titleCol->addWidget(m_summaryLabel);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(true);
    m_progressBar->setFixedHeight(16);
    titleCol->addWidget(m_progressBar);

    headerRow->addLayout(titleCol, 1);

    auto* btnCol = new QVBoxLayout();
    btnCol->setSpacing(6);
    m_refreshBtn = new QPushButton(tr("Refresh"), this);
    m_subsetsBtn = new QPushButton(tr("Configure Subsets..."), this);
    m_subsetsBtn->setToolTip(tr(
        "Opens the game page on RetroAchievements to opt in/out of official subsets.\n"
        "After changing subsets on the website, click Refresh and reopen the ROM."));
    m_subsetsBtn->setEnabled(false);

    connect(m_refreshBtn, &QPushButton::clicked, this, &AchievementsDialog::refresh);
    connect(m_subsetsBtn, &QPushButton::clicked, this, &AchievementsDialog::openSubsetsWebPage);

    btnCol->addWidget(m_refreshBtn);
    btnCol->addWidget(m_subsetsBtn);
    headerRow->addLayout(btnCol);

    root->addLayout(headerRow);

    // Filter row 1: Set/Subset switcher + Search box
    auto* topFilterRow = new QHBoxLayout();
    topFilterRow->setSpacing(8);

    m_setCombo = new QComboBox(this);
    m_setCombo->setMinimumWidth(240);
    connect(m_setCombo, &QComboBox::currentIndexChanged, this, [this]() {
        updateHeaderSummary();
        updateToggleLabels();
        rebuildList();
    });

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Search achievements by title or description..."));
    m_searchEdit->setClearButtonEnabled(true);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &AchievementsDialog::rebuildList);

    topFilterRow->addWidget(new QLabel(tr("Set:"), this));
    topFilterRow->addWidget(m_setCombo);
    topFilterRow->addWidget(m_searchEdit, 1);
    root->addLayout(topFilterRow);

    // Filter row 2 (RetroAchievements style): Sort dropdown + 2 combinable toggles
    auto* controlsRow = new QHBoxLayout();
    controlsRow->setSpacing(8);

    m_sortCombo = new QComboBox(this);
    m_sortCombo->addItem(tr("↑ Default order"), SortDefault);
    m_sortCombo->addItem(tr("↑ Unlocked first"), SortUnlockedFirst);
    m_sortCombo->addItem(tr("↓ Locked first"), SortLockedFirst);
    m_sortCombo->addItem(tr("↓ Points (high → low)"), SortPointsDesc);
    m_sortCombo->addItem(tr("↑ Points (low → high)"), SortPointsAsc);
    m_sortCombo->addItem(tr("↑ Title (A → Z)"), SortTitleAsc);
    connect(m_sortCombo, &QComboBox::currentIndexChanged, this, &AchievementsDialog::rebuildList);

    m_missableOnlyBtn = new QPushButton(tr("! Missable Only"), this);
    m_missableOnlyBtn->setCheckable(true);
    m_missableOnlyBtn->setStyleSheet(toggleButtonStyle(QStringLiteral("#e5c07b")));
    connect(m_missableOnlyBtn, &QPushButton::toggled, this, &AchievementsDialog::rebuildList);

    m_lockedOnlyBtn = new QPushButton(tr("Locked Only"), this);
    m_lockedOnlyBtn->setCheckable(true);
    m_lockedOnlyBtn->setStyleSheet(toggleButtonStyle(QStringLiteral("#61afef")));
    connect(m_lockedOnlyBtn, &QPushButton::toggled, this, &AchievementsDialog::rebuildList);

    controlsRow->addWidget(m_sortCombo);
    controlsRow->addStretch(1);
    controlsRow->addWidget(m_missableOnlyBtn);
    controlsRow->addWidget(m_lockedOnlyBtn);
    root->addLayout(controlsRow);

    m_statusBanner = new QLabel(this);
    m_statusBanner->setWordWrap(true);
    m_statusBanner->hide();
    root->addWidget(m_statusBanner);

    m_listWidget = new QListWidget(this);
    m_listWidget->setSelectionMode(QAbstractItemView::NoSelection);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setSpacing(4);
    root->addWidget(m_listWidget, 1);
}

void AchievementsDialog::setSessionContext(const QString& username,
                                           const QString& token,
                                           const QString& romHash,
                                           int gameId,
                                           const QString& fallbackTitle,
                                           CheevosState cheevosState) {
    const bool sameAccount = username == m_username && token == m_token;
    const bool sameGame = (!romHash.isEmpty() && romHash == m_romHash && m_data.success)
                          || (romHash.isEmpty() && gameId > 0 && gameId == m_gameId && m_data.success);

    m_username = username;
    m_token = token;
    m_romHash = romHash;
    m_gameId = gameId;
    m_fallbackTitle = fallbackTitle;
    setCheevosState(cheevosState);

    if (!sameAccount || !sameGame) {
        m_data = GameAchievementsData{};
        m_gameIconLabel->clear();
        m_subsetsBtn->setEnabled(m_gameId > 0);
        m_listWidget->clear();
        m_badgeTargets.clear();
        m_setCombo->clear();
        m_progressBar->setFormat(QStringLiteral("%p%"));
        m_progressBar->setValue(0);
        updateToggleLabels();
        m_summaryLabel->clear();
        setWindowTitle(tr("Achievements — rGBA"));
        m_gameTitleLabel->setText(fallbackTitle.isEmpty() ? tr("Game Achievements") : fallbackTitle);
        refresh();
    }
}

void AchievementsDialog::setCheevosState(CheevosState state) {
    m_cheevosState = state;
    const QString label = cheevosStateLabel(state);
    m_modeBadgeLabel->setText(label);
    if (state == CheevosState::HardcoreConfirmed) {
        m_modeBadgeLabel->setStyleSheet(QStringLiteral("color: #4ec970; font-weight: bold;"));
    } else if (state == CheevosState::NonHardcore || state == CheevosState::Error
               || state == CheevosState::UnrecognizedRom) {
        m_modeBadgeLabel->setStyleSheet(QStringLiteral("color: #e06c75; font-weight: bold;"));
    } else {
        m_modeBadgeLabel->setStyleSheet(QString());
    }
}

void AchievementsDialog::markAchievementUnlocked(int achievementId) {
    if (achievementId <= 0 || !m_data.success) {
        return;
    }

    const bool hardcore = m_cheevosState == CheevosState::HardcoreConfirmed;
    if (!hardcore && m_cheevosState != CheevosState::NonHardcore) {
        refresh();
        return;
    }
    bool changed = false;
    for (auto& set : m_data.sets) {
        for (auto& item : set.achievements) {
            if (item.id == achievementId && !item.unlockedHardcore
                && (hardcore || !item.unlockedSoftcore)) {
                item.unlockedHardcore = hardcore;
                item.unlockedSoftcore = true;
                changed = true;
            }
        }
    }

    if (changed) {
        populateSetSelector();
        updateHeaderSummary();
        updateToggleLabels();
        rebuildList();
    }
}

void AchievementsDialog::refresh() {
    m_refreshBtn->setEnabled(false);
    m_statusBanner->setStyleSheet(QString());
    m_statusBanner->setText(tr("Loading achievements and official subsets from RetroAchievements..."));
    m_statusBanner->show();

    m_client->fetchGameAchievements(m_username, m_token, m_romHash, m_gameId);
}

void AchievementsDialog::onDataLoaded(const GameAchievementsData& data) {
    m_refreshBtn->setEnabled(true);
    if (!data.success) {
        m_subsetsBtn->setEnabled(m_gameId > 0);
        if (!m_data.success) {
            m_summaryLabel->setText(tr("Could not load achievements."));
        }
        m_statusBanner->setStyleSheet(QStringLiteral("color: #e06c75;"));
        m_statusBanner->setText(data.errorMessage);
        m_statusBanner->show();
        return;
    }

    if (m_data.imageIconUrl != data.imageIconUrl) {
        m_gameIconLabel->clear();
    }
    m_data = data;
    if (data.gameId > 0) {
        m_gameId = data.gameId;
    }
    m_subsetsBtn->setEnabled(m_gameId > 0);
    m_gameTitleLabel->setText(data.title.isEmpty() ? m_fallbackTitle : data.title);
    setWindowTitle(tr("Achievements — %1").arg(m_gameTitleLabel->text()));

    if (!data.imageIconUrl.isEmpty()) {
        const QPixmap cached = m_client->cachedBadge(data.imageIconUrl);
        if (!cached.isNull()) {
            m_gameIconLabel->setPixmap(cached.scaled(52, 52, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        } else {
            m_client->requestBadge(data.imageIconUrl);
        }
    }

    if (data.sets.size() > 1) {
        m_statusBanner->setStyleSheet(QStringLiteral("color: #61afef;"));
        m_statusBanner->setText(
            tr("Multiset active: %1 sets loaded (Base Set + official subsets).").arg(data.sets.size()));
        m_statusBanner->show();
    } else {
        m_statusBanner->hide();
    }

    populateSetSelector();
    updateHeaderSummary();
    updateToggleLabels();
    rebuildList();
}

void AchievementsDialog::populateSetSelector() {
    const int previousSelection = m_setCombo->currentData().toInt();
    const bool hadSelection = (m_setCombo->count() > 0);

    m_setCombo->blockSignals(true);
    m_setCombo->clear();

    if (m_data.sets.size() > 1) {
        m_setCombo->addItem(
            tr("All active sets (%1/%2)")
                .arg(m_data.unlockedHardcoreCount())
                .arg(m_data.totalAchievements()),
            -1);
    }

    for (int i = 0; i < m_data.sets.size(); ++i) {
        const auto& set = m_data.sets[i];
        QString label = set.title;
        if (set.type != QStringLiteral("core") && !set.type.isEmpty()) {
            label += QStringLiteral(" [%1]").arg(set.displayTypeLabel());
        }
        label += QStringLiteral(" — %1/%2")
                     .arg(set.unlockedHardcoreCount())
                     .arg(set.achievements.size());
        m_setCombo->addItem(label, i);
    }

    if (hadSelection) {
        const int idx = m_setCombo->findData(previousSelection);
        if (idx >= 0) {
            m_setCombo->setCurrentIndex(idx);
        }
    }
    m_setCombo->blockSignals(false);
}

void AchievementsDialog::updateHeaderSummary() {
    if (!m_data.success) {
        return;
    }

    int unlocked = 0;
    int total = 0;
    int earnedPts = 0;
    int totalPts = 0;

    const int setIdx = m_setCombo->currentData().toInt();
    if (setIdx >= 0 && setIdx < m_data.sets.size()) {
        const auto& set = m_data.sets[setIdx];
        unlocked = set.unlockedHardcoreCount();
        total = static_cast<int>(set.achievements.size());
        earnedPts = set.earnedHardcorePoints();
        totalPts = set.totalPoints();
    } else {
        unlocked = m_data.unlockedHardcoreCount();
        total = m_data.totalAchievements();
        earnedPts = m_data.earnedHardcorePoints();
        totalPts = m_data.totalPoints();
    }

    const int pct = (total > 0) ? qRound((static_cast<double>(unlocked) / total) * 100.0) : 0;
    m_progressBar->setValue(pct);
    m_progressBar->setFormat(QStringLiteral("%1% (%2/%3)").arg(pct).arg(unlocked).arg(total));
    m_summaryLabel->setText(
        tr("%1 of %2 Hardcore achievements · %3 / %4 points")
            .arg(unlocked)
            .arg(total)
            .arg(earnedPts)
            .arg(totalPts));
}

void AchievementsDialog::updateToggleLabels() {
    int missableCount = 0;
    int lockedCount = 0;

    if (m_data.success) {
        const int selectedSetIdx = m_setCombo->currentData().toInt();
        const bool showAllSets = (selectedSetIdx < 0);
        for (int i = 0; i < m_data.sets.size(); ++i) {
            if (!showAllSets && i != selectedSetIdx) {
                continue;
            }
            for (const auto& item : m_data.sets[i].achievements) {
                if (item.type == QStringLiteral("missable")) {
                    ++missableCount;
                }
                if (!item.unlockedHardcore) {
                    ++lockedCount;
                }
            }
        }
    }

    m_missableOnlyBtn->setText(tr("! Missable Only (%1)").arg(missableCount));
    m_lockedOnlyBtn->setText(tr("Locked Only (%1)").arg(lockedCount));
}

void AchievementsDialog::rebuildList() {
    m_listWidget->clear();
    m_badgeTargets.clear();

    if (!m_data.success) {
        return;
    }

    const int selectedSetIdx = m_setCombo->currentData().toInt();
    const bool showAllSets = (selectedSetIdx < 0);
    const bool missableOnly = m_missableOnlyBtn->isChecked();
    const bool lockedOnly = m_lockedOnlyBtn->isChecked();
    const int sortMode = m_sortCombo->currentData().toInt();
    const QString query = m_searchEdit->text().trimmed();

    struct VisibleEntry {
        const AchievementItem* item = nullptr;
        QString setTitle;
        int setIndex = 0;
        int originalIndex = 0;
    };

    QList<VisibleEntry> entries;
    for (int i = 0; i < m_data.sets.size(); ++i) {
        if (!showAllSets && i != selectedSetIdx) {
            continue;
        }
        const auto& set = m_data.sets[i];
        for (int j = 0; j < set.achievements.size(); ++j) {
            const auto& item = set.achievements[j];
            if (missableOnly && item.type != QStringLiteral("missable")) {
                continue;
            }
            if (lockedOnly && item.unlockedHardcore) {
                continue;
            }
            if (!query.isEmpty()
                && !item.title.contains(query, Qt::CaseInsensitive)
                && !item.description.contains(query, Qt::CaseInsensitive)) {
                continue;
            }
            entries.append(VisibleEntry{&item, set.title, i, j});
        }
    }

    std::stable_sort(entries.begin(), entries.end(),
                     [sortMode](const VisibleEntry& a, const VisibleEntry& b) {
                         auto defaultLess = [&]() {
                             if (a.setIndex != b.setIndex) {
                                 return a.setIndex < b.setIndex;
                             }
                             if (a.item->displayOrder != b.item->displayOrder) {
                                 return a.item->displayOrder < b.item->displayOrder;
                             }
                             return a.originalIndex < b.originalIndex;
                         };

                         switch (sortMode) {
                         case SortUnlockedFirst:
                             if (a.item->unlockedHardcore != b.item->unlockedHardcore) {
                                 return a.item->unlockedHardcore && !b.item->unlockedHardcore;
                             }
                             return defaultLess();
                         case SortLockedFirst:
                             if (a.item->unlockedHardcore != b.item->unlockedHardcore) {
                                 return !a.item->unlockedHardcore && b.item->unlockedHardcore;
                             }
                             return defaultLess();
                         case SortPointsDesc:
                             if (a.item->points != b.item->points) {
                                 return a.item->points > b.item->points;
                             }
                             return defaultLess();
                         case SortPointsAsc:
                             if (a.item->points != b.item->points) {
                                 return a.item->points < b.item->points;
                             }
                             return defaultLess();
                         case SortTitleAsc: {
                             const int cmp = QString::compare(a.item->title, b.item->title, Qt::CaseInsensitive);
                             if (cmp != 0) {
                                 return cmp < 0;
                             }
                             return defaultLess();
                         }
                         case SortDefault:
                         default:
                             return defaultLess();
                         }
                     });

    for (const auto& entry : entries) {
        QWidget* rowWidget = createAchievementRowWidget(
            *entry.item, entry.setTitle, showAllSets && m_data.sets.size() > 1);
        auto* listItem = new QListWidgetItem(m_listWidget);
        listItem->setSizeHint(rowWidget->sizeHint().expandedTo(QSize(0, 68)));
        m_listWidget->addItem(listItem);
        m_listWidget->setItemWidget(listItem, rowWidget);
    }
}

QWidget* AchievementsDialog::createAchievementRowWidget(const AchievementItem& item,
                                                        const QString& setTitle,
                                                        bool showSetTag) {
    auto* container = new QWidget(m_listWidget);
    auto* row = new QHBoxLayout(container);
    row->setContentsMargins(8, 6, 8, 6);
    row->setSpacing(10);

    auto* badgeLabel = new QLabel(container);
    badgeLabel->setFixedSize(48, 48);
    badgeLabel->setAlignment(Qt::AlignCenter);
    if (item.unlockedHardcore) {
        badgeLabel->setStyleSheet(QStringLiteral("border: 2px solid #e5c07b; border-radius: 4px;"));
    } else if (item.unlockedSoftcore) {
        badgeLabel->setStyleSheet(QStringLiteral("border: 2px solid #61afef; border-radius: 4px;"));
    } else {
        badgeLabel->setStyleSheet(QStringLiteral("border: 1px solid rgba(255,255,255,0.15); border-radius: 4px;"));
    }

    const QString badgeUrl = item.activeBadgeUrl();
    if (!badgeUrl.isEmpty()) {
        const QPixmap cached = m_client->cachedBadge(badgeUrl);
        if (!cached.isNull()) {
            badgeLabel->setPixmap(cached.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        } else {
            m_badgeTargets[badgeUrl].append(badgeLabel);
            m_client->requestBadge(badgeUrl);
        }
    }
    row->addWidget(badgeLabel);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(2);

    auto* topLine = new QHBoxLayout();
    topLine->setSpacing(6);

    auto* titleLbl = new QLabel(item.title, container);
    QFont tf = titleLbl->font();
    tf.setBold(true);
    titleLbl->setFont(tf);
    topLine->addWidget(titleLbl);

    auto* ptsLbl = new QLabel(tr("(%1 pts)").arg(item.points), container);
    ptsLbl->setStyleSheet(QStringLiteral("color: #9aa0a6;"));
    topLine->addWidget(ptsLbl);

    const QString tLabel = typeTagLabel(item.type);
    if (!tLabel.isEmpty()) {
        auto* tagLbl = new QLabel(tLabel, container);
        tagLbl->setStyleSheet(typeTagStyle(item.type));
        topLine->addWidget(tagLbl);
    }

    if (showSetTag) {
        auto* setLbl = new QLabel(setTitle, container);
        setLbl->setStyleSheet(QStringLiteral(
            "background-color: rgba(198, 120, 221, 0.18); color: #c678dd; "
            "border: 1px solid #c678dd; border-radius: 3px; padding: 1px 5px; font-size: 11px;"));
        topLine->addWidget(setLbl);
    }

    topLine->addStretch(1);

    auto* stateLbl = new QLabel(container);
    if (item.unlockedHardcore) {
        stateLbl->setText(QStringLiteral("Hardcore"));
        stateLbl->setStyleSheet(QStringLiteral("color: #4ec970; font-weight: bold;"));
    } else if (item.unlockedSoftcore) {
        stateLbl->setText(QStringLiteral("Softcore"));
        stateLbl->setStyleSheet(QStringLiteral("color: #e5c07b; font-weight: bold;"));
    } else {
        stateLbl->setText(tr("Locked"));
        stateLbl->setStyleSheet(QStringLiteral("color: #7f848e;"));
    }
    topLine->addWidget(stateLbl);
    textCol->addLayout(topLine);

    auto* descLbl = new QLabel(item.description, container);
    descLbl->setWordWrap(true);
    descLbl->setStyleSheet(QStringLiteral("color: #c8ccd4;"));
    textCol->addWidget(descLbl);

    row->addLayout(textCol, 1);
    return container;
}

void AchievementsDialog::onBadgeReady(const QString& url, const QPixmap& pixmap) {
    if (url == m_data.imageIconUrl) {
        m_gameIconLabel->setPixmap(pixmap.scaled(52, 52, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    const auto targets = m_badgeTargets.take(url);
    for (const QPointer<QLabel>& lbl : targets) {
        if (lbl == nullptr) {
            continue;
        }
        lbl->setPixmap(pixmap.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void AchievementsDialog::openSubsetsWebPage() {
    if (m_gameId <= 0) {
        return;
    }
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("https://retroachievements.org/game/%1").arg(m_gameId)));
}

} // namespace rgba
