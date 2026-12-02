#include "soundio/portaudioenumerator.h"

#include <portaudio.h>

#include <QLibrary>
#include <QSharedPointer>

#include "audio/types.h"
#include "soundio/sounddevice.h"
#include "soundio/sounddeviceportaudio.h"
#include "util/versionstore.h"

#ifdef Q_OS_IOS
#include "soundio/soundmanagerios.h"
#endif

typedef PaError (*SetJackClientName)(const char* name);

PortAudioEnumerator::PortAudioEnumerator(UserSettingsPointer config, SoundManager* sm)
        : m_pConfig(config),
          m_pSoundManager(sm) {
    initialize();
}

PortAudioEnumerator::~PortAudioEnumerator() {
    deinitialize();
}

void PortAudioEnumerator::initialize() {
    PaError err;
    if (m_initialized) {
        return;
    }

    m_jackSampleRate = muxxx::audio::SampleRate();

#if defined(Q_OS_LINUX)
    setJACKName();
#endif
#ifdef Q_OS_IOS
    muxxx::initializeAVAudioSession();
#endif
    err = Pa_Initialize();
    m_initialized = true;

    if (err != paNoError) {
        qDebug() << "Error:" << Pa_GetErrorText(err);
        m_initialized = false;
        return;
    }

    int iNumDevices = Pa_GetDeviceCount();
    if (iNumDevices < 0) {
        qDebug() << "ERROR: Pa_CountDevices returned" << Pa_GetErrorText(iNumDevices);
        return;
    } else if (iNumDevices == 0) {
        qWarning() << "Pa_CountDevices returned no devices!";
    } else {
        qDebug() << "Pa_CountDevices found" << iNumDevices << "devices";
    }
    qDebug() << "Pa_GetHostApiCount returns" << Pa_GetHostApiCount();

    // PaDeviceInfo structs have a PaHostApiIndex member, but PortAudio
    // unfortunately provides no good way to associate this with a persistent,
    // unique identifier for the API. So, build a QHash to do that and pass
    // it to the SoundDevicePortAudio constructor.
    QHash<PaHostApiIndex, PaHostApiTypeId> paApiIndexToTypeId;
    for (PaHostApiIndex i = 0; i < Pa_GetHostApiCount(); i++) {
        const PaHostApiInfo* api = Pa_GetHostApiInfo(i);
        if (api && QString(api->name) != "skeleton implementation") {
            paApiIndexToTypeId.insert(i, api->type);
        }
    }

    const PaDeviceInfo* deviceInfo;
    for (int i = 0; i < iNumDevices; i++) {
        deviceInfo = Pa_GetDeviceInfo(i);
        qDebug() << "Pa_GetDeviceInfo on" << i << deviceInfo;
        if (!deviceInfo) {
            continue;
        }
        /* deviceInfo fields for quick reference:
            int     structVersion
            const char *    name
            PaHostApiIndex  hostApi
            int     maxInputChannels
            int     maxOutputChannels
            PaTime  defaultLowInputLatency
            PaTime  defaultLowOutputLatency
            PaTime  defaultHighInputLatency
            PaTime  defaultHighOutputLatency
            double  defaultSampleRate
         */
        const auto deviceTypeId = paApiIndexToTypeId.value(deviceInfo->hostApi);
        auto currentDevice = QSharedPointer<SoundDevicePortAudio>::create(
                m_pConfig, m_pSoundManager, deviceInfo, deviceTypeId, i);
        m_devices.push_back(currentDevice);
        if (Pa_GetHostApiInfo(deviceInfo->hostApi)->name == SoundManagerConfig::kAPIJack) {
            m_jackSampleRate = static_cast<muxxx::audio::SampleRate::value_t>(
                    deviceInfo->defaultSampleRate);
        }
    }

    for (PaHostApiIndex i = 0; i < Pa_GetHostApiCount(); i++) {
        const PaHostApiInfo* api = Pa_GetHostApiInfo(i);
        if (api && std::strcmp(api->name, "skeleton implementation")) {
            m_apis.push_back(api->name);
        }
    }
}

std::vector<SoundDevicePointer> PortAudioEnumerator::queryDevices() const {
    if (!m_initialized) {
        return {};
    }

    std::vector<SoundDevicePointer> devices;
    for (const auto& device : m_devices) {
        devices.push_back(device);
    }

    return devices;
}

void PortAudioEnumerator::setJACKName() const {
#ifdef Q_OS_LINUX
    typedef PaError (*SetJackClientName)(const char* name);
    QLibrary portaudio("libportaudio.so.2");
    if (portaudio.load()) {
        SetJackClientName func(
                reinterpret_cast<SetJackClientName>(
                        portaudio.resolve("PaJack_SetClientName")));
        if (func) {
            // PortAudio does not make a copy of the string we provide it so we
            // need to make sure it will last forever so we intentionally leak
            // this string.
            char* jackNameCopy = strdup(VersionStore::applicationName().toLocal8Bit().constData());
            if (!func(jackNameCopy)) {
                qDebug() << "JACK client name set";
            }
        } else {
            qWarning() << "failed to resolve JACK name method";
        }
    } else {
        qWarning() << "failed to load portaudio for JACK rename";
    }
#endif
}

void PortAudioEnumerator::deinitialize() {
    if (!m_initialized) {
        return;
    }

    m_devices.clear();

    PaError err = Pa_Terminate();
    if (err == paNoError) {
        m_initialized = false;
    }
}

QList<muxxx::audio::SampleRate> PortAudioEnumerator::getSampleRates(bool jackSampleRate) const {
    if (jackSampleRate and m_jackSampleRate.isValid()) {
        return {m_jackSampleRate};
    }

    return {};
}
