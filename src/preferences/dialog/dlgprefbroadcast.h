#pragma once

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

#include "preferences/broadcastsettings.h"
#include "preferences/dialog/dlgpreferencepage.h"
#include "preferences/dialog/ui_dlgprefbroadcastdlg.h"

class ControlProxy;
class QEvent;
class QWidget;
class QModelIndex;

class DlgPrefBroadcast : public DlgPreferencePage, public Ui::DlgPrefBroadcastDlg  {
    Q_OBJECT
  public:
    DlgPrefBroadcast(QWidget *parent,
                     BroadcastSettingsPointer pBroadcastSettings);
    virtual ~DlgPrefBroadcast();

    /// False if at least one connection has passwords with invalid
    /// characters or two Icecast connections have identical mount point
    bool okayToClose() const override;

    QUrl helpUrl() const override;

  public slots:
    /** Apply changes to widget */
    void slotApply() override;
    void slotUpdate() override;
    void slotResetToDefaults() override;
    void broadcastEnabledChanged(double value);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    void checkBoxEnableReconnectChanged(Qt::CheckState state);
    void checkBoxLimitReconnectsChanged(Qt::CheckState state);
    void enableCustomMetadataChanged(Qt::CheckState state);
#else
    void checkBoxEnableReconnectChanged(int value);
    void checkBoxLimitReconnectsChanged(int value);
    void enableCustomMetadataChanged(int value);
#endif
    void connectionListItemSelected(const QModelIndex& selected);

  signals:
    void apply(const QString &);

  private slots:
    void btnCreateConnectionClicked();
    void btnRenameConnectionClicked();
    void btnRemoveConnectionClicked();
    void btnDisconnectAllClicked();
    void onSectionResized();
    /// Marks reserved and duplicate keys and enables the 'Add' button
    void updateCustomMetadataValidity();

  protected:
    void changeEvent(QEvent* pEvent) override;

  private:
    void applyModel();
    void updateModel();
    void selectConnectionRow(int row);
    void selectConnectionRowByName(const QString& rowName);
    void getValuesFromProfile(BroadcastProfilePtr profile);
    void setValuesToProfile(BroadcastProfilePtr profile);

    /// Custom metadata is edited in rows of key and value QLineEdits, in a
    /// QVBoxLayout. The last row is always empty and has an 'Add' button to
    /// turn it into a regular row with a 'Remove' button.
    void appendCustomMetadataRow(const QString& key, const QString& value);
    void appendNewCustomMetadataRow();
    QWidget* createCustomMetadataRow(const QString& key, const QString& value);
    void commitNewCustomMetadataRow(QWidget* pRow);
    void removeCustomMetadataRow(QWidget* pRow);
    void clearCustomMetadataRows();
    QList<QWidget*> customMetadataRows() const;
    /// Includes the last row, so its entry isn't lost when applying
    /// without pressing 'Add' first.
    QMap<QString, QString> customMetadataFromRows() const;
    /// Returns an error message if the key can't be used, an empty
    /// string otherwise
    QString customMetadataKeyError(
            const QString& key, const QSet<QString>& previousKeys) const;
    /// Shows a warning and returns false if there are duplicate or reserved keys
    bool validateCustomMetadataRows();
    /// Inserts the rows into the tab order and sets the label's buddy
    void updateCustomMetadataTabOrder();
    /// Picks light icons for dark themes and vice versa, like DlgPreferences
    void updateCustomMetadataIcons();

    BroadcastSettingsPointer m_pBroadcastSettings;
    BroadcastSettingsModel* m_pSettingsModel;
    ControlProxy* m_pBroadcastEnabled;
    BroadcastProfilePtr m_pProfileListSelection;
    bool m_allProfilesValid;
    QString m_iconsPath;
};
