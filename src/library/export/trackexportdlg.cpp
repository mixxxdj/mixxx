#include "library/export/trackexportdlg.h"

#include <QMessageBox>

#include "moc_trackexportdlg.cpp"
#include "util/assert.h"

TrackExportDlg::TrackExportDlg(QWidget* pParent,
        UserSettingsPointer pConfig,
        TrackExportWorker* worker)
        : QDialog(pParent),
          Ui::DlgTrackExport(),
          m_pConfig(pConfig),
          m_worker(worker) {
    setupUi(this);
    connect(cancelButton,
            &QPushButton::clicked,
            this,
            &TrackExportDlg::cancelButtonClicked);
    exportProgress->setMinimum(0);
    exportProgress->setMaximum(1);
    exportProgress->setValue(0);
    statusLabel->setText("");
    setModal(true);

    connect(m_worker,
            &TrackExportWorker::progress,
            this,
            &TrackExportDlg::slotProgress);
    connect(m_worker,
            &TrackExportWorker::progressFinished,
            this,
            [this]() { finish(true); });
    connect(m_worker,
            &TrackExportWorker::askOverwriteMode,
            this,
            &TrackExportDlg::slotAskOverwriteMode);
    connect(m_worker,
            &TrackExportWorker::canceled,
            this,
            &TrackExportDlg::cancelButtonClicked);
}

void TrackExportDlg::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    VERIFY_OR_DEBUG_ASSERT(m_worker) {
        qDebug() << "Programming error: did not initialize m_worker";
        return;
    }
    m_worker->start();
}

void TrackExportDlg::slotProgress(const QString& filename, int progress, int count) {
    if (progress == count) {
        statusLabel->setText(tr("Export finished"));
    } else {
        statusLabel->setText(tr("Exporting %1").arg(filename));
    }
    exportProgress->setMinimum(0);
    exportProgress->setMaximum(count);
    exportProgress->setValue(progress);
}

void TrackExportDlg::slotAskOverwriteMode(
        const QString& filename,
        std::promise<TrackExportWorker::OverwriteAnswer>* promise) {
    QMessageBox question_box(
            QMessageBox::Warning,
            tr("Overwrite Existing File?"),
            tr("\"%1\" already exists, overwrite?").arg(filename),
            QMessageBox::Cancel);

    QPushButton* pSkip = question_box.addButton(
            tr("&Skip"), QMessageBox::NoRole);
    QPushButton* pSkipAll = question_box.addButton(
            tr("Skip &All"), QMessageBox::NoRole);
    QPushButton* pOverwrite = question_box.addButton(
            tr("&Overwrite"), QMessageBox::YesRole);
    QPushButton* pOverwriteAll = question_box.addButton(
            tr("Over&write All"), QMessageBox::YesRole);
    question_box.setDefaultButton(pSkip);

    question_box.exec();
    auto* pBtn = question_box.clickedButton();
    if (pBtn == pSkip) {
        promise->set_value(TrackExportWorker::OverwriteAnswer::SKIP);
    } else if (pBtn == pSkipAll) {
        promise->set_value(TrackExportWorker::OverwriteAnswer::SKIP_ALL);
    } else if (pBtn == pOverwrite) {
        promise->set_value(TrackExportWorker::OverwriteAnswer::OVERWRITE);
    } else if (pBtn == pOverwriteAll) {
        promise->set_value(TrackExportWorker::OverwriteAnswer::OVERWRITE_ALL);
    } else {
        // Cancel
        promise->set_value(TrackExportWorker::OverwriteAnswer::CANCEL);
    }
}

void TrackExportDlg::cancelButtonClicked() {
    finish(false);
}

void TrackExportDlg::finish(bool completed) {
    if (m_finished) {
        return;
    }
    m_finished = true;

    m_worker->stop();
    m_worker->wait();

    if (!m_worker->errorMessage().isEmpty()) {
        QMessageBox errorBox(
                QMessageBox::Warning,
                tr("Export Error"),
                m_worker->errorMessage(),
                QMessageBox::Ok,
                this);
        if (m_worker->failedCount() > 0) {
            errorBox.setDetailedText(m_worker->failedTracks().join("\n"));
        }
        errorBox.exec();
    } else if (completed && m_worker->failedCount() > 0) {
        const int failedCount = m_worker->failedCount();
        const QString summaryText = failedCount == 1
                ? tr("Export completed, but %n file could not be exported "
                     "because it was missing or inaccessible.",
                          nullptr,
                          failedCount)
                : tr("Export completed, but %n files could not be exported "
                     "because they were missing or inaccessible.",
                          nullptr,
                          failedCount);

        QMessageBox warningBox(
                QMessageBox::Warning,
                tr("Export Summary"),
                summaryText,
                QMessageBox::Ok,
                this);
        warningBox.setDetailedText(m_worker->failedTracks().join("\n"));
        warningBox.exec();
    }

    hide();
    accept();
}
