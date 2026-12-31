#pragma once

#include <QDialog>
#include <future>

#include "library/export/trackexportworker.h"
#include "library/export/ui_dlgtrackexport.h"
#include "preferences/usersettings.h"
#include "track/track_decl.h"

class QString;

class TrackExportDlg : public QDialog, public Ui::DlgTrackExport {
    Q_OBJECT
  public:
    enum class OverwriteMode {
        ASK,
        OVERWRITE_ALL,
        SKIP_ALL,
    };

    // The dialog is prepared, but not shown on construction.  Does not
    // take ownership of the export worker.
    TrackExportDlg(QWidget* pParent, UserSettingsPointer pConfig, TrackExportWorker* worker);
    virtual ~TrackExportDlg() {
    }

  public slots:
    void slotProgress(const QString& filename, int progress, int count);
    void slotAskOverwriteMode(
            const QString& filename,
            std::promise<TrackExportWorker::OverwriteAnswer>* promise);
    void cancelButtonClicked();

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    // The worker's completion signal may arrive after cancellation has started,
    // so this guard prevents the summary from being shown twice.
    void finish(bool completed = true);

    bool m_finished = false;
    UserSettingsPointer m_pConfig;
    TrackPointerList m_tracks;
    TrackExportWorker* m_worker;
};
