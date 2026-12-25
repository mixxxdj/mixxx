#include "library/savedsearch/dlgsavesearch.h"

#include <QFormLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include "moc_dlgsavesearch.cpp"

DlgSaveSearch::DlgSaveSearch(
        const QString& initialQuery,
        const QString& initialName,
        QWidget* pParent)
        : QDialog(pParent),
          m_pNameEdit(new QLineEdit(this)),
          m_pQueryEdit(new QLineEdit(this)),
          m_pButtonBox(new QDialogButtonBox(
                  QDialogButtonBox::Save | QDialogButtonBox::Cancel, this)) {
    setWindowTitle(initialName.isEmpty() ? tr("Save Search") : tr("Edit Saved Search"));
    setModal(true);
    setMinimumWidth(380);

    m_pNameEdit->setText(initialName);
    m_pNameEdit->setPlaceholderText(tr("e.g. 80s Rock"));
    m_pQueryEdit->setText(initialQuery);
    m_pQueryEdit->setPlaceholderText(tr("e.g. year:>1979 year:<1990 genre:Rock"));

    auto* pFormLayout = new QFormLayout();
    pFormLayout->addRow(tr("Name:"), m_pNameEdit);
    pFormLayout->addRow(tr("Query:"), m_pQueryEdit);

    auto* pMainLayout = new QVBoxLayout(this);
    pMainLayout->addLayout(pFormLayout);
    pMainLayout->addWidget(m_pButtonBox);

    connect(m_pButtonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_pButtonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_pNameEdit, &QLineEdit::textChanged, this, &DlgSaveSearch::slotValidate);
    connect(m_pQueryEdit, &QLineEdit::textChanged, this, &DlgSaveSearch::slotValidate);

    slotValidate();

    // Focus name input and select all text for immediate typing
    m_pNameEdit->setFocus();
    m_pNameEdit->selectAll();
}

void DlgSaveSearch::slotValidate() {
    auto* pSaveButton = m_pButtonBox->button(QDialogButtonBox::Save);
    if (pSaveButton) {
        pSaveButton->setEnabled(!getName().isEmpty() && !getQuery().isEmpty());
    }
}
