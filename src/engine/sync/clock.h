#pragma once
#include "track/bpm.h"

class Clock {
  public:
    virtual ~Clock() = default;

    virtual double getBeatDistance() const = 0;
    virtual void updateLeaderBeatDistance(double beatDistance) = 0;

    virtual muxxx::Bpm getBpm() const = 0;
    virtual void updateLeaderBpm(muxxx::Bpm bpm) = 0;
};
