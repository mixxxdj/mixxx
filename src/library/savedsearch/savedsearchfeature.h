#pragma once

#include <QPointer>
#include <memory>

#include "library/libraryfeature.h"
#include "library/librarytablemodel.h"
#include "library/savedsearch/savedsearchstorage.h"
#include "library/treeitemmodel.h"

class QAction;
class TrackCollection;
class WLibrarySidebar;
class WSearchLineEdit;

/// LibraryFeature representing the "Saved Searches" section in the sidebar.
/// Manages the list of saved search queries and activates filtered track views.
class SavedSearchFeature : public LibraryFeature {
    Q_OBJECT
  public:
    SavedSearchFeature(Library* pLibrary, UserSettingsPointer pConfig);
    ~SavedSearchFeature() override = default;

    QVariant title() override;
    TreeItemModel* sidebarModel() const override;
    bool hasTrackTable() override {
        return true;
    }

    void bindSidebarWidget(WLibrarySidebar* pSidebarWidget) override;
    void bindSearchboxWidget(WSearchLineEdit* pSearchboxWidget);

  public slots:
    void activate() override;
    void activateChild(const QModelIndex& index) override;
    void onRightClick(const QPoint& globalPos) override;
    void onRightClickChild(const QPoint& globalPos, const QModelIndex& index) override;
    void deleteItem(const QModelIndex& index) override;
    void renameItem(const QModelIndex& index) override;

    /// Prompts to save a search query, pre-filling with initialQuery if given.
    void slotCreateSavedSearch(const QString& initialQuery = QString());

  private slots:
    void slotEditSavedSearch();
    void slotDeleteSavedSearch();
    void slotRebuildChildModel();

  private:
    SavedSearchId idFromIndex(const QModelIndex& index) const;
    QModelIndex indexFromId(SavedSearchId id) const;

    struct SavedSearchSummary {
        int count;
        double durationSeconds;
    };

    SavedSearchSummary calculateSearchSummary(const QString& query) const;
    static QString formatLabel(const QString& name, int count, double durationSeconds);

    TrackCollection* m_pTrackCollection;
    SavedSearchStorage m_storage;
    std::unique_ptr<TreeItemModel> m_pSidebarModel;
    LibraryTableModel m_savedSearchTableModel;
    WLibrarySidebar* m_pSidebarWidget;
    QPointer<WSearchLineEdit> m_pSearchboxWidget;
    QModelIndex m_lastRightClickedIndex;
    SavedSearchId m_activeSearchId;
};
