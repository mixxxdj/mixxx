#pragma once

#include <QCoreApplication>
#include <QDialog>
#include <QList>
#include <functional>
#include <utility>

#include "track/trackid.h"

class QCheckBox;
class QPushButton;
class QTableWidget;

/// Lets the user review the proposed new files before anything is changed.
class DlgRelinkPreview : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(DlgRelinkPreview)

  public:
    struct Row {
        TrackId trackId;
        QString oldLocation;
        QString expectedLocation;
        QStringList candidates;
    };

    DlgRelinkPreview(const QString& intro,
            const QString& startDir,
            const QList<Row>& rows,
            const QString& fileFilter,
            std::function<bool(const QString&)> isInLibrary,
            QWidget* parent = nullptr);

    /// The ticked tracks with their new location.
    QList<std::pair<TrackId, QString>> selection() const;

    /// Colors taken from the skinned track table, for all relink dialogs.
    static QString styleSheetFor(const QWidget* pView);

  private:
    void setPath(int row, const QString& path, const QString& status);
    void updateButton();
    void selectAll(bool checked);

    const QList<Row> m_rows;
    const std::function<bool(const QString&)> m_isInLibrary;
    QStringList m_paths;
    /// Rows that "Select all" may tick
    QList<bool> m_bulk;
    QCheckBox* m_pSelectAll;
    QTableWidget* m_pTable;
    QPushButton* m_pRelinkButton;
};
