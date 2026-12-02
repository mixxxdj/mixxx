#pragma once

#include "audio/types.h"
#include "engine/filters/enginefilteriir.h"

class EngineFilterLinkwitzRiley4Low : public EngineFilterIIR<4, IIR_LP> {
    Q_OBJECT
  public:
    EngineFilterLinkwitzRiley4Low(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};


class EngineFilterLinkwitzRiley4High : public EngineFilterIIR<4, IIR_HP> {
    Q_OBJECT
  public:
    EngineFilterLinkwitzRiley4High(muxxx::audio::SampleRate sampleRate, double freqCorner1);
    void setFrequencyCorners(muxxx::audio::SampleRate sampleRate, double freqCorner1);
};
