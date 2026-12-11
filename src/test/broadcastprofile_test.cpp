#ifdef __BROADCAST__

#include "preferences/broadcastprofile.h"

#include <QFile>
#include <QMap>
#include <QString>

#include "broadcast/defs_broadcast.h"
#include "defs_urls.h"
#include "test/mixxxtest.h"

namespace {

TEST(BroadcastProfileTest, ConstructWithName) {
    // instantiate BroadcastProfile with a specific name and
    // assert its case-sensitive equality when getting it from getProfileName
    QString name("unit testing profile");
    BroadcastProfile profile(name);
    ASSERT_TRUE(profile.getProfileName() == name);
}

TEST(BroadcastProfileTest, ForbiddenChars) {
    // Test if validName works properly with valid values
    ASSERT_TRUE(BroadcastProfile::validName("Default Profile"));
    ASSERT_TRUE(BroadcastProfile::validName("This is a profile"));
    ASSERT_TRUE(BroadcastProfile::validName("Radio1 - MP3 128k"));
    ASSERT_TRUE(BroadcastProfile::validName("Radio1 - AACplus 96k"));

    // Test if validName works properly with invalid values
    ASSERT_FALSE(BroadcastProfile::validName("Radio1 / MP3 128k"));
    ASSERT_FALSE(BroadcastProfile::validName("Radio1 \\ AAC+ 96k"));
    ASSERT_FALSE(BroadcastProfile::validName("Radio1 | OGG 96k"));
    ASSERT_FALSE(BroadcastProfile::validName("Hello ?"));
    ASSERT_FALSE(BroadcastProfile::validName("3 * 3"));
    ASSERT_FALSE(BroadcastProfile::validName("Here it is: a profile"));
    ASSERT_FALSE(BroadcastProfile::validName("<marquee>Scrolltext<marquee/>"));
    ASSERT_FALSE(BroadcastProfile::validName("It's called a \"profile\"."));

    // Test if validPassword works properly with valid password
    ASSERT_TRUE(BroadcastProfile::validPassword("superS4f3/&%#pass;word--"));

    // Test if validPassword works properly with invalid password
    ASSERT_FALSE(BroadcastProfile::validPassword("superS4f3/&%password--\r"));

    // Test if control characters are properly removed
    bool fixedString = false;
    const QString invStr = QStringLiteral("yeah.com\r");
    const QString retStr = BroadcastProfile::removeControlCharacters(
            invStr,
            QStringLiteral("someField"),
            &fixedString);
    ASSERT_TRUE(fixedString);
    ASSERT_FALSE(invStr == retStr);
    ASSERT_TRUE(retStr == QStringLiteral("yeah.com"));

    // Test if forbidden chars are properly stripped
    ASSERT_FALSE(BroadcastProfile::stripForbiddenChars(
                        "This is an invalid profile name: ?/").contains("?"));
}

TEST(BroadcastProfileTest, SaveAndLoadXML) {
    // Preliminary: set a discriminating value in one of the profile fields
    QString streamName("unit testing in progress");

    BroadcastProfile profile("Broadcast Profile test");
    profile.setStreamName(streamName);
    QMap<QString, QString> extraMeta;
    extraMeta.insert(QStringLiteral("irc"), QStringLiteral("irc.libera.chat #mixxx"));
    extraMeta.insert(QStringLiteral("spotify"), QStringLiteral("spoti.fi/myuser"));
    profile.setStreamExtraMetadata(extraMeta);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QString filename = tempDir.filePath(profile.getProfileName() + QString(".bcp.xml"));

    profile.save(filename);
    ASSERT_TRUE(QFile::exists(filename));

    // Load XML file using static loadFromFile and assert
    // the discriminating value is present
    BroadcastProfilePtr savedProfile = BroadcastProfile::loadFromFile(filename);
    EXPECT_NE(savedProfile, nullptr);
    EXPECT_TRUE(savedProfile->getStreamName() == streamName);
    EXPECT_EQ(savedProfile->getStreamExtraMetadata(), extraMeta);
}

TEST(BroadcastProfileTest, SaveAndLoadXMLDotName) {
    QString profileName("broadcast profile has a dot. (in the name) test");
    BroadcastProfile profile(profileName);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QString filename = tempDir.filePath(profile.getProfileName() + QString(".bcp.xml"));

    profile.save(filename);
    ASSERT_TRUE(QFile::exists(filename));

    // Load XML file using static loadFromFile and assert
    // the discriminating value is present
    BroadcastProfilePtr savedProfile = BroadcastProfile::loadFromFile(filename);
    EXPECT_NE(savedProfile, nullptr);
    EXPECT_TRUE(savedProfile->getProfileName() == profileName);
}

TEST(BroadcastProfileTest, SetGetValues) {
    // For each attribute:
    // - use its setter to set a specific value
    // - use its getter to check if the specific value has been set

    BroadcastProfile profile("Get and set values Test");

    // Long method ahead!
    QString profileName("new name");
    profile.setProfileName(profileName);
    ASSERT_TRUE(profile.getProfileName() == profileName);

    bool secureCredentials = true;
    profile.setSecureCredentialStorage(secureCredentials);
    ASSERT_EQ(profile.secureCredentialStorage(), secureCredentials);

    bool enabled = false;
    profile.setEnabled(enabled);
    ASSERT_EQ(profile.getEnabled(), enabled);

    QString hostname("streaming.website.com");
    profile.setHost(hostname);
    ASSERT_TRUE(profile.getHost() == hostname);

    int port = 1238;
    profile.setPort(port);
    ASSERT_EQ(profile.getPort(), port);

    QString servertype("Shoutcast 1");
    profile.setServertype(servertype);
    ASSERT_TRUE(profile.getServertype() == servertype);

    QString login("myusername");
    profile.setLogin(login);
    ASSERT_TRUE(profile.getLogin() == login);

    QString password("changemepassword");
    profile.setPassword(password);
    ASSERT_TRUE(profile.getPassword() == password);

    bool enableReconnect = false;
    profile.setEnableReconnect(enableReconnect);
    ASSERT_EQ(profile.getEnableReconnect(), enableReconnect);

    double reconnectPeriod = 3.14;
    profile.setReconnectPeriod(reconnectPeriod);
    ASSERT_EQ(profile.getReconnectPeriod(), reconnectPeriod);

    bool limitReconnects = false;
    profile.setLimitReconnects(limitReconnects);
    ASSERT_EQ(profile.getLimitReconnects(), limitReconnects);

    int maximumRetries = 3;
    profile.setMaximumRetries(maximumRetries);
    ASSERT_EQ(profile.getMaximumRetries(), maximumRetries);

    bool noDelayFirstReconnect = false;
    profile.setNoDelayFirstReconnect(noDelayFirstReconnect);
    ASSERT_EQ(profile.getNoDelayFirstReconnect(), noDelayFirstReconnect);

    double reconnectFirstDelay = 6.28;
    profile.setReconnectFirstDelay(reconnectFirstDelay);
    ASSERT_EQ(profile.getReconnectFirstDelay(), reconnectFirstDelay);

    QString format("Ogg Vorbis");
    profile.setFormat(format);
    ASSERT_TRUE(profile.getFormat() == format);

    int bitrate = 320;
    profile.setBitrate(bitrate);
    ASSERT_EQ(profile.getBitrate(), bitrate);

    int channels = 1;
    profile.setChannels(channels);
    ASSERT_EQ(profile.getChannels(), channels);

    QString mountpoint("stream.ogg");
    profile.setMountPoint(mountpoint);
    ASSERT_TRUE(profile.getMountpoint() == mountpoint);

    QString streamName("This is a test stream");
    profile.setStreamName(streamName);
    ASSERT_TRUE(profile.getStreamName() == streamName);

    QString streamDesc("this is a stream description");
    profile.setStreamDesc(streamDesc);
    ASSERT_TRUE(profile.getStreamDesc() == streamDesc);

    QString streamGenre("unit testing");
    profile.setStreamGenre(streamGenre);
    ASSERT_TRUE(profile.getStreamGenre() == streamGenre);

    bool streamPublic = true;
    profile.setStreamPublic(streamPublic);
    ASSERT_EQ(profile.getStreamPublic(), streamPublic);

    QString streamWebsite("www.website.com");
    profile.setStreamWebsite(streamWebsite);
    ASSERT_TRUE(profile.getStreamWebsite() == streamWebsite);

    QMap<QString, QString> extraMeta;
    extraMeta.insert(QStringLiteral("discord"), QStringLiteral("https://discord.gg/xyz"));
    extraMeta.insert(QStringLiteral("youtube"), QStringLiteral("youtube.com/mychannel"));
    profile.setStreamExtraMetadata(extraMeta);
    ASSERT_EQ(profile.getStreamExtraMetadata(), extraMeta);

    bool enableMetadata = true;
    profile.setEnableMetadata(enableMetadata);
    ASSERT_EQ(profile.getEnableMetadata(), enableMetadata);

    QString metadataCharset("UTF-8");
    profile.setMetadataCharset(metadataCharset);
    ASSERT_TRUE(profile.getMetadataCharset() == metadataCharset);

    QString customArtist("this is an artist");
    profile.setCustomArtist(customArtist);
    ASSERT_TRUE(profile.getCustomArtist() == customArtist);

    QString customTitle("this is a title");
    profile.setCustomTitle(customTitle);
    ASSERT_TRUE(profile.getCustomTitle() == customTitle);

    QString metadataFormat("no particular format");
    profile.setMetadataFormat(metadataFormat);
    ASSERT_TRUE(profile.getMetadataFormat() == metadataFormat);

    bool oggDynamicUpdate = true;
    profile.setOggDynamicUpdate(oggDynamicUpdate);
    ASSERT_EQ(profile.getOggDynamicUpdate(), oggDynamicUpdate);
}

TEST(BroadcastProfileTest, DefaultValues) {
    BroadcastProfile profile("Unit Testing Default Values");

    // Check if some select attributes have non-empty default values
    ASSERT_FALSE(profile.getEnabled());
    ASSERT_EQ(profile.getPort(), BROADCAST_DEFAULT_PORT);
    ASSERT_TRUE(profile.getStreamWebsite() == QString(MIXXX_WEBSITE_URL));
    ASSERT_FALSE(profile.getStreamDesc().isEmpty());
    ASSERT_FALSE(profile.getStreamGenre().isEmpty());
    ASSERT_FALSE(profile.getMetadataFormat().isEmpty());
    ASSERT_TRUE(profile.getStreamExtraMetadata().isEmpty());
}

TEST(BroadcastProfileTest, StreamExtraMetadataKeys) {
    EXPECT_TRUE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("irc")));
    EXPECT_TRUE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("mastodon2")));

    // libshout only accepts lowercase ASCII letters and digits
    EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(QString()));
    EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("Irc")));
    EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("my-key")));
    EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("my key")));
    EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(QStringLiteral("\u00fcber")));

    // Keys that are set from the dedicated fields
    const QStringList reservedKeys = {QStringLiteral("name"),
            QStringLiteral("url"),
            QStringLiteral("genre"),
            QStringLiteral("description"),
            QStringLiteral("public")};
    for (const auto& key : reservedKeys) {
        EXPECT_TRUE(BroadcastProfile::reservedStreamExtraMetadataKey(key)) << key.toStdString();
        EXPECT_FALSE(BroadcastProfile::validStreamExtraMetadataKey(key)) << key.toStdString();
    }
    EXPECT_FALSE(BroadcastProfile::reservedStreamExtraMetadataKey(QStringLiteral("irc")));
}

TEST(BroadcastProfileTest, SetStreamExtraMetadataSanitizes) {
    QMap<QString, QString> metadata;
    metadata.insert(QStringLiteral(" IRC "), QStringLiteral(" irc.libera.chat #mixxx "));
    metadata.insert(QStringLiteral("discord"), QStringLiteral("invite\r\n"));
    metadata.insert(QStringLiteral("empty"), QStringLiteral("   "));
    metadata.insert(QStringLiteral("my-key"), QStringLiteral("invalid key"));
    metadata.insert(QStringLiteral("name"), QStringLiteral("reserved key"));

    BroadcastProfile profile(QStringLiteral("Sanitize custom metadata test"));
    profile.setStreamExtraMetadata(metadata);

    QMap<QString, QString> expected;
    expected.insert(QStringLiteral("irc"), QStringLiteral("irc.libera.chat #mixxx"));
    expected.insert(QStringLiteral("discord"), QStringLiteral("invite"));
    EXPECT_EQ(profile.getStreamExtraMetadata(), expected);
}

TEST(BroadcastProfileTest, LoadLegacyStreamMetadata) {
    // Previous versions saved IRC, AIM and ICQ in dedicated elements.
    // Take a profile saved by this version and add these elements, plus an
    // 'irc' custom metadata entry that takes precedence over the legacy field.
    BroadcastProfile profile(QStringLiteral("Legacy metadata test"));
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString filename = tempDir.filePath(QStringLiteral("legacy.bcp.xml"));
    ASSERT_TRUE(profile.save(filename));

    const auto readFile = [](const QString& filename) {
        QFile file(filename);
        if (!file.open(QIODevice::ReadOnly)) {
            return QString();
        }
        return QString::fromUtf8(file.readAll());
    };
    QString xml = readFile(filename);
    ASSERT_TRUE(xml.contains(QStringLiteral("</BroadcastProfile>")));
    xml.replace(QStringLiteral("</BroadcastProfile>"),
            QStringLiteral("<StreamIRC>#oldchannel</StreamIRC>"
                           "<StreamAIM> myaimname </StreamAIM>"
                           "<StreamICQ>123456</StreamICQ>"
                           "<StreamExtraMetadata>"
                           "<Entry key=\"irc\">#mixxx</Entry>"
                           "</StreamExtraMetadata>"
                           "</BroadcastProfile>"));
    {
        QFile file(filename);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(xml.toUtf8());
    }

    BroadcastProfilePtr pLoadedProfile = BroadcastProfile::loadFromFile(filename);
    ASSERT_NE(pLoadedProfile, nullptr);
    QMap<QString, QString> expected;
    expected.insert(QStringLiteral("irc"), QStringLiteral("#mixxx"));
    expected.insert(QStringLiteral("aim"), QStringLiteral("myaimname"));
    expected.insert(QStringLiteral("icq"), QStringLiteral("123456"));
    EXPECT_EQ(pLoadedProfile->getStreamExtraMetadata(), expected);

    // Loading alone doesn't rewrite the file
    EXPECT_EQ(readFile(filename), xml);

    // Saving drops the legacy elements
    ASSERT_TRUE(pLoadedProfile->save(filename));
    const QString savedXml = readFile(filename);
    EXPECT_FALSE(savedXml.contains(QStringLiteral("StreamIRC")));
    EXPECT_FALSE(savedXml.contains(QStringLiteral("StreamAIM")));
    EXPECT_FALSE(savedXml.contains(QStringLiteral("StreamICQ")));
    BroadcastProfilePtr pReloadedProfile = BroadcastProfile::loadFromFile(filename);
    ASSERT_NE(pReloadedProfile, nullptr);
    EXPECT_EQ(pReloadedProfile->getStreamExtraMetadata(), expected);
}

} // namespace

#endif // __BROADCAST__
