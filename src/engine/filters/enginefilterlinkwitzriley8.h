#pragma once

#include "audio/types.h"
#include "engine/filters/enginefilteriir.h"

class EngineFilterLinkwitzRiley8Low : public EngineFilterIIR<8, IIR_LP> {
    Q_OBJECT
  public:
    EngineFilterLinkwitzRiley8Low(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};


class EngineFilterLinkwitzRiley8High : public EngineFilterIIR<8, IIR_HP> {
    Q_OBJECT
  public:
    EngineFilterLinkwitzRiley8High(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};
