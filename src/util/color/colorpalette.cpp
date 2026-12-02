#include "colorpalette.h"

muxxx::RgbColor ColorPalette::nextColor(muxxx::RgbColor color) const {
    //  Return first color if color not in palette ((-1 + 1) % size)
    return at((indexOf(color) + 1) % size());
}

muxxx::RgbColor::optional_t ColorPalette::nextColor(muxxx::RgbColor::optional_t color) const {
    if (color) {
        // If color is the last element in the palette, return no color
        if (indexOf(*color) == size() - 1) {
            return std::nullopt;
        }
        return nextColor(*color);
    }
    return at(0);
}

muxxx::RgbColor ColorPalette::previousColor(muxxx::RgbColor color) const {
    int iIndex = indexOf(color);
    if (iIndex < 0) {
        // Return last color if color not in palette
        iIndex = size() - 1;
    } else {
        iIndex = (iIndex + size() - 1) % size();
    }
    return at(iIndex);
}

muxxx::RgbColor::optional_t ColorPalette::previousColor(muxxx::RgbColor::optional_t color) const {
    if (color) {
        // If color is the first element in the palette, return no color
        if (indexOf(*color) == 0) {
            return std::nullopt;
        }
        return previousColor(*color);
    }
    return at(size() - 1);
}

muxxx::RgbColor ColorPalette::colorForHotcueIndex(unsigned int hotcueIndex) const {
    int colorIndex;
    if (m_colorIndicesByHotcue.isEmpty()) {
        colorIndex = hotcueIndex;
    } else {
        colorIndex = m_colorIndicesByHotcue.at(hotcueIndex % m_colorIndicesByHotcue.size());
    }
    return at(colorIndex % size());
}
