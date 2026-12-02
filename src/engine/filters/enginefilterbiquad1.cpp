#include "engine/filters/enginefilterbiquad1.h"

#include "moc_enginefilterbiquad1.cpp"

EngineFilterBiquad1LowShelving::EngineFilterBiquad1LowShelving(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    m_startFromDry = true;
    setFrequencyCorners(sampleRate, centerFreq, Q, 0);
}

void EngineFilterBiquad1LowShelving::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q,
        double dBgain) {
    format_fidspec(m_spec, sizeof(m_spec), "LsBq/%.10f/%.10f", Q, dBgain);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}

EngineFilterBiquad1Peaking::EngineFilterBiquad1Peaking(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    m_startFromDry = true;
    setFrequencyCorners(sampleRate, centerFreq, Q, 0);
}

void EngineFilterBiquad1Peaking::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q,
        double dBgain) {
    format_fidspec(m_spec, sizeof(m_spec), "PkBq/%.10f/%.10f", Q, dBgain);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}

EngineFilterBiquad1HighShelving::EngineFilterBiquad1HighShelving(
        muxxx::audio::SampleRate sampleRate, double centerFreq, double Q) {
    m_startFromDry = true;
    setFrequencyCorners(sampleRate, centerFreq, Q, 0);
}

void EngineFilterBiquad1HighShelving::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q,
        double dBgain) {
    format_fidspec(m_spec, sizeof(m_spec), "HsBq/%.10f/%.10f", Q, dBgain);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}

EngineFilterBiquad1Low::EngineFilterBiquad1Low(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q,
        bool startFromDry) {
    m_startFromDry = startFromDry;
    setFrequencyCorners(sampleRate, centerFreq, Q);
}

void EngineFilterBiquad1Low::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    format_fidspec(m_spec, sizeof(m_spec), "LpBq/%.10f", Q);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}

EngineFilterBiquad1Band::EngineFilterBiquad1Band(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    setFrequencyCorners(sampleRate, centerFreq, Q);
}

void EngineFilterBiquad1Band::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    format_fidspec(m_spec, sizeof(m_spec), "BpBq/%.10f", Q);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}

EngineFilterBiquad1High::EngineFilterBiquad1High(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q,
        bool startFromDry) {
    m_startFromDry = startFromDry;
    setFrequencyCorners(sampleRate, centerFreq, Q);
}

void EngineFilterBiquad1High::setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
        double centerFreq,
        double Q) {
    format_fidspec(m_spec, sizeof(m_spec), "HpBq/%.10f", Q);
    setCoefs(m_spec, sizeof(m_spec), sampleRate, centerFreq);
}
