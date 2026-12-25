#pragma once

#include <QObject>
#include <vector>

#include "soundio/sounddevice.h"

class SoundDeviceEnumerator : public QObject {
  public:
    SoundDeviceEnumerator();
    ~SoundDeviceEnumerator() override;

    virtual std::vector<SoundDevicePointer> queryDevices() const = 0;
    virtual QList<mixxx::audio::SampleRate> getSampleRates(bool jackSampleRate) const = 0;
    virtual QList<QString> getAPIs() const = 0;
    virtual void initialize() = 0;
    virtual void deinitialize() = 0;

    /// Pause audio callbacks and wait for any in-flight callback to finish.
    virtual void pauseCallbacks() {
    }
    /// Resume audio callbacks after device setup completes.
    virtual void resumeCallbacks() {
    }

    bool initialized() const {
        return m_initialized;
    }

  protected:
    bool m_initialized;
};
