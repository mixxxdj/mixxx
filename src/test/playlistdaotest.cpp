#include "library/dao/playlistdao.h"
#include "library/trackcollection.h"
#include "test/librarytest.h"

class PlaylistDAOTest : public LibraryTest {
  protected:
    PlaylistDAO& playlistDao() {
        return internalCollection()->getPlaylistDAO();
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
