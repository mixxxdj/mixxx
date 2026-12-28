#include "library/dlgrelinkpreview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

enum Column {
    kInclude = 0,
    kMissing,
    kProposed,
    kStatus,
    kColumnCount,
};

QTableWidgetItem* textItem(const QString& text) {
    auto* pItem = new QTableWidgetItem(text);
    pItem->setFlags(Qt::ItemIsEnabled);
    pItem->setToolTip(text);
    return pItem;
}

} // namespace

DlgRelinkPreview::DlgRelinkPreview(const QString& intro,
        const QString& startDir,
        const QList<Row>& rows,
        const QString& fileFilter,
        std::function<bool(const QString&)> isInLibrary,
        QWidget* parent)
        : QDialog(parent),
          m_rows(rows),
          m_isInLibrary(std::move(isInLibrary)) {
    setWindowTitle(tr("Relink Missing Tracks"));
    resize(1000, 500);

    auto* pLayout = new QVBoxLayout(this);
    auto* pIntro = new QLabel(intro, this);
    pIntro->setTextFormat(Qt::PlainText);
    pLayout->addWidget(pIntro);

    m_pSelectAll = new QCheckBox(tr("Select all"), this);
    pLayout->addWidget(m_pSelectAll);
    connect(m_pSelectAll, &QCheckBox::clicked, this, &DlgRelinkPreview::selectAll);

    m_pTable = new QTableWidget(rows.size(), kColumnCount, this);
    m_pTable->setHorizontalHeaderLabels(
            {QString(), tr("Missing file"), tr("Proposed file"), tr("Status")});
    m_pTable->verticalHeader()->hide();
    m_pTable->horizontalHeader()->setSectionResizeMode(kInclude, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setSectionResizeMode(kProposed, QHeaderView::Stretch);
    m_pTable->setColumnWidth(kMissing, 220);
    m_pTable->setColumnWidth(kStatus, 260);
    pLayout->addWidget(m_pTable);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_pRelinkButton = pButtons->addButton(QString(), QDialogButtonBox::AcceptRole);
    connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pLayout->addWidget(pButtons);

    for (int row = 0; row < rows.size(); ++row) {
        const Row& data = rows.at(row);
        m_paths.append(QString());
        m_bulk.append(false);

        auto* pCheck = new QTableWidgetItem();
        pCheck->setFlags(Qt::ItemIsUserCheckable);
        pCheck->setCheckState(Qt::Unchecked);
        m_pTable->setItem(row, kInclude, pCheck);
        m_pTable->setItem(row, kMissing, textItem(QFileInfo(data.oldLocation).fileName()));
        m_pTable->setItem(row, kProposed, textItem(QString()));
        m_pTable->setItem(row, kStatus, textItem(QString()));

        if (data.candidates.size() == 1) {
            const QString& path = data.candidates.first();
            const bool exact = path == data.expectedLocation;
            setPath(row,
                    path,
                    exact ? tr("Found") : tr("Check this match"));
            // Only exact matches are ticked in advance
            if (!exact) {
                pCheck->setCheckState(Qt::Unchecked);
            }
        } else if (data.candidates.size() > 1) {
            auto* pCombo = new QComboBox(m_pTable);
            pCombo->addItem(tr("Choose..."));
            for (const QString& path : data.candidates) {
                pCombo->addItem(QDir::toNativeSeparators(path), path);
            }
            m_pTable->setCellWidget(row, kProposed, pCombo);
            m_pTable->item(row, kStatus)->setText(tr("%1 possible files").arg(data.candidates.size()));
            connect(pCombo,
                    QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this,
                    [this, row, pCombo](int index) {
                        setPath(row,
                                pCombo->itemData(index).toString(),
                                index > 0 ? tr("Chosen by you") : QString());
                    });
        } else {
            m_pTable->item(row, kProposed)->setText(tr("No file at the new path"));
            auto* pLocate = new QPushButton(tr("Locate..."), m_pTable);
            m_pTable->setCellWidget(row, kStatus, pLocate);
            connect(pLocate, &QPushButton::clicked, this, [this, row, startDir, fileFilter]() {
                const QString path = QFileDialog::getOpenFileName(this,
                        tr("Locate missing file: %1")
                                .arg(QFileInfo(m_rows.at(row).oldLocation).fileName()),
                        startDir,
                        fileFilter);
                if (!path.isEmpty()) {
                    m_pTable->removeCellWidget(row, kStatus);
                    setPath(row, path, tr("Chosen by you"));
                }
            });
        }
    }

    connect(m_pTable, &QTableWidget::itemChanged, this, [this]() { updateButton(); });
    // Start with every file that is safe to relink ticked
    selectAll(true);
}

void DlgRelinkPreview::setPath(int row, const QString& path, const QString& status) {
    QString text = status;
    bool usable = !path.isEmpty();
    bool preselect = usable;
    bool bulk = usable;
    if (usable) {
        const int other = m_paths.indexOf(path);
        if (other >= 0 && other != row) {
            text = tr("Already used for another track");
            usable = false;
            preselect = false;
            bulk = false;
        } else if (m_isInLibrary(path)) {
            // Relinking would delete the library entry of that file
            text = tr("Already in library: its entry will be removed");
            preselect = false;
            bulk = false;
        }
    }
    m_bulk[row] = bulk;
    m_paths[row] = usable ? path : QString();

    auto* pCheck = m_pTable->item(row, kInclude);
    pCheck->setFlags(usable ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
    pCheck->setCheckState(preselect ? Qt::Checked : Qt::Unchecked);

    if (!m_pTable->cellWidget(row, kProposed)) {
        const QString nativePath = QDir::toNativeSeparators(path);
        m_pTable->item(row, kProposed)->setText(nativePath);
        m_pTable->item(row, kProposed)->setToolTip(nativePath);
    }
    m_pTable->item(row, kStatus)->setText(text);
    m_pTable->item(row, kStatus)->setToolTip(text);
}

QList<std::pair<TrackId, QString>> DlgRelinkPreview::selection() const {
    QList<std::pair<TrackId, QString>> result;
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_pTable->item(row, kInclude)->checkState() == Qt::Checked &&
                !m_paths.at(row).isEmpty()) {
            result.append({m_rows.at(row).trackId, m_paths.at(row)});
        }
    }
    return result;
}

void DlgRelinkPreview::updateButton() {
    // Not all rows exist yet while the table is being filled
    int count = 0;
    for (int row = 0; row < m_paths.size(); ++row) {
        if (m_pTable->item(row, kInclude)->checkState() == Qt::Checked) {
            ++count;
        }
    }
    int selectable = 0;
    int selected = 0;
    for (int row = 0; row < m_paths.size(); ++row) {
        if (m_bulk.at(row)) {
            ++selectable;
            if (m_pTable->item(row, kInclude)->checkState() == Qt::Checked) {
                ++selected;
            }
        }
    }
    m_pSelectAll->setEnabled(selectable > 0);
    m_pSelectAll->setChecked(selectable > 0 && selected == selectable);

    m_pRelinkButton->setText(tr("Relink %1 Track(s)").arg(count));
    m_pRelinkButton->setEnabled(count > 0);
}

void DlgRelinkPreview::selectAll(bool checked) {
    for (int row = 0; row < m_paths.size(); ++row) {
        if (m_bulk.at(row)) {
            m_pTable->item(row, kInclude)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        }
    }
    updateButton();
}

QString DlgRelinkPreview::styleSheetFor(const QWidget* pView) {
    if (!pView) {
        return {};
    }
    const QPalette palette = pView->palette();
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    // Lighter on dark skins, darker on light skins
    const QColor button = base.lightness() < 128
            ? QColor((base.red() * 4 + text.red()) / 5,
                      (base.green() * 4 + text.green()) / 5,
                      (base.blue() * 4 + text.blue()) / 5)
            : base.darker(112);
    return QStringLiteral(
            "QDialog, QMessageBox, QTableWidget, QTreeView, QListView, QLineEdit,"
            " QComboBox QAbstractItemView {"
            " background-color: %1; color: %2; }"
            "QLabel, QCheckBox { color: %2; }"
            "QHeaderView::section, QPushButton, QComboBox {"
            " background-color: %3; color: %2; border: 1px solid %3; padding: 4px 10px; }"
            "QPushButton:hover, QPushButton:focus, QComboBox:focus { border-color: %4; }"
            "QPushButton:disabled { color: gray; }"
            "QToolButton { background-color: %3; border: 1px solid %3; }"
            "QTableWidget { gridline-color: %3; }"
            "QCheckBox::indicator, QTableView::indicator {"
            " width: 12px; height: 12px; border: 1px solid %2; }"
            "QCheckBox::indicator:checked, QTableView::indicator:checked {"
            " background-color: %4; }"
            "QTableView::indicator:disabled { border-color: gray; }")
            .arg(base.name(),
                    text.name(),
                    button.name(),
                    palette.color(QPalette::Highlight).name());
}
