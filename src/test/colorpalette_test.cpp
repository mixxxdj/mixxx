#include "util/color/colorpalette.h"

#include <gtest/gtest.h>

#include "test/mixxxtest.h"
#include "util/color/predefinedcolorpalettes.h"

class ColorPaletteTest : public MixxxTest {};

TEST_F(ColorPaletteTest, NextColor) {
    const ColorPalette palette = mixxx::PredefinedColorPalettes::kDefaultHotcueColorPalette;
    ASSERT_TRUE(palette.size() >= 1);
    ASSERT_EQ(palette.nextColor(palette.at(0)), palette.at(1));
    ASSERT_EQ(palette.nextColor(palette.at(palette.size() - 1)), palette.at(0));
}

TEST_F(ColorPaletteTest, PreviousColor) {
    const ColorPalette palette = mixxx::PredefinedColorPalettes::kDefaultHotcueColorPalette;
    ASSERT_TRUE(palette.size() >= 1);
    ASSERT_EQ(palette.previousColor(palette.at(1)), palette.at(0));
    ASSERT_EQ(palette.previousColor(palette.at(0)), palette.at(palette.size() - 1));
}

TEST_F(ColorPaletteTest, NextAndPreviousColorRoundtrip) {
    const ColorPalette palette = mixxx::PredefinedColorPalettes::kDefaultHotcueColorPalette;
    ASSERT_TRUE(palette.size() >= 1);
    ASSERT_EQ(palette.nextColor(palette.previousColor(palette.at(0))), palette.at(0));
    ASSERT_EQ(palette.nextColor(palette.previousColor(palette.at(palette.size() - 1))), palette.at(palette.size() - 1));
    ASSERT_EQ(palette.previousColor(palette.nextColor(palette.at(0))), palette.at(0));
    ASSERT_EQ(palette.previousColor(palette.nextColor(palette.at(palette.size() - 1))), palette.at(palette.size() - 1));
}

TEST_F(ColorPaletteTest, GetNthColor) {
    const auto red = mixxx::RgbColor(0xFF0000);
    const auto green = mixxx::RgbColor(0x00FF00);
    const auto blue = mixxx::RgbColor(0x0000FF);
    const auto notInPalette = mixxx::RgbColor(0x123456);
    const ColorPalette palette(QStringLiteral("test"), {red, green, blue});

    EXPECT_EQ(palette.getNthColor(red, 2), blue);
    EXPECT_EQ(palette.getNthColor(blue, -2), red);

    // "No color" sits between the last and the first color
    EXPECT_EQ(palette.getNthColor(blue, 1), std::nullopt);
    EXPECT_EQ(palette.getNthColor(red, -1), std::nullopt);
    EXPECT_EQ(palette.getNthColor(std::nullopt, 1), red);
    EXPECT_EQ(palette.getNthColor(std::nullopt, -1), blue);

    // More steps than the palette has colors
    EXPECT_EQ(palette.getNthColor(red, 9), green);
    EXPECT_EQ(palette.getNthColor(red, -9), std::nullopt);

    EXPECT_EQ(palette.getNthColor(notInPalette, 0), notInPalette);
    EXPECT_EQ(palette.getNthColor(notInPalette, 1), red);
    EXPECT_EQ(palette.getNthColor(notInPalette, -1), blue);
}
