#pragma once

#include "audio/types.h"
#include "engine/filters/enginefilteriir.h"

class EngineFilterButterworth4Low : public EngineFilterIIR<4, IIR_LP> {
    Q_OBJECT
  public:
    EngineFilterButterworth4Low(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};

class EngineFilterButterworth4Band : public EngineFilterIIR<8, IIR_BP> {
    Q_OBJECT
  public:
    EngineFilterButterworth4Band(muxxx::audio::SampleRate sampleRate,
            double freqCorner1,
            double freqCorner2);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate,
            double freqCorner1,
            double freqCorner2);
};

class EngineFilterButterworth4High : public EngineFilterIIR<4, IIR_HP> {
    Q_OBJECT
  public:
    EngineFilterButterworth4High(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};
