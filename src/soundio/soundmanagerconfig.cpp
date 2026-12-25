#include "soundio/soundmanagerconfig.h"

#include <QRegularExpression>
#include <QtGlobal>

#include "audio/types.h"
#include "soundio/sounddevice.h"
#include "soundio/soundmanager.h"
#include "soundio/soundmanagerutil.h"
#include "util/cmdlineargs.h"
#include "util/math.h"

const QString SoundManagerConfig::kAPINone = QStringLiteral("None");
const QString SoundManagerConfig::kAPIJack = QStringLiteral("JACK Audio Connection Kit");
const QString SoundManagerConfig::kAPIAlsa = QStringLiteral("ALSA");
const QString SoundManagerConfig::kAPIOss = QStringLiteral("OSS");
const QString SoundManagerConfig::kAPIAsio = QStringLiteral("ASIO");
const QString SoundManagerConfig::kAPIDirectSound = QStringLiteral("Windows DirectSound");
const QString SoundManagerConfig::kAPIWasapi = QStringLiteral("Windows WASAPI");
// NOTE: This is what our patched version of PortAudio uses for the Core Audio
// backend on iOS. If/when upstream supports iOS officially
// (https://github.com/PortAudio/portaudio/pull/881), we may have to update this
const QString SoundManagerConfig::kAPIIosAudio = QStringLiteral("iOS Audio");
const QString SoundManagerConfig::kAPICoreAudio = QStringLiteral("Core Audio");
const QString SoundManagerConfig::kAPIPipewire = QStringLiteral("PipeWire");

const QString SoundManagerConfig::kEmptyComboBox = QStringLiteral("---");
const unsigned int SoundManagerConfig::kDefaultDeckCount = 2;

const int SoundManagerConfig::kDefaultSyncBuffers = 2;

namespace {
const QString xmlRootElement = "SoundManagerConfig";
const QString xmlAttributeApi = "api";
const QString xmlAttributeSampleRate = "samplerate";
const QString xmlAttributeBufferSize = "latency";
const QString xmlAttributeSyncBuffers = "sync_buffers";
const QString xmlAttributeForceNetworkClock = "force_network_clock";
const QString xmlAttributeDeckCount = "deck_count";

const QString xmlElementSoundDevice = "SoundDevice";
const QString xmlAttributeDeviceName = "name";
const QString xmlAttributeAlsaHwDevice = "alsaHwDevice";
const QString xmlAttributeDeviceIndex = "deviceIndex";

const QString xmlElementOutput = "output";
const QString xmlElementInput = "input";

const QRegularExpression kLegacyFormatRegex("((\\d*), )(.*) \\((plug)?(hw:(\\d)+(,(\\d)+))?\\)");
} // namespace

SoundManagerConfig::SoundManagerConfig(SoundManager* pSoundManager)
        : m_api(kAPINone),
          m_sampleRate(kFallbackSampleRate),
          m_deckCount(kDefaultDeckCount),
          m_audioBufferSizeIndex(kDefaultAudioBufferSizeIndex),
          m_syncBuffers(2),
          m_forceNetworkClock(false),
          m_iNumMicInputs(0),
          m_bExternalRecordBroadcastConnected(false),
          m_pSoundManager(pSoundManager) {
    m_configFile = QFileInfo(QDir(CmdlineArgs::Instance().getSettingsPath()).filePath(SOUNDMANAGERCONFIG_FILENAME));
}

/**
 * Read the SoundManagerConfig xml serialization at the predetermined
 * path
 * @returns false if the file can't be read or is invalid XML, true otherwise
 */
bool SoundManagerConfig::readFromDisk() {
    QFile file(m_configFile.absoluteFilePath());
    QDomElement rootElement;
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    if (!m_doc.setContent(&file)) {
        file.close();
        return false;
    }
    file.close();
    rootElement = m_doc.documentElement();

    setAPI(rootElement.attribute(xmlAttributeApi));

    if (m_pSoundManager->isPipewireSelected() and m_api != SoundManagerConfig::kAPIPipewire) {
        // PipeWire check box just changed, current config is useless
        m_doc.clear();
        return false;
    }

    setSampleRate(mixxx::audio::SampleRate(
            rootElement.attribute(xmlAttributeSampleRate, "0").toUInt()));
    // audioBufferSizeIndex is refereed as "latency" in the config file
    setAudioBufferSizeIndex(rootElement.attribute(xmlAttributeBufferSize, "0").toUInt());
    setSyncBuffers(rootElement.attribute(xmlAttributeSyncBuffers, "2").toUInt());
    setForceNetworkClock(rootElement.attribute(xmlAttributeForceNetworkClock,
            "0").toUInt() != 0);
    setDeckCount(rootElement.attribute(xmlAttributeDeckCount,
                                    QString::number(kDefaultDeckCount))
                         .toUInt());

    return true;
}

bool SoundManagerConfig::validateDevices() {
    clearOutputs();
    clearInputs();

    if (m_doc.isNull()) {
        return false;
    }

    VERIFY_OR_DEBUG_ASSERT(m_pSoundManager != nullptr) {
        return false;
    }

    QDomElement rootElement = m_doc.documentElement();
    QDomNodeList devElements(rootElement.elementsByTagName(xmlElementSoundDevice));

    const QList<SoundDevicePointer> soundDevices =
            m_pSoundManager->getDeviceList(m_api, true, true);

    for (int i = 0; i < devElements.count(); ++i) {
        QDomElement devElement(devElements.at(i).toElement());
        if (devElement.isNull()) {
            continue;
        }
        SoundDeviceId deviceIdFromFile;
        deviceIdFromFile.name = devElement.attribute(xmlAttributeDeviceName);
        if (deviceIdFromFile.name.isEmpty()) {
            continue;
        }

        // TODO: remove this ugly hack after Mixxx 2.2.3 is released
        QRegularExpressionMatch match = kLegacyFormatRegex.match(deviceIdFromFile.name);
        if (match.hasMatch()) {
            deviceIdFromFile.name = match.captured(3);
            deviceIdFromFile.alsaHwDevice = match.captured(5);
            deviceIdFromFile.deviceIndex = match.captured(2).toInt();
        } else {
            deviceIdFromFile.alsaHwDevice = devElement.attribute(xmlAttributeAlsaHwDevice);
            deviceIdFromFile.deviceIndex = devElement.attribute(xmlAttributeDeviceIndex).toInt();
        }

        int devicesMatchingByName = 0;
        for (const auto& soundDevice : soundDevices) {
            SoundDeviceId hardwareDeviceId = soundDevice->getDeviceId();
            if (hardwareDeviceId.name == deviceIdFromFile.name) {
                devicesMatchingByName++;
            }
        }

        QDomNodeList outElements(devElement.elementsByTagName(xmlElementOutput));
        QDomNodeList inElements(devElement.elementsByTagName(xmlElementInput));

        if (devicesMatchingByName == 0) {
            continue;
        } else if (devicesMatchingByName == 1) {
            // There is only one device with this name, so it is unambiguous
            // which it is. Neither the alsaHwDevice nor deviceIndex are
            // very reliable as persistent identifiers across restarts of Mixxx.
            // Set deviceIdFromFile's alsaHwDevice and deviceIndex to match
            // the hardwareDeviceId so operator== works for SoundDeviceId.
            for (const auto& soundDevice : soundDevices) {
                SoundDeviceId hardwareDeviceId = soundDevice->getDeviceId();
                if (hardwareDeviceId.name == deviceIdFromFile.name) {
                    deviceIdFromFile.alsaHwDevice = hardwareDeviceId.alsaHwDevice;
                    deviceIdFromFile.deviceIndex = hardwareDeviceId.deviceIndex;
                }
            }
        } else {
            // It is not clear which hardwareDeviceId corresponds to the device
            // listed in the configuration file using only the name.
            if (!deviceIdFromFile.alsaHwDevice.isEmpty()) {
                // If using ALSA, attempt to match based on the ALSA device name.
                // This is reliable between restarts of Mixxx until the user
                // unplugs an audio interface or restarts Linux.
                // NOTE(Be): I am not sure if there is a way to assign a
                // persistent ALSA device name across restarts of Linux for
                // multiple devices with the same name. This might be possible
                // somehow with a udev rule matching device serial numbers, but
                // I have not tested this.
                for (const auto& soundDevice : soundDevices) {
                    SoundDeviceId hardwareDeviceId = soundDevice->getDeviceId();
                    if (hardwareDeviceId.name == deviceIdFromFile.name
                            && hardwareDeviceId.alsaHwDevice == deviceIdFromFile.alsaHwDevice) {
                        deviceIdFromFile.deviceIndex = hardwareDeviceId.deviceIndex;
                        break;
                    }
                }
            } else {
                // Check if the one of the matching devices has the configured in and output channels
                for (const auto& soundDevice : soundDevices) {
                    SoundDeviceId hardwareDeviceId = soundDevice->getDeviceId();
                    if (hardwareDeviceId.name == deviceIdFromFile.name &&
                            soundDevice->getNumOutputChannels() >=
                                    outElements.count() &&
                            soundDevice->getNumInputChannels() >=
                                    inElements.count()) {
                        deviceIdFromFile.deviceIndex = hardwareDeviceId.deviceIndex;
                        break;
                    }
                }
            }
        }

        for (int j = 0; j < outElements.count(); ++j) {
            QDomElement outElement(outElements.at(j).toElement());
            if (outElement.isNull()) {
                continue;
            }
            AudioOutput out(AudioOutput::fromXML(outElement));
            if (out.getType() == AudioPathType::Invalid) {
                continue;
            }
            bool dupe(false);
            for (const AudioOutput& otherOut : std::as_const(m_outputs)) {
                if (out == otherOut
                        && out.getChannelGroup() == otherOut.getChannelGroup()) {
                    dupe = true;
                    break;
                }
            }
            if (dupe) {
                continue;
            }

            addOutput(deviceIdFromFile, out);
        }
        for (int j = 0; j < inElements.count(); ++j) {
            QDomElement inElement(inElements.at(j).toElement());
            if (inElement.isNull()) {
                continue;
            }
            AudioInput in(AudioInput::fromXML(inElement));
            if (in.getType() == AudioPathType::Invalid) {
                continue;
            }
            bool dupe(false);
            for (const AudioInput& otherIn : std::as_const(m_inputs)) {
                if (in == otherIn
                        && in.getChannelGroup() == otherIn.getChannelGroup()) {
                    dupe = true;
                    break;
                }
            }
            if (dupe) {
                continue;
            }
            addInput(deviceIdFromFile, in);
        }
    }
    return true;
}

bool SoundManagerConfig::writeToDisk() const {
    QDomDocument doc(xmlRootElement);
    QDomElement docElement(doc.createElement(xmlRootElement));
    docElement.setAttribute(xmlAttributeApi, m_api);
    docElement.setAttribute(xmlAttributeSampleRate, m_sampleRate.value());
    docElement.setAttribute(xmlAttributeBufferSize, m_audioBufferSizeIndex);
    docElement.setAttribute(xmlAttributeSyncBuffers, m_syncBuffers);
    docElement.setAttribute(xmlAttributeForceNetworkClock, m_forceNetworkClock);
    docElement.setAttribute(xmlAttributeDeckCount, m_deckCount);
    doc.appendChild(docElement);

    const QSet<SoundDeviceId> deviceIds = getDevices();
    for (const auto& deviceId : deviceIds) {
        QDomElement devElement(doc.createElement(xmlElementSoundDevice));
        devElement.setAttribute(xmlAttributeDeviceName, deviceId.name);
        devElement.setAttribute(xmlAttributeDeviceIndex, deviceId.deviceIndex);
        if (m_api == SoundManagerConfig::kAPIAlsa) {
            devElement.setAttribute(xmlAttributeAlsaHwDevice, deviceId.alsaHwDevice);
        }

        for (auto it = m_inputs.constFind(deviceId);
                it != m_inputs.constEnd() && it.key() == deviceId;
                ++it) {
            QDomElement inElement(doc.createElement(xmlElementInput));
            it.value().toXML(&inElement);
            devElement.appendChild(inElement);
        }

        for (auto it = m_outputs.constFind(deviceId);
                it != m_outputs.constEnd() && it.key() == deviceId;
                ++it) {
            QDomElement outElement(doc.createElement(xmlElementOutput));
            it.value().toXML(&outElement);
            devElement.appendChild(outElement);
        }
        docElement.appendChild(devElement);
    }

    QFile file(m_configFile.absoluteFilePath());
    if (!file.open(QIODevice::Truncate | QIODevice::WriteOnly)) {
        return false;
    }
    file.write(doc.toString().toUtf8());
    file.close();
    return true;
}

QString SoundManagerConfig::getAPI() const {
    return m_api;
}

void SoundManagerConfig::setAPI(const QString &api) {
    // SoundManagerConfig doesn't necessarily have access to a SoundManager
    // instance, so I can't check for input validity here -- bkgood
    m_api = api;
    setSampleRate(m_sampleRate);
    setAudioBufferSizeIndex(m_audioBufferSizeIndex);
}

/**
 * Checks that the API in the object is valid according to the list of APIs
 * given by SoundManager.
 * @returns false if the API is not found in SoundManager's list, otherwise
 *          true
 */
bool SoundManagerConfig::checkAPI() {
    VERIFY_OR_DEBUG_ASSERT(m_pSoundManager != nullptr) {
        return false;
    }
    if (!m_pSoundManager->getHostAPIList().contains(m_api) && m_api != kAPINone) {
        return false;
    }
    return true;
}

mixxx::audio::SampleRate SoundManagerConfig::getSampleRate() const {
    return m_sampleRate;
}

void SoundManagerConfig::setSampleRate(mixxx::audio::SampleRate sampleRate) {
    // making sure we don't divide by zero elsewhere
    const bool extendedRate = sampleRate.value() == 88200 ||
            sampleRate.value() == 176400 || sampleRate.value() == 192000;
    const bool restrictRate = m_api != kAPIAsio && m_api != kAPIJack &&
            m_api != kAPIPipewire;
    m_sampleRate = sampleRate.isValid() && !(restrictRate && extendedRate)
            ? sampleRate
            : kFallbackSampleRate;
}

unsigned int SoundManagerConfig::getSyncBuffers() const {
    return m_syncBuffers;
}

void SoundManagerConfig::setSyncBuffers(unsigned int syncBuffers) {
    // making sure we don't divide by zero elsewhere
    m_syncBuffers = qMin(syncBuffers, (unsigned int)2);
}

bool SoundManagerConfig::getForceNetworkClock() const {
    return m_forceNetworkClock;
}

void SoundManagerConfig::setForceNetworkClock(bool force) {
    m_forceNetworkClock = force;
}

/**
 * Checks that the sample rate in the object is valid according to the list of
 * sample rates given by SoundManager.
 * @returns false if the sample rate is not found in SoundManager's list,
 *          otherwise true
 */
bool SoundManagerConfig::checkSampleRate(const SoundManager &soundManager) {
    if (!soundManager.getSampleRates(m_api).contains(m_sampleRate)) {
        return false;
    }
    return true;
}

unsigned int SoundManagerConfig::getDeckCount() const {
    return m_deckCount;
}

void SoundManagerConfig::setDeckCount(unsigned int deckCount) {
    m_deckCount = deckCount;
}

void SoundManagerConfig::setCorrectDeckCount(int configuredDeckCount) {
    int minimum_deck_count = 0;

    const QSet<SoundDeviceId> deviceIds = getDevices();
    for (const auto& deviceId : deviceIds) {
        for (auto it = m_inputs.constFind(deviceId);
                it != m_inputs.constEnd() && it.key() == deviceId;
                ++it) {
            const int index = it.value().getIndex();
            const AudioPathType type = it.value().getType();
            if ((type == AudioPathType::Deck ||
                        type == AudioPathType::VinylControl ||
                        type == AudioPathType::Auxiliary) &&
                    index + 1 > minimum_deck_count) {
                qDebug() << "Found an input connection above current deck count";
                minimum_deck_count = index + 1;
            }
        }
        for (auto it = m_outputs.constFind(deviceId);
                it != m_outputs.constEnd() && it.key() == deviceId;
                ++it) {
            const int index = it.value().getIndex();
            const AudioPathType type = it.value().getType();
            if (type == AudioPathType::Deck && index + 1 > minimum_deck_count) {
                qDebug() << "Found an output connection above current deck count";
                minimum_deck_count = index + 1;
            }
        }
    }

    if (minimum_deck_count > configuredDeckCount) {
        m_deckCount = minimum_deck_count;
    } else {
        m_deckCount = configuredDeckCount;
    }
}

unsigned int SoundManagerConfig::getAudioBufferSizeIndex() const {
    return m_audioBufferSizeIndex;
}

// This reflects the configured value only. In case of JACK the
// setting of the JACK server is used.
unsigned int SoundManagerConfig::getFramesPerBuffer() const {
    if (m_api == SoundManagerConfig::kAPIPipewire) {
        unsigned int audioBufferSizeIndex = m_audioBufferSizeIndex;
        VERIFY_OR_DEBUG_ASSERT(audioBufferSizeIndex > 0 &&
                audioBufferSizeIndex <= kMaxStandardAudioBufferSizeIndex) {
            const int index1024frames = 5;
            audioBufferSizeIndex = index1024frames;
        }

        // audioBufferSize combobox contains from 64 to 4096 frames
        return 1 << (audioBufferSizeIndex + 5);
    } else if (m_api == SoundManagerConfig::kAPIJack) {
        // in case of jack we configure the frames/period
        if (m_audioBufferSizeIndex ==
                static_cast<unsigned int>(
                        JackAudioBufferSizeIndex::Size4096fpp)) {
            return 4096;
        } else if (m_audioBufferSizeIndex ==
                static_cast<unsigned int>(
                        JackAudioBufferSizeIndex::Size2048fpp)) {
            return 2048;
        }
        // default is auto <= 1024
        // The Jack buffer size can change at any time, so we
        // need buffers for the maximum of 1024 (limited by Portaudio).
        return 1024;
    }

    // With the other APIs we calc the frames per buffer form the sample rate

    // endless loop otherwise
    unsigned int audioBufferSizeIndex = m_audioBufferSizeIndex;
    VERIFY_OR_DEBUG_ASSERT(audioBufferSizeIndex > 0) {
        audioBufferSizeIndex = kDefaultAudioBufferSizeIndex;
    }

    return calculateFramesPerBuffer(m_sampleRate, audioBufferSizeIndex);
}

unsigned int SoundManagerConfig::calculateFramesPerBuffer(
        mixxx::audio::SampleRate sampleRate, unsigned int audioBufferSizeIndex) {
    VERIFY_OR_DEBUG_ASSERT(sampleRate.isValid()) {
        sampleRate = kFallbackSampleRate;
    }
    VERIFY_OR_DEBUG_ASSERT(audioBufferSizeIndex > 0 &&
            audioBufferSizeIndex <= kMaxAudioBufferSizeIndex) {
        audioBufferSizeIndex = kDefaultAudioBufferSizeIndex;
    }
    const unsigned int sampleRateKhz = static_cast<unsigned int>(sampleRate / 1000);
    const unsigned int firstBufferFrames = std::bit_ceil(sampleRateKhz);
    if (audioBufferSizeIndex > kMaxStandardAudioBufferSizeIndex) {
        return firstBufferFrames >> (audioBufferSizeIndex - kMaxStandardAudioBufferSizeIndex);
    }
    return firstBufferFrames << (audioBufferSizeIndex - 1);
}

// Set the audio buffer size
// @warning This IS NOT a value in milliseconds, or a number of frames per
// buffer. It is an index, where 1 is the first power-of-two buffer size (in
// frames) which corresponds to a latency greater than or equal to 1 ms, 2 is
// the second, etc. This is so that latency values are roughly equivalent
// between different sample rates.
void SoundManagerConfig::setAudioBufferSizeIndex(unsigned int sizeIndex) {
    // latency should be either the min of kMaxAudioBufferSizeIndex and the passed value
    // if it's 0, pretend it was 1 -- bkgood
    if (m_api != kAPIAsio && sizeIndex > kMaxStandardAudioBufferSizeIndex) {
        sizeIndex = static_cast<unsigned int>(AudioBufferSizeIndex::Size5xms);
    }
    m_audioBufferSizeIndex = sizeIndex != 0 ? math_min(sizeIndex, kMaxAudioBufferSizeIndex) : 1;
}

void SoundManagerConfig::addOutput(const SoundDeviceId &device, const AudioOutput &out) {
    m_outputs.insert(device, out);
}

void SoundManagerConfig::addInput(const SoundDeviceId &device, const AudioInput &in) {
    m_inputs.insert(device, in);
    if (in.getType() == AudioPathType::Microphone) {
        m_iNumMicInputs++;
    } else if (in.getType() == AudioPathType::RecordBroadcast) {
        m_bExternalRecordBroadcastConnected = true;
    }
}

QMultiHash<SoundDeviceId, AudioOutput> SoundManagerConfig::getOutputs() const {
    return m_outputs;
}

QMultiHash<SoundDeviceId, AudioInput> SoundManagerConfig::getInputs() const {
    return m_inputs;
}

QMultiHash<SoundDeviceId, AudioOutput>& SoundManagerConfig::getOutputsRef() {
    return m_outputs;
}

QMultiHash<SoundDeviceId, AudioInput>& SoundManagerConfig::getInputsRef() {
    return m_inputs;
}

void SoundManagerConfig::clearOutputs() {
    m_outputs.clear();
}

void SoundManagerConfig::clearInputs() {
    m_inputs.clear();
    m_iNumMicInputs = 0;
    m_bExternalRecordBroadcastConnected = false;
}

bool SoundManagerConfig::hasMicInputs() {
    return m_iNumMicInputs;
}

bool SoundManagerConfig::hasExternalRecordBroadcast() {
    return m_bExternalRecordBroadcastConnected;
}

/**
 * Loads default values for API, main output, sample rate and/or latency.
 * @param soundManager pointer to SoundManager instance to load data from
 * @param flags Bitfield to determine which defaults to load, use something
 *              like SoundManagerConfig::API | SoundManagerConfig::DEVICES to
 *              load default API and main device.
 */
void SoundManagerConfig::loadDefaults(SoundManager* soundManager, unsigned int flags) {
    if (flags & SoundManagerConfig::API) {
        QList<QString> apiList = soundManager->getHostAPIList();
        if (!apiList.isEmpty()) {
#ifdef __LINUX__
            // Check if PipeWire checkbox selected
            if (m_pSoundManager->isPipewireSelected()) {
                setAPI(SoundManagerConfig::kAPIPipewire);
                // Check for JACK and use that if it's available, otherwise use ALSA
            } else if (apiList.contains(SoundManagerConfig::kAPIJack)) {
                setAPI(SoundManagerConfig::kAPIJack);
            } else {
                setAPI(SoundManagerConfig::kAPIAlsa);
            }
#endif
#ifdef __WINDOWS__
            // WASAPI works with the built-in audio of any Windows machine and
            // shares the device with other applications. ASIO is not a safe
            // default: most built-in audio has no ASIO driver, and one that
            // does can still reject every sample rate (Realtek ASIO does),
            // which left a fresh install without sound. DirectSound is a
            // legacy API, kept only for a system without WASAPI
            auto deviceList = soundManager->getDeviceList(
                    SoundManagerConfig::kAPIWasapi, true, false);
            if (apiList.contains(SoundManagerConfig::kAPIWasapi) && !deviceList.isEmpty()) {
                setAPI(SoundManagerConfig::kAPIWasapi);
            } else {
                setAPI(SoundManagerConfig::kAPIDirectSound);
            }
#endif
#ifdef Q_OS_IOS
            setAPI(SoundManagerConfig::kAPIIosAudio);
#elif defined(Q_OS_MACOS)
            setAPI(SoundManagerConfig::kAPICoreAudio);
#endif
        }
    }

    mixxx::audio::SampleRate defaultSampleRate = kFallbackSampleRate;
    if (flags & SoundManagerConfig::DEVICES) {
        clearOutputs();
        clearInputs();
        const QList<SoundDevicePointer> outputDevices =
                soundManager->getDeviceList(m_api, true, false);
        SoundDevicePointer pMainDevice;
#ifdef __WINDOWS__
        // Unlike DirectSound, WASAPI does not list the system's default
        // output first, so pick it explicitly.
        const int defaultOutputIndex =
                soundManager->getDefaultOutputDeviceIndex(m_api);
#endif
        for (const auto& pDevice : outputDevices) {
            if (pDevice->getNumOutputChannels() < 2) {
                continue;
            }
            if (!pMainDevice) {
                pMainDevice = pDevice;
            }
#ifdef __WINDOWS__
            if (defaultOutputIndex >= 0 &&
                    pDevice->getDeviceId().deviceIndex == defaultOutputIndex) {
                pMainDevice = pDevice;
                break;
            }
#else
            break;
#endif
        }
        if (pMainDevice) {
            AudioOutput mainOut(AudioPathType::Main,
                    0,
                    mixxx::audio::ChannelCount::stereo(),
                    0);
            addOutput(pMainDevice->getDeviceId(), mainOut);
            defaultSampleRate = pMainDevice->getDefaultSampleRate();
        }
    }
    if (flags & SoundManagerConfig::OTHER) {
        QList<mixxx::audio::SampleRate> sampleRates = soundManager->getSampleRates(m_api);
        if (sampleRates.contains(defaultSampleRate)) {
            m_sampleRate = defaultSampleRate;
        } else if (sampleRates.contains(kFallbackSampleRate)) {
            m_sampleRate = kFallbackSampleRate;
        } else if (!sampleRates.isEmpty()) {
            m_sampleRate = sampleRates.first();
        } else {
            qWarning() << "got empty sample rate list from SoundManager, this is a bug";
            m_sampleRate = kFallbackSampleRate;
        }
        m_audioBufferSizeIndex = kDefaultAudioBufferSizeIndex;
    }

    m_syncBuffers = kDefaultSyncBuffers;
    m_forceNetworkClock = false;
}

QSet<SoundDeviceId> SoundManagerConfig::getDevices() const {
    QSet<SoundDeviceId> devices;
    devices.reserve(m_outputs.size() + m_inputs.size());
    for (auto it = m_outputs.constBegin(); it != m_outputs.constEnd(); ++it) {
        devices.insert(it.key());
    }
    for (auto it = m_inputs.constBegin(); it != m_inputs.constEnd(); ++it) {
        devices.insert(it.key());
    }
    return devices;
}
