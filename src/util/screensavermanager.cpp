#include "util/screensavermanager.h"

#include "mixer/playerinfo.h"
#include "moc_screensavermanager.cpp"

namespace muxxx {

ScreensaverManager::ScreensaverManager(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent), m_pConfig(pConfig) {
    m_inhibitScreensaver =
            pConfig->getValue(ConfigKey("[Config]", "InhibitScreensaver"),
                    muxxx::preferences::ScreenSaver::On);
    pConfig->setValue(ConfigKey("[Config]", "InhibitScreensaver"), m_inhibitScreensaver);
    if (m_inhibitScreensaver == muxxx::preferences::ScreenSaver::On) {
        muxxx::ScreenSaverHelper::inhibit();
    }
}

ScreensaverManager::~ScreensaverManager() {
    if (m_inhibitScreensaver != muxxx::preferences::ScreenSaver::Off) {
        muxxx::ScreenSaverHelper::uninhibit();
    }
}

void ScreensaverManager::setStatus(muxxx::preferences::ScreenSaver newInhibit) {
    if (m_inhibitScreensaver != muxxx::preferences::ScreenSaver::Off) {
        muxxx::ScreenSaverHelper::uninhibit();
    }

    if (newInhibit == muxxx::preferences::ScreenSaver::On ||
            (newInhibit == muxxx::preferences::ScreenSaver::OnPlay &&
                    PlayerInfo::instance().getCurrentPlayingDeck() != -1)) {
        muxxx::ScreenSaverHelper::inhibit();
    }
    m_pConfig->setValue(ConfigKey("[Config]", "InhibitScreensaver"), newInhibit);
    m_inhibitScreensaver = newInhibit;
}

void ScreensaverManager::slotCurrentPlayingDeckChanged(int deck) {
    if (m_inhibitScreensaver != muxxx::preferences::ScreenSaver::OnPlay) {
        return;
    }
    if (deck == -1) {
        // If no deck is playing, allow the screensaver to run.
        muxxx::ScreenSaverHelper::uninhibit();
    } else {
        muxxx::ScreenSaverHelper::inhibit();
    }
}

} // namespace muxxx
