#include "library/savedsearch/savedsearchfeature.h"

#include <QMenu>
#include <QMessageBox>
#include <QSqlQuery>
#include <vector>

#include "library/dao/trackschema.h"
#include "library/library.h"
#include "library/queryutil.h"
#include "library/savedsearch/dlgsavesearch.h"
#include "library/searchqueryparser.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "moc_savedsearchfeature.cpp"
#include "util/assert.h"
#include "util/duration.h"
#include "widget/wlibrarysidebar.h"
#include "widget/wsearchlineedit.h"

SavedSearchFeature::SavedSearchFeature(Library* pLibrary, UserSettingsPointer pConfig)
        : LibraryFeature(pLibrary, pConfig, QStringLiteral("savedsearch")),
          m_pTrackCollection(pLibrary->trackCollectionManager()->internalCollection()),
          m_storage(m_pTrackCollection->database()),
          m_pSidebarModel(std::make_unique<TreeItemModel>(this)),
          m_savedSearchTableModel(
                  this,
                  pLibrary->trackCollectionManager(),
                  "mixxx.db.model.savedsearch"),
          m_pSidebarWidget(nullptr) {
    m_pSidebarModel->setRootItem(TreeItem::newRoot(this));
    if (m_pTrackCollection) {
        connect(m_pTrackCollection,
                &TrackCollection::tracksAdded,
                this,
                &SavedSearchFeature::slotRebuildChildModel);
        connect(m_pTrackCollection,
                &TrackCollection::tracksChanged,
                this,
                &SavedSearchFeature::slotRebuildChildModel);
        connect(m_pTrackCollection,
                &TrackCollection::tracksRemoved,
                this,
                &SavedSearchFeature::slotRebuildChildModel);
    }
    slotRebuildChildModel();
}

QVariant SavedSearchFeature::title() {
    return tr("Saved Searches");
}

TreeItemModel* SavedSearchFeature::sidebarModel() const {
    return m_pSidebarModel.get();
}

void SavedSearchFeature::bindSidebarWidget(WLibrarySidebar* pSidebarWidget) {
    m_pSidebarWidget = pSidebarWidget;
}

void SavedSearchFeature::bindSearchboxWidget(WSearchLineEdit* pSearchboxWidget) {
    m_pSearchboxWidget = pSearchboxWidget;
}

void SavedSearchFeature::activate() {
    emit saveModelState();
    m_savedSearchTableModel.select();
    emit showTrackModel(&m_savedSearchTableModel);
    emit enableCoverArtDisplay(true);
}

void SavedSearchFeature::activateChild(const QModelIndex& index) {
    const auto id = idFromIndex(index);
    if (!id.isValid()) {
        return;
    }

    SavedSearch search;
    if (!m_storage.readSavedSearch(id, &search)) {
        return;
    }

    m_activeSearchId = id;
    emit saveModelState();
    // Reusing BaseSqlTableModel::search which invokes SearchQueryParser
    m_savedSearchTableModel.search(search.query);
    emit showTrackModel(&m_savedSearchTableModel);
    emit enableCoverArtDisplay(true);
    emit featureSelect(this, index);
}

void SavedSearchFeature::onRightClick(const QPoint& globalPos) {
    QMenu menu(m_pSidebarWidget);
    QAction* pCreateAction = menu.addAction(tr("Create New Saved Search..."));
    connect(pCreateAction, &QAction::triggered, this, [this]() {
        QString initialQuery;
        if (m_pSearchboxWidget) {
            initialQuery = m_pSearchboxWidget->getSearchText().trimmed();
        }
        slotCreateSavedSearch(initialQuery);
    });
    menu.exec(globalPos);
}

void SavedSearchFeature::onRightClickChild(const QPoint& globalPos, const QModelIndex& index) {
    m_lastRightClickedIndex = index;
    QMenu menu(m_pSidebarWidget);
    QAction* pEditAction = menu.addAction(tr("Edit..."));
    connect(pEditAction, &QAction::triggered, this, &SavedSearchFeature::slotEditSavedSearch);
    QAction* pDeleteAction = menu.addAction(tr("Delete"));
    connect(pDeleteAction, &QAction::triggered, this, &SavedSearchFeature::slotDeleteSavedSearch);
    menu.exec(globalPos);
}

void SavedSearchFeature::renameItem(const QModelIndex& index) {
    m_lastRightClickedIndex = index;
    slotEditSavedSearch();
}

void SavedSearchFeature::deleteItem(const QModelIndex& index) {
    m_lastRightClickedIndex = index;
    slotDeleteSavedSearch();
}

void SavedSearchFeature::slotCreateSavedSearch(const QString& initialQuery) {
    DlgSaveSearch dlg(initialQuery, QString(), m_pSidebarWidget);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const auto id = m_storage.createSavedSearch(dlg.getName(), dlg.getQuery());
    if (id.isValid()) {
        slotRebuildChildModel();
        const QModelIndex newIndex = indexFromId(id);
        if (newIndex.isValid()) {
            if (m_pSidebarWidget) {
                m_pSidebarWidget->selectChildIndex(newIndex, false);
            }
            activateChild(newIndex);
        }
    }
}

void SavedSearchFeature::slotEditSavedSearch() {
    const auto id = idFromIndex(m_lastRightClickedIndex);
    if (!id.isValid()) {
        return;
    }

    SavedSearch search;
    if (!m_storage.readSavedSearch(id, &search)) {
        return;
    }

    DlgSaveSearch dlg(search.query, search.name, m_pSidebarWidget);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    if (m_storage.updateSavedSearch(id, dlg.getName(), dlg.getQuery())) {
        slotRebuildChildModel();
        if (m_activeSearchId == id) {
            m_savedSearchTableModel.search(dlg.getQuery());
            emit showTrackModel(&m_savedSearchTableModel);
        }
    }
}

void SavedSearchFeature::slotDeleteSavedSearch() {
    const auto id = idFromIndex(m_lastRightClickedIndex);
    if (!id.isValid()) {
        return;
    }

    SavedSearch search;
    if (!m_storage.readSavedSearch(id, &search)) {
        return;
    }

    const auto response = QMessageBox::question(
            m_pSidebarWidget,
            tr("Delete Saved Search"),
            tr("Are you sure you want to delete the saved search \"%1\"?").arg(search.name),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
    if (response != QMessageBox::Yes) {
        return;
    }

    if (m_storage.deleteSavedSearch(id)) {
        if (m_activeSearchId == id) {
            m_activeSearchId = SavedSearchId();
            m_savedSearchTableModel.search(QString());
        }
        slotRebuildChildModel();
    }
}

void SavedSearchFeature::slotRebuildChildModel() {
    TreeItem* pRootItem = m_pSidebarModel->getRootItem();
    VERIFY_OR_DEBUG_ASSERT(pRootItem != nullptr) {
        return;
    }
    m_pSidebarModel->removeRows(0, pRootItem->childRows());

    std::vector<std::unique_ptr<TreeItem>> modelRows;
    const auto searches = m_storage.readAllSavedSearches();
    modelRows.reserve(searches.size());

    for (const auto& search : searches) {
        const auto summary = calculateSearchSummary(search.query);
        const QString label = formatLabel(search.name, summary.count, summary.durationSeconds);
        auto pItem = std::make_unique<TreeItem>(label, QVariant::fromValue(search.id));
        modelRows.push_back(std::move(pItem));
    }

    m_pSidebarModel->insertTreeItemRows(std::move(modelRows), 0);
}

SavedSearchFeature::SavedSearchSummary SavedSearchFeature::calculateSearchSummary(
        const QString& query) const {
    SavedSearchSummary summary{0, 0.0};
    if (!m_pTrackCollection) {
        return summary;
    }

    QStringList searchColumns = {
            LIBRARYTABLE_ARTIST,
            LIBRARYTABLE_ALBUM,
            LIBRARYTABLE_ALBUMARTIST,
            TRACKLOCATIONSTABLE_LOCATION,
            LIBRARYTABLE_GROUPING,
            LIBRARYTABLE_COMMENT,
            LIBRARYTABLE_TITLE,
            LIBRARYTABLE_GENRE,
            LIBRARYTABLE_CRATE};

    SearchQueryParser parser(m_pTrackCollection, std::move(searchColumns));
    const std::unique_ptr<QueryNode> pQueryNode = parser.parseQuery(query, QString());
    const QString filter = pQueryNode ? pQueryNode->toSql() : QString();

    QString whereClause = QStringLiteral("WHERE (mixxx_deleted=0 AND fs_deleted=0)");
    if (!filter.isEmpty()) {
        whereClause += QStringLiteral(" AND (%1)").arg(filter);
    }

    const QString sql = QStringLiteral(
            "SELECT COUNT(*), COALESCE(SUM(duration), 0) FROM library_cache_view %1")
                                .arg(whereClause);

    QSqlQuery sqlQuery(m_pTrackCollection->database());
    sqlQuery.setForwardOnly(true);
    if (!sqlQuery.exec(sql)) {
        LOG_FAILED_QUERY(sqlQuery);
        return summary;
    }

    if (sqlQuery.next()) {
        summary.count = sqlQuery.value(0).toInt();
        summary.durationSeconds = sqlQuery.value(1).toDouble();
    }
    return summary;
}

QString SavedSearchFeature::formatLabel(
        const QString& name, int count, double durationSeconds) {
    if (count > 0) {
        return QStringLiteral("%1 (%2) %3")
                .arg(name,
                        QString::number(count),
                        mixxx::Duration::formatTime(
                                durationSeconds,
                                mixxx::Duration::Precision::SECONDS));
    } else {
        return QStringLiteral("%1 (%2)").arg(name, QString::number(count));
    }
}

SavedSearchId SavedSearchFeature::idFromIndex(const QModelIndex& index) const {
    TreeItem* pTreeItem = m_pSidebarModel->getItem(index);
    if (!pTreeItem) {
        return SavedSearchId();
    }
    return pTreeItem->getData().value<SavedSearchId>();
}

QModelIndex SavedSearchFeature::indexFromId(SavedSearchId id) const {
    TreeItem* pRoot = m_pSidebarModel->getRootItem();
    if (!pRoot) {
        return QModelIndex();
    }
    for (int row = 0; row < pRoot->childRows(); ++row) {
        QModelIndex childIndex = m_pSidebarModel->index(row, 0);
        if (idFromIndex(childIndex) == id) {
            return childIndex;
        }
    }
    return QModelIndex();
}
