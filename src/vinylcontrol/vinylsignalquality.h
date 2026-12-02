#pragma once

#include "vinylcontrol/defs_vinylcontrol.h"

struct VinylSignalQualityReport {
    unsigned char processor;
    float timecode_quality;
    float angle;
    unsigned char scope[MUXXX_VINYL_SCOPE_SIZE*MUXXX_VINYL_SCOPE_SIZE];
};

class VinylSignalQualityListener {
  public:
    virtual void onVinylSignalQualityUpdate(const VinylSignalQualityReport& report) = 0;
};
