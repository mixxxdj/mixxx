#include "test/librarytest.h"

#include "library/coverartcache.h"
#include "library/dateformatbroadcaster.h"
#include "library/library_prefs.h"
#include "track/track.h"

namespace {

const bool kInMemoryDbConnection = true;

void deleteTrack(Track* pTrack) {
    // Delete track objects directly in unit tests with
    // no main event loop
    delete pTrack;
};

std::unique_ptr<TrackCollectionManager> newTrackCollectionManager(
        UserSettingsPointer userSettings,
        muxxx::DbConnectionPoolPtr dbConnectionPool) {
    const auto dbConnection = muxxx::DbConnectionPooled(dbConnectionPool);
    if (!MuxxxDb::initDatabaseSchema(dbConnection)) {
        return nullptr;
    }
    return std::make_unique<TrackCollectionManager>(
            nullptr,
            std::move(userSettings),
            std::move(dbConnectionPool),
            deleteTrack);
}

} // namespace

LibraryTest::LibraryTest()
        : MuxxxDbTest(kInMemoryDbConnection),
          m_pTrackCollectionManager(newTrackCollectionManager(config(), dbConnectionPooler())),
          m_keyNotationCO(muxxx::library::prefs::kKeyNotationConfigKey) {
    CoverArtCache::createInstance();
    DateFormatChangedBroadcaster::createInstance();
}

LibraryTest::~LibraryTest() {
    CoverArtCache::destroy();
    DateFormatChangedBroadcaster::destroy();
}

TrackPointer LibraryTest::getOrAddTrackByLocation(
        const QString& trackLocation) const {
    return m_pTrackCollectionManager->getOrAddTrack(
            TrackRef::fromFilePath(trackLocation));
}
