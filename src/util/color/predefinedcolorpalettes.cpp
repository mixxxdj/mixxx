#include "predefinedcolorpalettes.h"

namespace {

// Default Muxxx Hotcue Color Palette
constexpr muxxx::RgbColor kColorMuxxxRed(0xC50A08);
constexpr muxxx::RgbColor kColorMuxxxGreen(0x32BE44);
constexpr muxxx::RgbColor kColorMuxxxCeleste(0x42D4F4);
constexpr muxxx::RgbColor kColorMuxxxYellow(0xF8D200);
constexpr muxxx::RgbColor kColorMuxxxBlue(0x0044FF);
constexpr muxxx::RgbColor kColorMuxxxPurple(0xAF00CC);
constexpr muxxx::RgbColor kColorMuxxxPink(0xFCA6D7);
constexpr muxxx::RgbColor kColorMuxxxWhite(0xF2F2FF);

// Default Muxxx Track Color Palette
constexpr muxxx::RgbColor kMuxxxTrackColorDarkRed(0x880000);
constexpr muxxx::RgbColor kMuxxxTrackColorRed(0xFF0000);
constexpr muxxx::RgbColor kMuxxxTrackColorDarkOrange(0xFF8800);
constexpr muxxx::RgbColor kMuxxxTrackColorLemonGlacier(0xFFFF00);
constexpr muxxx::RgbColor kMuxxxTrackColorChartreuse(0x88FF00);
constexpr muxxx::RgbColor kMuxxxTrackColorElectricGreen(0x00FF00);
constexpr muxxx::RgbColor kMuxxxTrackColorIndiaGreen(0x008800);
constexpr muxxx::RgbColor kMuxxxTrackColorDarkCyan(0x008888);
constexpr muxxx::RgbColor kMuxxxTrackColorDodgerBlue(0x0088FF);
constexpr muxxx::RgbColor kMuxxxTrackColorBlue(0x0000FF);
constexpr muxxx::RgbColor kMuxxxTrackColorNavyBlue(0x000088);
constexpr muxxx::RgbColor kMuxxxTrackColorMardiGras(0x8800088);
constexpr muxxx::RgbColor kMuxxxTrackColorVividViolet(0xAA00FF);
constexpr muxxx::RgbColor kMuxxxTrackColorFuchsia(0xFF00FF);
constexpr muxxx::RgbColor kMuxxxTrackColorViolet(0xFF88FF);
constexpr muxxx::RgbColor kMuxxxTrackColorWhite(0xFFFFFF);
constexpr muxxx::RgbColor kMuxxxTrackColorAqua(0x00FFFF);
constexpr muxxx::RgbColor kMuxxxTrackColorSpringGreen(0x00FF88);
constexpr muxxx::RgbColor kMuxxxTrackColorBattleshipGrey(0x888888);

// Rekordbox Track Color Palette
constexpr muxxx::RgbColor kRekordboxTrackColorPink(0xF870F8);
constexpr muxxx::RgbColor kRekordboxTrackColorRed(0xF80000);
constexpr muxxx::RgbColor kRekordboxTrackColorOrange(0xF8A030);
constexpr muxxx::RgbColor kRekordboxTrackColorYellow(0xF8E331);
constexpr muxxx::RgbColor kRekordboxTrackColorGreen(0x1EE000);
constexpr muxxx::RgbColor kRekordboxTrackColorAqua(0x16C0F8);
constexpr muxxx::RgbColor kRekordboxTrackColorBlue(0x0150F8);
constexpr muxxx::RgbColor kRekordboxTrackColorPurple(0x9808F8);

// Rekordbox Hotcue Color Palette
constexpr muxxx::RgbColor kRekordboxHotcueColor1(0xDE44CF);
constexpr muxxx::RgbColor kRekordboxHotcueColor2(0xB432FF);
constexpr muxxx::RgbColor kRekordboxHotcueColor3(0xAA42FF);
constexpr muxxx::RgbColor kRekordboxHotcueColor4(0x6473FF);
constexpr muxxx::RgbColor kRekordboxHotcueColor5(0x305AFF);
constexpr muxxx::RgbColor kRekordboxHotcueColor6(0x50B4FF);
constexpr muxxx::RgbColor kRekordboxHotcueColor7(0x00E0FF);
constexpr muxxx::RgbColor kRekordboxHotcueColor8(0x1FA382);
constexpr muxxx::RgbColor kRekordboxHotcueColor9(0x10B176);
constexpr muxxx::RgbColor kRekordboxHotcueColor10(0x28E214);
constexpr muxxx::RgbColor kRekordboxHotcueColor11(0xA5E116);
constexpr muxxx::RgbColor kRekordboxHotcueColor12(0xB4BE04);
constexpr muxxx::RgbColor kRekordboxHotcueColor13(0xC3AF04);
constexpr muxxx::RgbColor kRekordboxHotcueColor14(0xE0641B);
constexpr muxxx::RgbColor kRekordboxHotcueColor15(0xE62828);
constexpr muxxx::RgbColor kRekordboxHotcueColor16(0xFF127B);

// Traktor Track Color Palette
constexpr muxxx::RgbColor kTraktorProTrackColorRed(0xFA4B35);
constexpr muxxx::RgbColor kTraktorProTrackColorOrange(0xFF8402);
constexpr muxxx::RgbColor kTraktorProTrackColorYellow(0xFFF700);
constexpr muxxx::RgbColor kTraktorProTrackColorGreen(0x00F329);
constexpr muxxx::RgbColor kTraktorProTrackColorBlue(0x0187FF);
constexpr muxxx::RgbColor kTraktorProTrackColorViolet(0xA669FF);
constexpr muxxx::RgbColor kTraktorProTrackColorMagenta(0xFE55EA);

// Serato Track Metadata Hotcue Color Palette
// The Serato DJ Pro hotcue colors, shown in the GUI, are stored as these
// colors into the Serato's file metadata.
// Original these colors where shown in the obsolete Serato DJ Intro.
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorRed(0xCC0000);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorOrange(0xCC4400);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorBrown(0xCC8800);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorYellow(0xCCCC00);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorEmerald(0x88CC00);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorKelly(0x44CC00);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorGreen(0x00CC00);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorSea(0x00CC44);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorJade(0x00CC88);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorTurquoise(0x00CCCC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorTeal(0x0088CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorBlue(0x0044CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorDarkBlue(0x0000CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorViolet(0x4400CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorPurple(0x8800CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorFuchsia(0xCC00CC);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorMagenta(0xCC0088);
constexpr muxxx::RgbColor kSeratoTrackMetadataHotcueColorCarmine(0xCC0044);

// Serato DJ Pro Hotcue Color Palette
constexpr muxxx::RgbColor kSeratoDJProHotcueColorRed1(0xC02626);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorOrange1(0xDB4E27);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorOrange2(0xF8821A);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorYellow(0xFAC313);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorGreen1(0x4EB648);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorGreen2(0x006838);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorGreen3(0x1FAD26);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorGreen4(0x8DC63F);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorBlue1(0x2B3673);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorCyan(0x1DBEBD);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorBlue2(0x0F88CA);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorDarkBlue1(0x16308B);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorDarkBlue2(0x173BA2);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorViolet1(0x5C3F97);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorViolet2(0x6823B6);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorMagenta(0xCE359E);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorPurple(0xDC1D49);
constexpr muxxx::RgbColor kSeratoDJProHotcueColorRed2(0xC71136);

// Serato DJ Pro Track Color Palette (as shown in library column)
constexpr muxxx::RgbColor kSeratoDJProTrackColorGrey1(0x333333);
constexpr muxxx::RgbColor kSeratoDJProTrackColorGrey2(0x555555);
constexpr muxxx::RgbColor kSeratoDJProTrackColorPink1(0x993399);
constexpr muxxx::RgbColor kSeratoDJProTrackColorPink2(0x993377);
constexpr muxxx::RgbColor kSeratoDJProTrackColorRed1(0x993355);
constexpr muxxx::RgbColor kSeratoDJProTrackColorRed2(0x993333);
constexpr muxxx::RgbColor kSeratoDJProTrackColorOrange(0x995533);
constexpr muxxx::RgbColor kSeratoDJProTrackColorBrown1(0x997733);
constexpr muxxx::RgbColor kSeratoDJProTrackColorBrown2(0x999933);
constexpr muxxx::RgbColor kSeratoDJProTrackColorBrown3(0x779933);
constexpr muxxx::RgbColor kSeratoDJProTrackColorGreen1(0x559933);
constexpr muxxx::RgbColor kSeratoDJProTrackColorGreen2(0x339933);
constexpr muxxx::RgbColor kSeratoDJProTrackColorGreen3(0x339955);
constexpr muxxx::RgbColor kSeratoDJProTrackColorTurquoise1(0x339977);
constexpr muxxx::RgbColor kSeratoDJProTrackColorTurquoise2(0x339999);
constexpr muxxx::RgbColor kSeratoDJProTrackColorTurquoise3(0x337799);
constexpr muxxx::RgbColor kSeratoDJProTrackColorBlue(0x335599);
constexpr muxxx::RgbColor kSeratoDJProTrackColorPurple1(0x333399);
constexpr muxxx::RgbColor kSeratoDJProTrackColorPurple2(0x553399);
constexpr muxxx::RgbColor kSeratoDJProTrackColorPurple3(0x773399);

// VirtualDJ Track Color Palette
constexpr muxxx::RgbColor kVirtualDJTrackColorRed(0xFF0000);
constexpr muxxx::RgbColor kVirtualDJTrackColorYellow(0xFFFF00);
constexpr muxxx::RgbColor kVirtualDJTrackColorGreen(0x00FF00);
constexpr muxxx::RgbColor kVirtualDJTrackColorCyan(0x00FFFF);
constexpr muxxx::RgbColor kVirtualDJTrackColorBlue(0x0000FF);
constexpr muxxx::RgbColor kVirtualDJTrackColorFuchsia(0xFF00FF);
constexpr muxxx::RgbColor kVirtualDJTrackColorWhite(0xFFFFFF);

// Default Muxxx Key Color Palette (obtained from Muxxx Keywheel)

constexpr muxxx::RgbColor kMuxxxKeyColor1(0xFC4949);
constexpr muxxx::RgbColor kMuxxxKeyColor2(0xFE642D);
constexpr muxxx::RgbColor kMuxxxKeyColor3(0xF98C27);
constexpr muxxx::RgbColor kMuxxxKeyColor4(0xFED600);
constexpr muxxx::RgbColor kMuxxxKeyColor5(0x99FE00);
constexpr muxxx::RgbColor kMuxxxKeyColor6(0x42FE3E);
constexpr muxxx::RgbColor kMuxxxKeyColor7(0x0AD58F);
constexpr muxxx::RgbColor kMuxxxKeyColor8(0x0AE7E7);
constexpr muxxx::RgbColor kMuxxxKeyColor9(0x04C9FE);
constexpr muxxx::RgbColor kMuxxxKeyColor10(0x3D8AFD);
constexpr muxxx::RgbColor kMuxxxKeyColor11(0xAC64FE);
constexpr muxxx::RgbColor kMuxxxKeyColor12(0xFD3FEA);

// Traktor Key Color Palette
// NOTE: C Major is 1d in Open Key Notation

constexpr muxxx::RgbColor kTraktorKeyColor1(0xB960A2);
constexpr muxxx::RgbColor kTraktorKeyColor2(0x8269AB);
constexpr muxxx::RgbColor kTraktorKeyColor3(0x527FC0);
constexpr muxxx::RgbColor kTraktorKeyColor4(0x3CC0EF);
constexpr muxxx::RgbColor kTraktorKeyColor5(0x5BC1CE);
constexpr muxxx::RgbColor kTraktorKeyColor6(0x4CB686);
constexpr muxxx::RgbColor kTraktorKeyColor7(0x73B629);
constexpr muxxx::RgbColor kTraktorKeyColor8(0x9FC516);
constexpr muxxx::RgbColor kTraktorKeyColor9(0xFDD615);
constexpr muxxx::RgbColor kTraktorKeyColor10(0xF28B2E);
constexpr muxxx::RgbColor kTraktorKeyColor11(0xEC6637);
constexpr muxxx::RgbColor kTraktorKeyColor12(0xE84C4D);

// Mixed In Key Key Color Palette
// NOTE: C Major is 8B in Camelot Notation

constexpr muxxx::RgbColor kMIKKeyColor1(0xF17EDB);
constexpr muxxx::RgbColor kMIKKeyColor2(0xD18BFD);
constexpr muxxx::RgbColor kMIKKeyColor3(0x9EB4FD);
constexpr muxxx::RgbColor kMIKKeyColor4(0x4DD3F8);
constexpr muxxx::RgbColor kMIKKeyColor5(0x01EAEC);
constexpr muxxx::RgbColor kMIKKeyColor6(0x00EECB);
constexpr muxxx::RgbColor kMIKKeyColor7(0x20EF7F);
constexpr muxxx::RgbColor kMIKKeyColor8(0x7FF448);
constexpr muxxx::RgbColor kMIKKeyColor9(0xE0CA6D);
constexpr muxxx::RgbColor kMIKKeyColor10(0xFDA078);
constexpr muxxx::RgbColor kMIKKeyColor11(0xFF8693);
constexpr muxxx::RgbColor kMIKKeyColor12(0xFD7EB3);

// Accessible Color Palettes
// When arranged in a circle, the hue varies vertically and lightness/saturation
// varies horizontally so that every color is unique, but adjacent colors are
// similar.

// Protanopia / Protanomaly

constexpr muxxx::RgbColor kProtKeyColor1(0x2626D9);
constexpr muxxx::RgbColor kProtKeyColor2(0x7582D7);
constexpr muxxx::RgbColor kProtKeyColor3(0xA7C2DD);
constexpr muxxx::RgbColor kProtKeyColor4(0xB8E0E0);
constexpr muxxx::RgbColor kProtKeyColor5(0xA7DDC2);
constexpr muxxx::RgbColor kProtKeyColor6(0x75D782);
constexpr muxxx::RgbColor kProtKeyColor7(0x26D926);
constexpr muxxx::RgbColor kProtKeyColor8(0x0DA522);
constexpr muxxx::RgbColor kProtKeyColor9(0x02783D);
constexpr muxxx::RgbColor kProtKeyColor10(0x006666);
constexpr muxxx::RgbColor kProtKeyColor11(0x023D78);
constexpr muxxx::RgbColor kProtKeyColor12(0x0D22A5);

// Deuteranopia / Deuteranomaly

constexpr muxxx::RgbColor kDeutKeyColor1(0xD92626);
constexpr muxxx::RgbColor kDeutKeyColor2(0xD77582);
constexpr muxxx::RgbColor kDeutKeyColor3(0xDDA7C2);
constexpr muxxx::RgbColor kDeutKeyColor4(0xE0B8E0);
constexpr muxxx::RgbColor kDeutKeyColor5(0xC2A7DD);
constexpr muxxx::RgbColor kDeutKeyColor6(0x8275D7);
constexpr muxxx::RgbColor kDeutKeyColor7(0x2626D9);
constexpr muxxx::RgbColor kDeutKeyColor8(0x220DA5);
constexpr muxxx::RgbColor kDeutKeyColor9(0x3D0278);
constexpr muxxx::RgbColor kDeutKeyColor10(0x660066);
constexpr muxxx::RgbColor kDeutKeyColor11(0x78023D);
constexpr muxxx::RgbColor kDeutKeyColor12(0xA50D22);

// Deuteranopia / Deuteranomaly

constexpr muxxx::RgbColor kTritKeyColor1(0x26D926);
constexpr muxxx::RgbColor kTritKeyColor2(0x82D775);
constexpr muxxx::RgbColor kTritKeyColor3(0xC2DDA7);
constexpr muxxx::RgbColor kTritKeyColor4(0xE0E0B8);
constexpr muxxx::RgbColor kTritKeyColor5(0xDDC2A7);
constexpr muxxx::RgbColor kTritKeyColor6(0xD78275);
constexpr muxxx::RgbColor kTritKeyColor7(0xD92626);
constexpr muxxx::RgbColor kTritKeyColor8(0xA5220D);
constexpr muxxx::RgbColor kTritKeyColor9(0x783D02);
constexpr muxxx::RgbColor kTritKeyColor10(0x666600);
constexpr muxxx::RgbColor kTritKeyColor11(0x3D7802);
constexpr muxxx::RgbColor kTritKeyColor12(0x22A50D);

// Replaces "no color" values and is used for new cues if auto_hotcue_colors is
// disabled
constexpr muxxx::RgbColor kSchemaMigrationReplacementColor(0xFF8000);

} // anonymous namespace

namespace muxxx {

const ColorPalette PredefinedColorPalettes::kMuxxxHotcueColorPalette =
        ColorPalette(
                QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPaletes", "Muxxx Hotcue Colors")),
                {
                        kColorMuxxxRed,
                        kColorMuxxxGreen,
                        kColorMuxxxCeleste,
                        kColorMuxxxYellow,
                        kColorMuxxxBlue,
                        kColorMuxxxPurple,
                        kColorMuxxxPink,
                        kColorMuxxxWhite,
                        kSchemaMigrationReplacementColor,
                },
                // Exclude kSchemaMigrationReplacementColor from the colors assigned to hotcues.
                // If there were 9 colors assigned to hotcues, that would look weird on
                // controllers with >8 hotcue buttons, for example a Novation Launchpad.
                {0, 1, 2, 3, 4, 5, 6, 7});

const ColorPalette
        PredefinedColorPalettes::kSeratoTrackMetadataHotcueColorPalette =
                ColorPalette(
                        QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                                "Serato DJ Track Metadata Hotcue Colors")),
                        {
                                kSeratoTrackMetadataHotcueColorRed,
                                kSeratoTrackMetadataHotcueColorOrange,
                                kSeratoTrackMetadataHotcueColorBrown,
                                kSeratoTrackMetadataHotcueColorYellow,
                                kSeratoTrackMetadataHotcueColorEmerald,
                                kSeratoTrackMetadataHotcueColorKelly,
                                kSeratoTrackMetadataHotcueColorGreen,
                                kSeratoTrackMetadataHotcueColorSea,
                                kSeratoTrackMetadataHotcueColorJade,
                                kSeratoTrackMetadataHotcueColorTurquoise,
                                kSeratoTrackMetadataHotcueColorTeal,
                                kSeratoTrackMetadataHotcueColorBlue,
                                kSeratoTrackMetadataHotcueColorDarkBlue,
                                kSeratoTrackMetadataHotcueColorViolet,
                                kSeratoTrackMetadataHotcueColorPurple,
                                kSeratoTrackMetadataHotcueColorFuchsia,
                                kSeratoTrackMetadataHotcueColorMagenta,
                                kSeratoTrackMetadataHotcueColorCarmine,
                        },
                        {0, 2, 12, 3, 6, 15, 9, 14});

const ColorPalette PredefinedColorPalettes::kSeratoDJProHotcueColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Serato DJ Pro Hotcue Colors")),
                {
                        kSeratoDJProHotcueColorRed1,
                        kSeratoDJProHotcueColorOrange1,
                        kSeratoDJProHotcueColorOrange2,
                        kSeratoDJProHotcueColorYellow,
                        kSeratoDJProHotcueColorGreen1,
                        kSeratoDJProHotcueColorGreen2,
                        kSeratoDJProHotcueColorGreen3,
                        kSeratoDJProHotcueColorGreen4,
                        kSeratoDJProHotcueColorBlue1,
                        kSeratoDJProHotcueColorCyan,
                        kSeratoDJProHotcueColorBlue2,
                        kSeratoDJProHotcueColorDarkBlue1,
                        kSeratoDJProHotcueColorDarkBlue2,
                        kSeratoDJProHotcueColorViolet1,
                        kSeratoDJProHotcueColorViolet2,
                        kSeratoDJProHotcueColorMagenta,
                        kSeratoDJProHotcueColorPurple,
                        kSeratoDJProHotcueColorRed2,
                },
                {0, 2, 12, 3, 6, 15, 9, 14});

// All Rekordbox Palette types, share the same color, but their default colors
// are not in the selection offered to the user. This usecase is not supported
// by muxxx's ColorPalette. The compromise is slightly altering the default
// colors used so they're part of the selection. The difference between these
// colors should be imperceptible for the unknowing user.
const QList<muxxx::RgbColor> kRekordboxColorsSelection = {
        kRekordboxHotcueColor1,
        kRekordboxHotcueColor2,
        kRekordboxHotcueColor3,
        kRekordboxHotcueColor4,
        kRekordboxHotcueColor5,
        kRekordboxHotcueColor6,
        kRekordboxHotcueColor7,
        kRekordboxHotcueColor8,
        kRekordboxHotcueColor9,
        kRekordboxHotcueColor10,
        kRekordboxHotcueColor11,
        kRekordboxHotcueColor12,
        kRekordboxHotcueColor13,
        kRekordboxHotcueColor14,
        kRekordboxHotcueColor15,
        kRekordboxHotcueColor16,
};

// the Rekordbox CDJ palette can be emulated by picking kRekordboxHotcueColor9
// (0x10B176) as the default cue color.

const ColorPalette PredefinedColorPalettes::kRekordboxCOLD1HotcueColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Rekordbox COLD1 Hotcue Colors")),
                kRekordboxColorsSelection,
                {5, 8, 1, 6, 7, 2, 7, 5});

const ColorPalette PredefinedColorPalettes::kRekordboxCOLD2HotcueColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Rekordbox COLD2 Hotcue Colors")),
                kRekordboxColorsSelection,
                {7, 5, 5, 5, 3, 4, 3, 2});

const ColorPalette
        PredefinedColorPalettes::kRekordboxCOLORFULHotcueColorPalette =
                ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP(
                                     "PredefinedColorPalettes",
                                     "Rekordbox COLORFUL Hotcue Colors")),
                        kRekordboxColorsSelection,
                        {15, 5, 10, 2, 8, 13, 4, 12});

const ColorPalette PredefinedColorPalettes::kMuxxxTrackColorPalette =
        ColorPalette(
                QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes", "Muxxx Track Colors")),
                {
                        kMuxxxTrackColorDarkRed,
                        kMuxxxTrackColorRed,
                        kMuxxxTrackColorDarkOrange,
                        kMuxxxTrackColorLemonGlacier,
                        kMuxxxTrackColorChartreuse,
                        kMuxxxTrackColorElectricGreen,
                        kMuxxxTrackColorIndiaGreen,
                        kMuxxxTrackColorDarkCyan,
                        kMuxxxTrackColorDodgerBlue,
                        kMuxxxTrackColorBlue,
                        kMuxxxTrackColorNavyBlue,
                        kMuxxxTrackColorMardiGras,
                        kMuxxxTrackColorVividViolet,
                        kMuxxxTrackColorFuchsia,
                        kMuxxxTrackColorViolet,
                        kMuxxxTrackColorWhite,
                        kMuxxxTrackColorAqua,
                        kMuxxxTrackColorSpringGreen,
                        kMuxxxTrackColorBattleshipGrey,
                });

const ColorPalette PredefinedColorPalettes::kRekordboxTrackColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Rekordbox Track Colors")),
                {
                        kRekordboxTrackColorPink,
                        kRekordboxTrackColorRed,
                        kRekordboxTrackColorOrange,
                        kRekordboxTrackColorYellow,
                        kRekordboxTrackColorGreen,
                        kRekordboxTrackColorAqua,
                        kRekordboxTrackColorBlue,
                        kRekordboxTrackColorPurple,
                });

const ColorPalette PredefinedColorPalettes::kSeratoDJProTrackColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Serato DJ Pro Track Colors")),
                {
                        kSeratoDJProTrackColorGrey1,
                        kSeratoDJProTrackColorGrey2,
                        kSeratoDJProTrackColorPink1,
                        kSeratoDJProTrackColorPink2,
                        kSeratoDJProTrackColorRed1,
                        kSeratoDJProTrackColorRed2,
                        kSeratoDJProTrackColorOrange,
                        kSeratoDJProTrackColorBrown1,
                        kSeratoDJProTrackColorBrown2,
                        kSeratoDJProTrackColorBrown3,
                        kSeratoDJProTrackColorGreen1,
                        kSeratoDJProTrackColorGreen2,
                        kSeratoDJProTrackColorGreen3,
                        kSeratoDJProTrackColorTurquoise1,
                        kSeratoDJProTrackColorTurquoise2,
                        kSeratoDJProTrackColorTurquoise3,
                        kSeratoDJProTrackColorBlue,
                        kSeratoDJProTrackColorPurple1,
                        kSeratoDJProTrackColorPurple2,
                        kSeratoDJProTrackColorPurple3,
                });

const ColorPalette PredefinedColorPalettes::kTraktorProTrackColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Traktor Pro Track Colors")),
                {
                        kTraktorProTrackColorRed,
                        kTraktorProTrackColorOrange,
                        kTraktorProTrackColorYellow,
                        kTraktorProTrackColorGreen,
                        kTraktorProTrackColorBlue,
                        kTraktorProTrackColorViolet,
                        kTraktorProTrackColorMagenta,
                });

const ColorPalette PredefinedColorPalettes::kVirtualDJTrackColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "VirtualDJ Track Colors")),
                {
                        kVirtualDJTrackColorRed,
                        kVirtualDJTrackColorYellow,
                        kVirtualDJTrackColorGreen,
                        kVirtualDJTrackColorCyan,
                        kVirtualDJTrackColorBlue,
                        kVirtualDJTrackColorFuchsia,
                        kVirtualDJTrackColorWhite,
                });

const ColorPalette PredefinedColorPalettes::kMuxxxKeyColorPalette =
        ColorPalette(
                QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes", "Muxxx Key Colors")),
                {
                        kMuxxxKeyColor1,
                        kMuxxxKeyColor2,
                        kMuxxxKeyColor3,
                        kMuxxxKeyColor4,
                        kMuxxxKeyColor5,
                        kMuxxxKeyColor6,
                        kMuxxxKeyColor7,
                        kMuxxxKeyColor8,
                        kMuxxxKeyColor9,
                        kMuxxxKeyColor10,
                        kMuxxxKeyColor11,
                        kMuxxxKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kTraktorKeyColorPalette =
        ColorPalette(
                QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes", "Traktor Key Colors")),
                {
                        kTraktorKeyColor1,
                        kTraktorKeyColor2,
                        kTraktorKeyColor3,
                        kTraktorKeyColor4,
                        kTraktorKeyColor5,
                        kTraktorKeyColor6,
                        kTraktorKeyColor7,
                        kTraktorKeyColor8,
                        kTraktorKeyColor9,
                        kTraktorKeyColor10,
                        kTraktorKeyColor11,
                        kTraktorKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kMIKKeyColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Mixed In Key - Key Colors")),
                {
                        kMIKKeyColor1,
                        kMIKKeyColor2,
                        kMIKKeyColor3,
                        kMIKKeyColor4,
                        kMIKKeyColor5,
                        kMIKKeyColor6,
                        kMIKKeyColor7,
                        kMIKKeyColor8,
                        kMIKKeyColor9,
                        kMIKKeyColor10,
                        kMIKKeyColor11,
                        kMIKKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kProtKeyColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Protanopia / Protanomaly Key Colors")),
                {
                        kProtKeyColor1,
                        kProtKeyColor2,
                        kProtKeyColor3,
                        kProtKeyColor4,
                        kProtKeyColor5,
                        kProtKeyColor6,
                        kProtKeyColor7,
                        kProtKeyColor8,
                        kProtKeyColor9,
                        kProtKeyColor10,
                        kProtKeyColor11,
                        kProtKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kDeutKeyColorPalette =
        ColorPalette(
                QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                        "Deuteranopia / Deuteranomaly Key Colors")),
                {
                        kDeutKeyColor1,
                        kDeutKeyColor2,
                        kDeutKeyColor3,
                        kDeutKeyColor4,
                        kDeutKeyColor5,
                        kDeutKeyColor6,
                        kDeutKeyColor7,
                        kDeutKeyColor8,
                        kDeutKeyColor9,
                        kDeutKeyColor10,
                        kDeutKeyColor11,
                        kDeutKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kTritKeyColorPalette =
        ColorPalette(QStringLiteral(QT_TRANSLATE_NOOP("PredefinedColorPalettes",
                             "Tritanopia / Tritanomaly Key Colors")),
                {
                        kTritKeyColor1,
                        kTritKeyColor2,
                        kTritKeyColor3,
                        kTritKeyColor4,
                        kTritKeyColor5,
                        kTritKeyColor6,
                        kTritKeyColor7,
                        kTritKeyColor8,
                        kTritKeyColor9,
                        kTritKeyColor10,
                        kTritKeyColor11,
                        kTritKeyColor12,
                });

const ColorPalette PredefinedColorPalettes::kDefaultHotcueColorPalette =
        muxxx::PredefinedColorPalettes::kMuxxxHotcueColorPalette;

const ColorPalette PredefinedColorPalettes::kDefaultTrackColorPalette =
        muxxx::PredefinedColorPalettes::kMuxxxTrackColorPalette;

const ColorPalette PredefinedColorPalettes::kDefaultKeyColorPalette =
        muxxx::PredefinedColorPalettes::kMuxxxKeyColorPalette;

const QList<ColorPalette> PredefinedColorPalettes::kPalettes{
        // Hotcue Color Palettes
        muxxx::PredefinedColorPalettes::kMuxxxHotcueColorPalette,
        muxxx::PredefinedColorPalettes::kSeratoDJProHotcueColorPalette,
        muxxx::PredefinedColorPalettes::kRekordboxCOLD1HotcueColorPalette,
        muxxx::PredefinedColorPalettes::kRekordboxCOLD2HotcueColorPalette,
        muxxx::PredefinedColorPalettes::kRekordboxCOLORFULHotcueColorPalette,
        // Track Color Palettes
        muxxx::PredefinedColorPalettes::kMuxxxTrackColorPalette,
        muxxx::PredefinedColorPalettes::kRekordboxTrackColorPalette,
        muxxx::PredefinedColorPalettes::kSeratoDJProTrackColorPalette,
        muxxx::PredefinedColorPalettes::kTraktorProTrackColorPalette,
        muxxx::PredefinedColorPalettes::kVirtualDJTrackColorPalette,
        // Key Color Palettes
        muxxx::PredefinedColorPalettes::kMuxxxKeyColorPalette,
        muxxx::PredefinedColorPalettes::kTraktorKeyColorPalette,
        muxxx::PredefinedColorPalettes::kMIKKeyColorPalette,
        muxxx::PredefinedColorPalettes::kProtKeyColorPalette,
        muxxx::PredefinedColorPalettes::kDeutKeyColorPalette,
        muxxx::PredefinedColorPalettes::kTritKeyColorPalette,
};

const muxxx::RgbColor PredefinedColorPalettes::kDefaultCueColor =
        kSchemaMigrationReplacementColor;

const muxxx::RgbColor PredefinedColorPalettes::kDefaultLoopColor =
        kColorMuxxxWhite;

} // namespace muxxx
