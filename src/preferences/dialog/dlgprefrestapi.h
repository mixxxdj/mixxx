#pragma once

#include <memory>

#include "preferences/dialog/dlgpreferencepage.h"
#include "preferences/dialog/ui_dlgprefrestapidlg.h"
#include "preferences/usersettings.h"

namespace muxxx { namespace network { namespace rest { class RestApiServer; }}}

class QWidget;

class DlgPrefRestApi : public DlgPreferencePage, public Ui::DlgPrefRestApiDlg {
    Q_OBJECT
  public:
    DlgPrefRestApi(QWidget* pParent,
            UserSettingsPointer pConfig,
            std::shared_ptr<muxxx::network::rest::RestApiServer> pRestApiServer = nullptr);

  public slots:
    void slotUpdate() override;
    void slotApply() override;
    void slotResetToDefaults() override;

  private slots:
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    void slotEnabledChanged(Qt::CheckState state);
#else
    void slotEnabledChanged(int state);
#endif
    void slotStartStopClicked();
    void slotOpenInBrowserClicked();

  private:
    void refreshStatus();
    void updateControlsEnabled();
    bool applySettingsFromUi(bool startAfterApply);
    QUrl apiBaseUrl() const;

    UserSettingsPointer m_pConfig;
    std::shared_ptr<muxxx::network::rest::RestApiServer> m_pRestApiServer;
};
