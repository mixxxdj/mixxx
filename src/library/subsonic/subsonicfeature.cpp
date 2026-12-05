#include "library/subsonic/subsonicfeature.h"

#include <QCheckBox>
#include <QCursor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QImage>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSqlQuery>
#include <QToolTip>
#include <QtDebug>

#include "library/coverart.h"
#include "library/dao/trackschema.h"
#include "library/library.h"
#include "library/queryutil.h"
#include "library/subsonic/subsonicplaylistmodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "moc_subsonicfeature.cpp"
#include "util/logger.h"
#include "widget/wlibrary.h"
#include "widget/wlibrarytextbrowser.h"

namespace {

const mixxx::Logger kLogger("SubsonicFeature");

const QString kLibraryTable = QStringLiteral("subsonic_library");
const QString kPlaylistsTable = QStringLiteral("subsonic_playlists");
const QString kPlaylistTracksTable = QStringLiteral("subsonic_playlist_tracks");

const QString kHomeViewName = QStringLiteral("SUBSONICHOME");

const QString kConfigGroup = QStringLiteral("[Subsonic]");
const ConfigKey kPrefetchCountKey(kConfigGroup, QStringLiteral("PrefetchCount"));
// Songs of a newly opened list that are downloaded right away. Further songs
// are downloaded when they are selected.
constexpr int kDefaultPrefetchCount = 10;

constexpr int kListSize = 100;
constexpr int kSearchSize = 200;
constexpr int kMinSearchLength = 2;
constexpr int kCoverRefreshDelayMs = 500;

// Sidebar keys. Entries with an id look like "album:<id>".
const QString kSearch = QStringLiteral("search");
const QString kStarred = QStringLiteral("starred");
const QString kRandom = QStringLiteral("random");
const QString kNewest = QStringLiteral("newest");
const QString kArtists = QStringLiteral("artists");
const QString kPlaylists = QStringLiteral("playlists");
const QString kArtistPrefix = QStringLiteral("artist:");
const QString kAlbumPrefix = QStringLiteral("album:");
const QString kPlaylistPrefix = QStringLiteral("playlist:");

bool execQuery(QSqlQuery& query) {
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return true;
}

bool execSql(QSqlDatabase& database, const QString& sql) {
    QSqlQuery query(database);
    query.prepare(sql);
    return execQuery(query);
}

void createTables(QSqlDatabase& database) {
    execSql(database,
            "CREATE TABLE IF NOT EXISTS " + kLibraryTable +
                    " ("
                    "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
                    "    title TEXT,"
                    "    artist TEXT,"
                    "    album TEXT,"
                    "    genre TEXT,"
                    "    comment TEXT,"
                    "    grouping TEXT,"
                    "    year INTEGER,"
                    "    duration INTEGER,"
                    "    bitrate TEXT,"
                    "    samplerate TEXT,"
                    "    bpm FLOAT,"
                    "    key TEXT,"
                    "    location TEXT,"
                    "    bpm_lock INTEGER,"
                    "    datetime_added DEFAULT CURRENT_TIMESTAMP,"
                    "    label TEXT,"
                    "    composer TEXT,"
                    "    filename TEXT,"
                    "    filetype TEXT,"
                    "    remixer TEXT,"
                    "    size INTEGER,"
                    "    tracknumber TEXT,"
                    // Subsonic specific
                    "    coverart BLOB,"
                    "    coverart_source INTEGER,"
                    "    coverart_type INTEGER,"
                    "    coverart_location TEXT,"
                    "    coverart_color INTEGER,"
                    "    coverart_digest BLOB,"
                    "    coverart_hash INTEGER,"
                    // Subsonic specific
                    "    subsonic_id TEXT UNIQUE,"
                    "    cover_art TEXT"
                    ");");
    execSql(database,
            "CREATE TABLE IF NOT EXISTS " + kPlaylistsTable +
                    " ("
                    "    id INTEGER PRIMARY KEY,"
                    "    name TEXT UNIQUE"
                    ");");
    execSql(database,
            "CREATE TABLE IF NOT EXISTS " + kPlaylistTracksTable +
                    " ("
                    "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
                    "    playlist_id INTEGER REFERENCES subsonic_playlists(id),"
                    "    track_id INTEGER REFERENCES subsonic_library(id),"
                    "    position INTEGER"
                    ");");
}

void dropTables(QSqlDatabase& database) {
    execSql(database, "DROP TABLE IF EXISTS " + kPlaylistTracksTable);
    execSql(database, "DROP TABLE IF EXISTS " + kPlaylistsTable);
    execSql(database, "DROP TABLE IF EXISTS " + kLibraryTable);
}

/// Binds the coverart_* columns. `pLocation` is null if no cover is cached.
void bindCover(QSqlQuery& query,
        const QString* pLocation,
        const QByteArray& digest,
        const QVariant& color) {
    if (pLocation) {
        // "coverart" is only used for sorting, like in the Mixxx library
        query.bindValue(":coverart", digest);
        query.bindValue(":coverart_source", static_cast<int>(CoverInfo::GUESSED));
        query.bindValue(":coverart_type", static_cast<int>(CoverInfo::FILE));
        query.bindValue(":coverart_location", *pLocation);
        query.bindValue(":coverart_color", color);
        query.bindValue(":coverart_digest", digest);
    } else {
        query.bindValue(":coverart", QVariant());
        query.bindValue(":coverart_source", static_cast<int>(CoverInfo::UNKNOWN));
        query.bindValue(":coverart_type", static_cast<int>(CoverInfo::NONE));
        query.bindValue(":coverart_location", QString());
        query.bindValue(":coverart_color", QVariant());
        query.bindValue(":coverart_digest", QVariant());
    }
    query.bindValue(":coverart_hash", CoverInfo::defaultLegacyHash());
}

/// Inserts or updates a song; returns its row id or -1.
int upsertSong(QSqlDatabase& database,
        const QJsonObject& song,
        const QString& location,
        const QString* pCoverLocation,
        const QByteArray& coverDigest,
        const QVariant& coverColor) {
    const QString subsonicId = song.value(QStringLiteral("id")).toString();
    if (subsonicId.isEmpty()) {
        return -1;
    }
    QSqlQuery query(database);
    query.prepare("INSERT INTO " + kLibraryTable +
            " (subsonic_id, title, artist, album, genre, comment, year, "
            "duration, bitrate, samplerate, bpm, location, filename, filetype, "
            "size, tracknumber, cover_art, bpm_lock, coverart, "
            "coverart_source, coverart_type, coverart_location, coverart_color, "
            "coverart_digest, coverart_hash) "
            "VALUES (:subsonic_id, :title, :artist, :album, :genre, :comment, "
            ":year, :duration, :bitrate, :samplerate, :bpm, :location, "
            ":filename, :filetype, :size, :tracknumber, :cover_art, 0, "
            ":coverart, :coverart_source, :coverart_type, :coverart_location, "
            ":coverart_color, :coverart_digest, :coverart_hash) "
            "ON CONFLICT(subsonic_id) DO UPDATE SET "
            "title=excluded.title, artist=excluded.artist, "
            "album=excluded.album, genre=excluded.genre, "
            "comment=excluded.comment, year=excluded.year, "
            "duration=excluded.duration, bitrate=excluded.bitrate, "
            "samplerate=excluded.samplerate, bpm=excluded.bpm, "
            "location=excluded.location, filename=excluded.filename, "
            "filetype=excluded.filetype, size=excluded.size, "
            "tracknumber=excluded.tracknumber, cover_art=excluded.cover_art, "
            "coverart=excluded.coverart, coverart_source=excluded.coverart_source, "
            "coverart_type=excluded.coverart_type, "
            "coverart_location=excluded.coverart_location, "
            "coverart_color=excluded.coverart_color, "
            "coverart_digest=excluded.coverart_digest, "
            "coverart_hash=excluded.coverart_hash");
    const int bitRate = song.value(QStringLiteral("bitRate")).toInt();
    const int samplingRate = song.value(QStringLiteral("samplingRate")).toInt();
    const int track = song.value(QStringLiteral("track")).toInt();
    const int year = song.value(QStringLiteral("year")).toInt();
    const double bpm = song.value(QStringLiteral("bpm")).toDouble();
    query.bindValue(":subsonic_id", subsonicId);
    query.bindValue(":title", song.value(QStringLiteral("title")).toString());
    query.bindValue(":artist", song.value(QStringLiteral("artist")).toString());
    query.bindValue(":album", song.value(QStringLiteral("album")).toString());
    query.bindValue(":genre", song.value(QStringLiteral("genre")).toString());
    query.bindValue(":comment", song.value(QStringLiteral("comment")).toString());
    query.bindValue(":year", year > 0 ? QVariant(year) : QVariant());
    query.bindValue(":duration", song.value(QStringLiteral("duration")).toInt());
    query.bindValue(":bitrate", bitRate > 0 ? QString::number(bitRate) : QString());
    query.bindValue(":samplerate",
            samplingRate > 0 ? QString::number(samplingRate) : QString());
    query.bindValue(":bpm", bpm > 0 ? QVariant(bpm) : QVariant());
    query.bindValue(":location", location);
    query.bindValue(":filename", QFileInfo(location).fileName());
    query.bindValue(":filetype", song.value(QStringLiteral("suffix")).toString());
    query.bindValue(":size", song.value(QStringLiteral("size")).toVariant());
    query.bindValue(":tracknumber", track > 0 ? QString::number(track) : QString());
    query.bindValue(":cover_art", song.value(QStringLiteral("coverArt")).toString());
    bindCover(query, pCoverLocation, coverDigest, coverColor);
    if (!execQuery(query)) {
        return -1;
    }

    QSqlQuery idQuery(database);
    idQuery.prepare("SELECT id FROM " + kLibraryTable + " WHERE subsonic_id = :subsonic_id");
    idQuery.bindValue(":subsonic_id", subsonicId);
    if (!execQuery(idQuery) || !idQuery.next()) {
        return -1;
    }
    return idQuery.value(0).toInt();
}

/// Creates the playlist row for a sidebar key if needed and returns its id.
int playlistIdForKey(QSqlDatabase& database, const QString& key) {
    QSqlQuery insert(database);
    insert.prepare("INSERT OR IGNORE INTO " + kPlaylistsTable + " (name) VALUES (:name)");
    insert.bindValue(":name", key);
    execQuery(insert);

    QSqlQuery select(database);
    select.prepare("SELECT id FROM " + kPlaylistsTable + " WHERE name = :name");
    select.bindValue(":name", key);
    if (!execQuery(select) || !select.next()) {
        return -1;
    }
    return select.value(0).toInt();
}

QString albumLabel(const QJsonObject& album, bool withArtist) {
    QString label = album.value(QStringLiteral("name")).toString();
    if (label.isEmpty()) {
        label = album.value(QStringLiteral("title")).toString();
    }
    if (withArtist) {
        const QString artist = album.value(QStringLiteral("artist")).toString();
        if (!artist.isEmpty()) {
            label = artist + QStringLiteral(" – ") + label;
        }
    }
    const int year = album.value(QStringLiteral("year")).toInt();
    if (year > 0) {
        label += QStringLiteral(" (%1)").arg(year);
    }
    return label;
}

std::vector<std::unique_ptr<TreeItem>> albumItems(
        const QJsonArray& albums, bool withArtist) {
    std::vector<std::unique_ptr<TreeItem>> items;
    items.reserve(albums.size());
    for (const auto& value : albums) {
        const QJsonObject album = value.toObject();
        items.push_back(std::make_unique<TreeItem>(albumLabel(album, withArtist),
                QVariant(kAlbumPrefix + album.value(QStringLiteral("id")).toString())));
    }
    return items;
}

} // anonymous namespace

SubsonicFeature::SubsonicFeature(
        Library* pLibrary,
        UserSettingsPointer pConfig)
        : BaseExternalLibraryFeature(pLibrary, pConfig, QStringLiteral("subsonic")),
          m_pSidebarModel(make_parented<TreeItemModel>(this)),
          m_pClient(make_parented<SubsonicClient>(pConfig, this)),
          m_pCache(make_parented<SubsonicCache>(m_pClient.get(),
                  pConfig->getSettingsPath() + QStringLiteral("/subsonic_cache"),
                  this)),
          m_pPlaylistModel(nullptr),
          m_pSearchModel(nullptr),
          m_prefetchCount(pConfig->getValue(kPrefetchCountKey, kDefaultPrefetchCount)),
          m_searchSequence(0) {
    QString idColumn = LIBRARYTABLE_ID;
    QStringList columns = {
            LIBRARYTABLE_ID,
            LIBRARYTABLE_TITLE,
            LIBRARYTABLE_ARTIST,
            LIBRARYTABLE_ALBUM,
            LIBRARYTABLE_GENRE,
            LIBRARYTABLE_COMMENT,
            LIBRARYTABLE_GROUPING,
            LIBRARYTABLE_YEAR,
            LIBRARYTABLE_DURATION,
            LIBRARYTABLE_BITRATE,
            LIBRARYTABLE_SAMPLERATE,
            LIBRARYTABLE_BPM,
            LIBRARYTABLE_KEY,
            LIBRARYTABLE_TRACKNUMBER,
            TRACKLOCATIONSTABLE_LOCATION,
            LIBRARYTABLE_BPM_LOCK,
            LIBRARYTABLE_COVERART,
            LIBRARYTABLE_COVERART_SOURCE,
            LIBRARYTABLE_COVERART_TYPE,
            LIBRARYTABLE_COVERART_LOCATION,
            LIBRARYTABLE_COVERART_COLOR,
            LIBRARYTABLE_COVERART_DIGEST,
            LIBRARYTABLE_COVERART_HASH};
    QStringList searchColumns = {
            LIBRARYTABLE_ARTIST,
            LIBRARYTABLE_TITLE,
            LIBRARYTABLE_ALBUM,
            LIBRARYTABLE_GENRE,
            LIBRARYTABLE_COMMENT};

    m_trackSource = QSharedPointer<BaseTrackCache>::create(
            m_pTrackCollection,
            kLibraryTable,
            std::move(idColumn),
            std::move(columns),
            std::move(searchColumns),
            false);
    m_pPlaylistModel = new SubsonicPlaylistModel(
            this, pLibrary->trackCollectionManager(), m_trackSource, m_pCache.get());
    m_pSearchModel = new SubsonicPlaylistModel(
            this, pLibrary->trackCollectionManager(), m_trackSource, m_pCache.get());
    m_pSearchModel->setServerSearchEnabled(true);

    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    // Drop leftovers from a previous session that did not shut down cleanly
    dropTables(database);
    createTables(database);
    transaction.commit();

    connect(m_pClient.get(),
            &SubsonicClient::stateChanged,
            this,
            &SubsonicFeature::updateHomeView);
    connect(m_pCache.get(),
            &SubsonicCache::queueChanged,
            this,
            &SubsonicFeature::updateHomeView);
    for (auto* pModel : {m_pPlaylistModel, m_pSearchModel}) {
        connect(pModel,
                &SubsonicPlaylistModel::songNotReady,
                this,
                &SubsonicFeature::slotSongNotReady);
    }
    connect(m_pSearchModel,
            &SubsonicPlaylistModel::serverSearchRequested,
            this,
            &SubsonicFeature::slotServerSearchRequested);
    connect(m_pCache.get(),
            &SubsonicCache::coverCached,
            this,
            &SubsonicFeature::slotCoverCached);

    m_coverRefreshTimer.setSingleShot(true);
    m_coverRefreshTimer.setInterval(kCoverRefreshDelayMs);
    connect(&m_coverRefreshTimer, &QTimer::timeout, this, [this]() {
        // Models without a playlist have no table yet
        if (m_pPlaylistModel->initialized()) {
            m_pPlaylistModel->select();
        }
        if (m_pSearchModel->initialized()) {
            m_pSearchModel->showServerSearchResults();
        }
    });

    buildSidebarTree();
}

SubsonicFeature::~SubsonicFeature() {
    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    dropTables(database);
    transaction.commit();

    delete m_pSearchModel;
    delete m_pPlaylistModel;
}

void SubsonicFeature::buildSidebarTree() {
    m_loadedFolders.clear();
    auto pRootItem = TreeItem::newRoot(this);
    pRootItem->appendChild(tr("Search"), kSearch);
    pRootItem->appendChild(tr("Starred"), kStarred);
    pRootItem->appendChild(tr("Random"), kRandom);
    pRootItem->appendChild(tr("Recently Added"), kNewest);
    pRootItem->appendChild(tr("Artists"), kArtists);
    pRootItem->appendChild(tr("Playlists"), kPlaylists);
    m_pSidebarModel->setRootItem(std::move(pRootItem));
}

QVariant SubsonicFeature::title() {
    return tr("Subsonic");
}

bool SubsonicFeature::isSupported() {
    return true;
}

TreeItemModel* SubsonicFeature::sidebarModel() const {
    return m_pSidebarModel;
}

void SubsonicFeature::bindLibraryWidget(WLibrary* libraryWidget,
        KeyboardEventFilter* keyboard) {
    Q_UNUSED(keyboard);
    m_pHomeView = new WLibraryTextBrowser(libraryWidget);
    m_pHomeView->setOpenLinks(false);
    connect(m_pHomeView,
            &WLibraryTextBrowser::anchorClicked,
            this,
            &SubsonicFeature::htmlLinkClicked);
    libraryWidget->registerView(kHomeViewName, m_pHomeView);
    updateHomeView();
}

void SubsonicFeature::updateHomeView() {
    if (m_pHomeView) {
        m_pHomeView->setHtml(formatRootViewHtml());
    }
}

QString SubsonicFeature::formatRootViewHtml() const {
    // Lighter blue links, readable on dark and light backgrounds
    const auto link = [](const QString& href, const QString& text) {
        return QStringLiteral("<a style=\"color:#0496FF;\" href=\"%1\">%2</a>")
                .arg(href, text);
    };

    QString html;
    html.append(QStringLiteral("<h2>%1</h2>").arg(tr("Subsonic")));
    html.append(QStringLiteral("<p>%1</p>")
                    .arg(tr("Browse and play music from a Subsonic or "
                            "OpenSubsonic server (Navidrome, Gonic, "
                            "Airsonic, ...).")));

    QString status;
    QStringList links;
    switch (m_pClient->state()) {
    case SubsonicClient::State::NotConfigured:
        status = tr("No server configured.");
        links << link(QStringLiteral("settings"), tr("Set up server"));
        break;
    case SubsonicClient::State::Connecting:
        status = tr("Connecting to %1 ...").arg(m_pClient->serverUrl().toHtmlEscaped());
        break;
    case SubsonicClient::State::Connected: {
        const QString who = m_pClient->usesApiKey()
                ? tr("with API key")
                : tr("as <b>%1</b>").arg(m_pClient->username().toHtmlEscaped());
        status = tr("Connected to <b>%1</b> at %2 %3.")
                         .arg(m_pClient->serverDescription().toHtmlEscaped(),
                                 m_pClient->serverUrl().toHtmlEscaped(),
                                 who);
        links << link(QStringLiteral("refresh"), tr("Refresh"))
              << link(QStringLiteral("settings"), tr("Server settings"));
        break;
    }
    case SubsonicClient::State::Error:
        status = tr("Could not connect to %1.").arg(m_pClient->serverUrl().toHtmlEscaped());
        links << link(QStringLiteral("connect"), tr("Retry"))
              << link(QStringLiteral("settings"), tr("Server settings"));
        break;
    }
    html.append(QStringLiteral("<p>%1</p>").arg(status));
    if (!m_pClient->lastError().isEmpty()) {
        html.append(QStringLiteral("<p style=\"color:#e05050;\">%1</p>")
                        .arg(m_pClient->lastError().toHtmlEscaped().replace(
                                QChar('\n'), QStringLiteral("<br>"))));
    }
    html.append(QStringLiteral("<p>%1</p>").arg(links.join(QStringLiteral(" &middot; "))));

    html.append(QStringLiteral("<h3>%1</h3>").arg(tr("Download cache")));
    html.append(QStringLiteral("<p>%1</p>")
                    .arg(tr("Songs are downloaded to %1 before they can be "
                            "loaded into a deck. Selecting a song in the "
                            "track list starts its download. Use the search "
                            "box in \"Search\" to search the server.")
                                    .arg(m_pCache->cacheDir().toHtmlEscaped())));
    const int queued = m_pCache->queuedCount();
    if (queued > 0) {
        html.append(QStringLiteral("<p>%1 %2</p>")
                        .arg(tr("%n song(s) waiting for download.", nullptr, queued),
                                link(QStringLiteral("clearqueue"), tr("Cancel"))));
    }
    return html;
}

void SubsonicFeature::htmlLinkClicked(const QUrl& link) {
    const QString action = link.path();
    if (action == QStringLiteral("settings")) {
        if (editSettings()) {
            buildSidebarTree();
            m_pClient->connectToServer();
        }
    } else if (action == QStringLiteral("connect")) {
        m_pClient->connectToServer();
    } else if (action == QStringLiteral("refresh")) {
        buildSidebarTree();
        m_pClient->connectToServer();
    } else if (action == QStringLiteral("clearqueue")) {
        m_pCache->clearQueue();
    } else {
        qDebug() << "Unknown link clicked" << link;
    }
}

bool SubsonicFeature::editSettings() {
    m_pClient->restoreCredentials();

    QDialog dialog(m_pHomeView);
    dialog.setWindowTitle(tr("Subsonic Server"));

    auto* pServerUrl = new QLineEdit(m_pClient->serverUrl(), &dialog);
    pServerUrl->setPlaceholderText(QStringLiteral("https://music.example.com"));
    auto* pUseApiKey = new QCheckBox(tr("Log in with an API key (OpenSubsonic)"), &dialog);
    pUseApiKey->setChecked(m_pClient->usesApiKey());
    auto* pUsername = new QLineEdit(m_pClient->username(), &dialog);
    auto* pSecret = new QLineEdit(&dialog);
    pSecret->setEchoMode(QLineEdit::Password);
    if (m_pClient->isConfigured()) {
        pSecret->setPlaceholderText(tr("(unchanged)"));
    }
    auto* pSecretLabel = new QLabel(&dialog);
    auto* pUsernameLabel = new QLabel(tr("User name"), &dialog);

    const auto updateMode = [=]() {
        const bool apiKey = pUseApiKey->isChecked();
        pSecretLabel->setText(apiKey ? tr("API key") : tr("Password"));
        pUsername->setEnabled(!apiKey);
        pUsernameLabel->setEnabled(!apiKey);
    };
    connect(pUseApiKey, &QCheckBox::toggled, &dialog, updateMode);
    updateMode();

    auto* pInfo = new QLabel(
            tr("Enter the base URL of the server, without \"/rest\".<br>"
               "The password or API key is stored in the system keychain."),
            &dialog);
    pInfo->setWordWrap(true);

    auto* pButtons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(pButtons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto* pLayout = new QFormLayout(&dialog);
    pLayout->addRow(pInfo);
    pLayout->addRow(tr("Server URL"), pServerUrl);
    pLayout->addRow(pUseApiKey);
    pLayout->addRow(pUsernameLabel, pUsername);
    pLayout->addRow(pSecretLabel, pSecret);
    pLayout->addRow(pButtons);
    dialog.resize(480, dialog.sizeHint().height());

    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    if (pServerUrl->text().trimmed().isEmpty()) {
        return false;
    }
    m_pClient->setCredentials(pServerUrl->text(),
            pUseApiKey->isChecked() ? QString() : pUsername->text(),
            pSecret->text(),
            pUseApiKey->isChecked());
    return true;
}

void SubsonicFeature::ensureConnected() {
    m_pClient->restoreCredentials();
    if (m_pClient->state() == SubsonicClient::State::NotConfigured &&
            m_pClient->isConfigured()) {
        m_pClient->connectToServer();
    }
}

void SubsonicFeature::activate() {
    ensureConnected();
    updateHomeView();
    emit enableCoverArtDisplay(true);
    emit switchToView(kHomeViewName);
    emit disableSearch();
}

void SubsonicFeature::activateChild(const QModelIndex& index) {
    if (!index.isValid()) {
        return;
    }
    const TreeItem* pItem = static_cast<TreeItem*>(index.internalPointer());
    if (!pItem) {
        return;
    }
    const QString key = pItem->getData().toString();
    if (key.isEmpty()) {
        return;
    }
    ensureConnected();
    if (!m_pClient->isConfigured()) {
        activate();
        return;
    }

    if (key == kSearch) {
        showSearch();
        return;
    }
    if (key == kNewest || key == kArtists || key == kPlaylists ||
            key.startsWith(kArtistPrefix)) {
        if (!m_loadedFolders.contains(key)) {
            loadChildren(key, QPersistentModelIndex(index));
        }
        return;
    }
    loadSongs(key);
}

void SubsonicFeature::setChildren(const QPersistentModelIndex& index,
        std::vector<std::unique_ptr<TreeItem>>&& children) {
    if (!index.isValid()) {
        // The tree was rebuilt in the meantime
        return;
    }
    const QModelIndex parent(index);
    const TreeItem* pParent = m_pSidebarModel->getItem(parent);
    if (pParent->childRows() > 0) {
        m_pSidebarModel->removeRows(0, pParent->childRows(), parent);
    }
    if (!children.empty()) {
        m_pSidebarModel->insertTreeItemRows(std::move(children), 0, parent);
    }
    m_loadedFolders.insert(pParent->getData().toString());
}

void SubsonicFeature::loadChildren(const QString& key, const QPersistentModelIndex& index) {
    if (key == kNewest) {
        QUrlQuery params;
        params.addQueryItem(QStringLiteral("type"), QStringLiteral("newest"));
        params.addQueryItem(QStringLiteral("size"), QString::number(kListSize));
        m_pClient->call(QStringLiteral("getAlbumList2"),
                params,
                this,
                [this, index](const QJsonObject& response, const QString& error) {
                    if (!error.isEmpty()) {
                        return;
                    }
                    const QJsonArray albums = response.value(QStringLiteral("albumList2"))
                                                      .toObject()
                                                      .value(QStringLiteral("album"))
                                                      .toArray();
                    setChildren(index, albumItems(albums, true));
                });
    } else if (key == kArtists) {
        m_pClient->call(QStringLiteral("getArtists"),
                QUrlQuery(),
                this,
                [this, index](const QJsonObject& response, const QString& error) {
                    if (!error.isEmpty()) {
                        return;
                    }
                    std::vector<std::unique_ptr<TreeItem>> items;
                    const QJsonArray indexes = response.value(QStringLiteral("artists"))
                                                       .toObject()
                                                       .value(QStringLiteral("index"))
                                                       .toArray();
                    for (const auto& indexValue : indexes) {
                        const QJsonArray artists = indexValue.toObject()
                                                           .value(QStringLiteral("artist"))
                                                           .toArray();
                        for (const auto& artistValue : artists) {
                            const QJsonObject artist = artistValue.toObject();
                            items.push_back(std::make_unique<TreeItem>(
                                    artist.value(QStringLiteral("name")).toString(),
                                    QVariant(kArtistPrefix +
                                            artist.value(QStringLiteral("id"))
                                                    .toString())));
                        }
                    }
                    setChildren(index, std::move(items));
                });
    } else if (key == kPlaylists) {
        m_pClient->call(QStringLiteral("getPlaylists"),
                QUrlQuery(),
                this,
                [this, index](const QJsonObject& response, const QString& error) {
                    if (!error.isEmpty()) {
                        return;
                    }
                    std::vector<std::unique_ptr<TreeItem>> items;
                    const QJsonArray playlists = response.value(QStringLiteral("playlists"))
                                                         .toObject()
                                                         .value(QStringLiteral("playlist"))
                                                         .toArray();
                    for (const auto& value : playlists) {
                        const QJsonObject playlist = value.toObject();
                        items.push_back(std::make_unique<TreeItem>(
                                playlist.value(QStringLiteral("name")).toString(),
                                QVariant(kPlaylistPrefix +
                                        playlist.value(QStringLiteral("id")).toString())));
                    }
                    setChildren(index, std::move(items));
                });
    } else if (key.startsWith(kArtistPrefix)) {
        QUrlQuery params;
        params.addQueryItem(QStringLiteral("id"), key.mid(kArtistPrefix.size()));
        m_pClient->call(QStringLiteral("getArtist"),
                params,
                this,
                [this, index](const QJsonObject& response, const QString& error) {
                    if (!error.isEmpty()) {
                        return;
                    }
                    const QJsonArray albums = response.value(QStringLiteral("artist"))
                                                      .toObject()
                                                      .value(QStringLiteral("album"))
                                                      .toArray();
                    setChildren(index, albumItems(albums, false));
                });
    }
}

void SubsonicFeature::loadSongs(const QString& key) {
    QString method;
    QUrlQuery params;
    // Path to the song array in the response
    QString container;
    QString songsField = QStringLiteral("song");
    if (key == kStarred) {
        method = QStringLiteral("getStarred2");
        container = QStringLiteral("starred2");
    } else if (key == kRandom) {
        method = QStringLiteral("getRandomSongs");
        container = QStringLiteral("randomSongs");
        params.addQueryItem(QStringLiteral("size"), QString::number(kListSize));
    } else if (key.startsWith(kAlbumPrefix)) {
        method = QStringLiteral("getAlbum");
        container = QStringLiteral("album");
        params.addQueryItem(QStringLiteral("id"), key.mid(kAlbumPrefix.size()));
    } else if (key.startsWith(kPlaylistPrefix)) {
        method = QStringLiteral("getPlaylist");
        container = QStringLiteral("playlist");
        songsField = QStringLiteral("entry");
        params.addQueryItem(QStringLiteral("id"), key.mid(kPlaylistPrefix.size()));
    } else {
        kLogger.warning() << "Unknown sidebar key" << key;
        return;
    }

    m_pendingSongsKey = key;
    m_pClient->call(method,
            params,
            this,
            [this, key, container, songsField](
                    const QJsonObject& response, const QString& error) {
                if (key != m_pendingSongsKey) {
                    // The user clicked another entry in the meantime
                    return;
                }
                m_pendingSongsKey.clear();
                if (!error.isEmpty()) {
                    return;
                }
                showSongs(key,
                        response.value(container)
                                .toObject()
                                .value(songsField)
                                .toArray());
            });
}

void SubsonicFeature::showSongs(const QString& key, const QJsonArray& songs) {
    storeSongs(key, songs);
    emit saveModelState();
    m_pPlaylistModel->setPlaylist(key);
    emit showTrackModel(m_pPlaylistModel);
}

void SubsonicFeature::storeSongs(const QString& key, const QJsonArray& songs) {
    QList<SubsonicCache::Song> cacheSongs;
    cacheSongs.reserve(songs.size());
    QSet<QString> missingCovers;

    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    const int playlistId = playlistIdForKey(database, key);
    if (playlistId < 0) {
        return;
    }
    QSqlQuery clear(database);
    clear.prepare("DELETE FROM " + kPlaylistTracksTable + " WHERE playlist_id = :id");
    clear.bindValue(":id", playlistId);
    execQuery(clear);

    QSqlQuery insert(database);
    insert.prepare("INSERT INTO " + kPlaylistTracksTable +
            " (playlist_id, track_id, position) "
            "VALUES (:playlist_id, :track_id, :position)");
    int position = 0;
    for (const auto& value : songs) {
        const QJsonObject song = value.toObject();
        if (song.value(QStringLiteral("isVideo")).toBool()) {
            continue;
        }
        const SubsonicCache::Song cacheSong{
                song.value(QStringLiteral("id")).toString(),
                song.value(QStringLiteral("suffix")).toString()};
        const QString location = m_pCache->locationFor(cacheSong);

        const QString coverArtId = song.value(QStringLiteral("coverArt")).toString();
        const CoverData* pCover = coverArtId.isEmpty() ? nullptr : coverData(coverArtId);
        if (!coverArtId.isEmpty() && !pCover) {
            missingCovers.insert(coverArtId);
        }
        const int trackId = pCover
                ? upsertSong(database,
                          song,
                          location,
                          &pCover->location,
                          pCover->digest,
                          pCover->color)
                : upsertSong(database, song, location, nullptr, QByteArray(), QVariant());
        if (trackId < 0) {
            continue;
        }
        insert.bindValue(":playlist_id", playlistId);
        insert.bindValue(":track_id", trackId);
        insert.bindValue(":position", ++position);
        execQuery(insert);
        cacheSongs.append(cacheSong);
    }
    transaction.commit();

    // Download the first songs right away, the rest when selected
    m_pCache->clearQueue();
    m_pCache->remember(cacheSongs);
    m_pCache->enqueue(cacheSongs.mid(0, m_prefetchCount));
    m_pCache->fetchCovers(missingCovers);
}

void SubsonicFeature::showSearch() {
    {
        QSqlDatabase database = m_pTrackCollection->database();
        ScopedTransaction transaction(database);
        playlistIdForKey(database, kSearch);
        transaction.commit();
    }
    emit saveModelState();
    m_pSearchModel->setPlaylist(kSearch);
    m_pSearchModel->showServerSearchResults();
    // Also restores the last query into the search box
    emit showTrackModel(m_pSearchModel);
}

void SubsonicFeature::slotServerSearchRequested(const QString& query) {
    const int sequence = ++m_searchSequence;
    const QString trimmed = query.trimmed();
    if (trimmed.size() < kMinSearchLength) {
        storeSongs(kSearch, QJsonArray());
        m_pSearchModel->showServerSearchResults();
        return;
    }
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("query"), trimmed);
    params.addQueryItem(QStringLiteral("songCount"), QString::number(kSearchSize));
    params.addQueryItem(QStringLiteral("artistCount"), QStringLiteral("0"));
    params.addQueryItem(QStringLiteral("albumCount"), QStringLiteral("0"));
    m_pClient->call(QStringLiteral("search3"),
            params,
            this,
            [this, sequence](const QJsonObject& response, const QString& error) {
                if (sequence != m_searchSequence) {
                    // A newer query is on its way
                    return;
                }
                if (!error.isEmpty()) {
                    return;
                }
                storeSongs(kSearch,
                        response.value(QStringLiteral("searchResult3"))
                                .toObject()
                                .value(QStringLiteral("song"))
                                .toArray());
                m_pSearchModel->showServerSearchResults();
            });
}

const SubsonicFeature::CoverData* SubsonicFeature::coverData(const QString& coverArtId) {
    const auto it = m_coverData.constFind(coverArtId);
    if (it != m_coverData.constEnd()) {
        return &it.value();
    }
    const QString location = m_pCache->coverLocationFor(coverArtId);
    if (!QFileInfo::exists(location)) {
        return nullptr;
    }
    const QImage image(location);
    if (image.isNull()) {
        return nullptr;
    }
    CoverData data;
    data.location = location;
    data.digest = CoverImageUtils::calculateDigest(image);
    data.color = mixxx::RgbColor::toQVariant(CoverImageUtils::extractBackgroundColor(image));
    return &m_coverData.insert(coverArtId, data).value();
}

void SubsonicFeature::slotCoverCached(const QString& coverArtId, const QString& location) {
    Q_UNUSED(location);
    const CoverData* pCover = coverData(coverArtId);
    if (!pCover) {
        return;
    }
    QSqlDatabase database = m_pTrackCollection->database();
    QSqlQuery query(database);
    query.prepare("UPDATE " + kLibraryTable +
            " SET coverart=:coverart, coverart_source=:coverart_source, "
            "coverart_type=:coverart_type, coverart_location=:coverart_location, "
            "coverart_color=:coverart_color, coverart_digest=:coverart_digest, "
            "coverart_hash=:coverart_hash WHERE cover_art=:cover_art");
    bindCover(query, &pCover->location, pCover->digest, pCover->color);
    query.bindValue(":cover_art", coverArtId);
    execQuery(query);
    // Several covers usually arrive in a burst; refresh once
    m_coverRefreshTimer.start();
}

void SubsonicFeature::slotSongNotReady(const QString& location) {
    Q_UNUSED(location);
    QToolTip::showText(QCursor::pos(),
            tr("Downloading from the Subsonic server, try again in a moment."));
}

std::unique_ptr<BaseSqlTableModel>
SubsonicFeature::createPlaylistModelForPlaylist(const QVariant& data) {
    const QString key = data.toString();
    if (key.isEmpty()) {
        return {};
    }
    auto pModel = std::make_unique<SubsonicPlaylistModel>(this,
            m_pLibrary->trackCollectionManager(),
            m_trackSource,
            m_pCache.get());
    pModel->setPlaylist(key);
    return pModel;
}
