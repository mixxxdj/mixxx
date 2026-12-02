#pragma once
#include "util/color/colorpalette.h"

namespace muxxx {

class PredefinedColorPalettes {
  public:
    static const ColorPalette kMuxxxHotcueColorPalette;
    static const ColorPalette kSeratoTrackMetadataHotcueColorPalette;
    static const ColorPalette kSeratoDJProHotcueColorPalette;
    static const ColorPalette kRekordboxCOLD1HotcueColorPalette;
    static const ColorPalette kRekordboxCOLD2HotcueColorPalette;
    static const ColorPalette kRekordboxCOLORFULHotcueColorPalette;

    static const ColorPalette kMuxxxTrackColorPalette;
    static const ColorPalette kRekordboxTrackColorPalette;
    static const ColorPalette kSeratoDJProTrackColorPalette;
    static const ColorPalette kTraktorProTrackColorPalette;
    static const ColorPalette kVirtualDJTrackColorPalette;

    static const ColorPalette kMuxxxKeyColorPalette;
    static const ColorPalette kTraktorKeyColorPalette;
    static const ColorPalette kMIKKeyColorPalette;
    static const ColorPalette kProtKeyColorPalette;
    static const ColorPalette kDeutKeyColorPalette;
    static const ColorPalette kTritKeyColorPalette;

    static const ColorPalette kDefaultHotcueColorPalette;
    static const ColorPalette kDefaultTrackColorPalette;
    static const ColorPalette kDefaultKeyColorPalette;

    static const QList<ColorPalette> kPalettes;
    static const muxxx::RgbColor kDefaultCueColor;
    static const muxxx::RgbColor kDefaultLoopColor;
};

} // namespace muxxx
