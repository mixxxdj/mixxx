#pragma once

#include "control/controlbuttonmode.h"
#include "control/controlobject.h"

class ControlPushButton : public ControlObject {
    Q_OBJECT
  public:
    static QString buttonModeToString(muxxx::control::ButtonMode buttonMode) {
        switch (buttonMode) {
        case muxxx::control::ButtonMode::Push:
            return QStringLiteral("Push");
        case muxxx::control::ButtonMode::Toggle:
            return QStringLiteral("Toggle");
        case muxxx::control::ButtonMode::PowerWindow:
            return QStringLiteral("PowerWindow");
        case muxxx::control::ButtonMode::LongPressLatching:
            return QStringLiteral("LongPressLatching");
        case muxxx::control::ButtonMode::Trigger:
            return QStringLiteral("Trigger");
        }
        DEBUG_ASSERT(false);
        return "Unknown";
    }

    ControlPushButton(const ConfigKey& key, bool bPersist = false, double defaultValue = 0.0);
    virtual ~ControlPushButton();

    inline muxxx::control::ButtonMode getButtonMode() const {
        return m_buttonMode;
    }
    void setButtonMode(muxxx::control::ButtonMode mode);
    void setStates(int num_states);
    void setBehavior(muxxx::control::ButtonMode mode, int num_states);

  private:
    void updateBehavior();
    enum muxxx::control::ButtonMode m_buttonMode;
    int m_iNoStates;
};
