#pragma once
#include <QObject>

#include "preferences/constants.h"
#include "preferences/usersettings.h"
#include "util/screensaver.h"

namespace muxxx {

class ScreensaverManager : public QObject {
    Q_OBJECT
  public:
    ScreensaverManager(UserSettingsPointer pConfig, QObject* pParent = nullptr);
    ~ScreensaverManager();

    void setStatus(muxxx::preferences::ScreenSaver status);

    muxxx::preferences::ScreenSaver status() {
        return m_inhibitScreensaver;
    }
  public slots:
    void slotCurrentPlayingDeckChanged(int deck);

  private:
    const UserSettingsPointer m_pConfig;
    muxxx::preferences::ScreenSaver m_inhibitScreensaver;
};

} // namespace muxxx
