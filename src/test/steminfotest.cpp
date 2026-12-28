#include <gtest/gtest.h>

#include <QJsonDocument>
#include <QtDebug>

#include "track/steminfo.h"
#include "track/steminfoimporter.h"

namespace {

TEST(StemInfoTest, equality) {
    mixxx::Stem stem1("Foo", "black"), stem2("Bar", "white");

    ASSERT_NE(stem1, stem2);
    stem1.setColor(stem2.getColor());
    ASSERT_NE(stem1, stem2);
    stem1.setLabel(stem2.getLabel());
    ASSERT_EQ(stem1, stem2);
    stem1.setColor(QColor(0xff, 0xff, 0xff)); // #fd4a4a
    ASSERT_EQ(stem1, stem2);
}

TEST(StemInfoTest, validity) {
    mixxx::Stem stem("black", "foo");

    ASSERT_FALSE(stem.isValid());
    stem.setColor("red");
    ASSERT_TRUE(stem.isValid());
    stem.setLabel("");
    ASSERT_FALSE(stem.isValid());
    stem.setLabel("Foo");
    ASSERT_TRUE(stem.isValid());

    stem = mixxx::Stem("Bar", "green");
    ASSERT_TRUE(stem.isValid());
}

TEST(StemInfoTest, placeholderSurvivesSerialization) {
    const mixxx::StemInfo placeholder;
    ASSERT_TRUE(placeholder.isValid());

    const auto deserialized =
            mixxx::StemInfo::fromByteArray(placeholder.toByteArray());
    ASSERT_TRUE(deserialized.has_value());
    EXPECT_EQ(*deserialized, placeholder);

    EXPECT_FALSE(mixxx::StemInfo::fromByteArray(QByteArray()).has_value());
}

TEST(StemInfoTest, masteringDspKeepsFractionalValues) {
    // All values are exact 32-bit floats, as written by the NI tools
    const QByteArray manifest = R"({
        "version": 1,
        "stems": [{}, {}, {}, {}],
        "mastering_dsp": {
            "compressor": {
                "enabled": true,
                "ratio": 2.5,
                "output_gain": 0.5,
                "release": 0.30000001192092896,
                "attack": 0.003000000026077032,
                "input_gain": -1.5,
                "threshold": -6.25,
                "hp_cutoff": 300.5,
                "dry_wet": 49.5
            },
            "limiter": {
                "enabled": true,
                "release": 0.05000000074505806,
                "threshold": -0.75,
                "ceiling": -0.3499999940395355
            }
        }
    })";
    const auto imported = mixxx::StemInfoImporter::importStemInfos(manifest);
    ASSERT_TRUE(imported.has_value());

    // Pass through the database format before exporting again
    const auto deserialized =
            mixxx::StemInfo::fromByteArray(imported->toByteArray());
    ASSERT_TRUE(deserialized.has_value());
    const auto exported = QJsonDocument::fromJson(
            mixxx::StemInfoImporter::exportStemInfos(*deserialized));

    EXPECT_EQ(exported.object().value("mastering_dsp"),
            QJsonDocument::fromJson(manifest).object().value("mastering_dsp"));
}

} // namespace
