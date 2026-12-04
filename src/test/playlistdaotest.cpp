#include "library/dao/playlistdao.h"
#include "library/dao/trackschema.h"
#include "library/trackcollection.h"
#include "test/librarytest.h"

class PlaylistDAOTest : public LibraryTest {
  protected:
    PlaylistDAO& playlistDao() {
        return internalCollection()->getPlaylistDAO();
    }

    QSet<int> playlistsTrackIsIn(TrackId trackId) {
        QSet<int> playlistIds;
        playlistDao().getPlaylistsTrackIsIn(trackId, &playlistIds);
        return playlistIds;
    }
};

TEST_F(PlaylistDAOTest, deleteUnlockedPlaylistsKeepsLockedPlaylists) {
    const int unlockedId1 = playlistDao().createPlaylist("unlocked 1");
    const int lockedId = playlistDao().createPlaylist("locked");
    const int unlockedId2 = playlistDao().createPlaylist("unlocked 2");
    ASSERT_NE(kInvalidPlaylistId, unlockedId1);
    ASSERT_NE(kInvalidPlaylistId, lockedId);
    ASSERT_NE(kInvalidPlaylistId, unlockedId2);
    ASSERT_TRUE(playlistDao().setPlaylistLocked(lockedId, true));

    EXPECT_TRUE(playlistDao().deleteUnlockedPlaylists(QStringList{
            QString::number(unlockedId1),
            QString::number(lockedId),
            QString::number(unlockedId2)}));

    EXPECT_FALSE(playlistDao().playlistExists(unlockedId1));
    EXPECT_TRUE(playlistDao().playlistExists(lockedId));
    EXPECT_FALSE(playlistDao().playlistExists(unlockedId2));
}

TEST_F(PlaylistDAOTest, removingOneOfTwoCopiesKeepsMembership) {
    const TrackId trackId(QVariant(1));
    const int playlistId = playlistDao().createPlaylist("duplicates");
    ASSERT_NE(kInvalidPlaylistId, playlistId);
    ASSERT_TRUE(playlistDao().appendTracksToPlaylist({trackId, trackId}, playlistId));

    playlistDao().removeTrackFromPlaylist(playlistId, 1);
    EXPECT_EQ(QSet<int>{playlistId}, playlistsTrackIsIn(trackId));

    playlistDao().removeTrackFromPlaylist(playlistId, 1);
    EXPECT_TRUE(playlistsTrackIsIn(trackId).isEmpty());
}

TEST_F(PlaylistDAOTest, clearAutoDJQueueUpdatesMembership) {
    const TrackId trackId(QVariant(1));
    const int autoDjId = playlistDao().createPlaylist(
            AUTODJ_TABLE, PlaylistDAO::PLHT_AUTO_DJ);
    ASSERT_NE(kInvalidPlaylistId, autoDjId);
    ASSERT_TRUE(playlistDao().appendTrackToPlaylist(trackId, autoDjId));
    ASSERT_EQ(QSet<int>{autoDjId}, playlistsTrackIsIn(trackId));

    playlistDao().clearAutoDJQueue();

    EXPECT_TRUE(playlistsTrackIsIn(trackId).isEmpty());
}

TEST_F(PlaylistDAOTest, deletePlaylistsUpdatesMembership) {
    const TrackId trackId(QVariant(1));
    const int playlistId1 = playlistDao().createPlaylist("playlist 1");
    const int playlistId2 = playlistDao().createPlaylist("playlist 2");
    ASSERT_NE(kInvalidPlaylistId, playlistId1);
    ASSERT_NE(kInvalidPlaylistId, playlistId2);
    ASSERT_TRUE(playlistDao().appendTrackToPlaylist(trackId, playlistId1));
    ASSERT_TRUE(playlistDao().appendTrackToPlaylist(trackId, playlistId2));

    EXPECT_TRUE(playlistDao().deletePlaylists(
            QStringList{QString::number(playlistId1)}));

    EXPECT_EQ(QSet<int>{playlistId2}, playlistsTrackIsIn(trackId));
}
