#pragma once

#include <QDialog>
#include <QDialogButtonBox>
#include <QLineEdit>

/// Dialog for creating or editing a saved search.
/// Prompts the user for a name and presents an editable query field.
class DlgSaveSearch : public QDialog {
    Q_OBJECT
  public:
    explicit DlgSaveSearch(
            const QString& initialQuery = QString(),
            const QString& initialName = QString(),
            QWidget* pParent = nullptr);
    ~DlgSaveSearch() override = default;

    QString getName() const {
        return m_pNameEdit->text().trimmed();
    }

    QString getQuery() const {
        return m_pQueryEdit->text().trimmed();
    }

  private slots:
    void slotValidate();

  private:
    QLineEdit* m_pNameEdit;
    QLineEdit* m_pQueryEdit;
    QDialogButtonBox* m_pButtonBox;
};
