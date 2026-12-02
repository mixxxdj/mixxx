// #include "library/coverart.h"
// #include "sources/soundsourceproxy.h"
// #include "test/soundsourceproviderregistration.h"
#include "test/muxxxtest.h"
#include "track/cue.h"
#include "track/track.h"

// Test for updating track metadata and cover art from files.
class TrackHotcueOrderByPosTest : public MuxxxTest {
  protected:
    static TrackPointer newTestTrack() {
        return Track::newTemporary(
                QDir(MuxxxTest::getOrInitTestDir().filePath(QStringLiteral("track-test-data"))),
                "THOBP.mp3");
    }
};

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesKeepOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create hotcues with ascending position but unordered indices
    CuePointer pHotcue1 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            2,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue2 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            1,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue3 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            7,
            muxxx::audio::FramePos(300),
            muxxx::audio::kInvalidFramePos,
            muxxx::PredefinedColorPalettes::kDefaultCueColor);
    CuePointer pHotcue4 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            5,
            muxxx::audio::FramePos(400),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::KeepOffsets);

    // Hotcues indices by position should now be 1 2 5 7
    EXPECT_EQ(pHotcue1->getHotCue(), 1);
    EXPECT_EQ(pHotcue2->getHotCue(), 2);
    EXPECT_EQ(pHotcue3->getHotCue(), 5);
    EXPECT_EQ(pHotcue4->getHotCue(), 7);
}

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesRemoveOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create hotcues with ascending position but unordered indices
    CuePointer pHotcue1 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            2,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue2 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            1,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue3 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            7,
            muxxx::audio::FramePos(300),
            muxxx::audio::kInvalidFramePos,
            muxxx::PredefinedColorPalettes::kDefaultCueColor);
    CuePointer pHotcue4 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            5,
            muxxx::audio::FramePos(400),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::RemoveOffsets);

    // Hotcues indices by position should now be 0 1 2 3
    EXPECT_EQ(pHotcue1->getHotCue(), 0);
    EXPECT_EQ(pHotcue2->getHotCue(), 1);
    EXPECT_EQ(pHotcue3->getHotCue(), 2);
    EXPECT_EQ(pHotcue4->getHotCue(), 3);
}

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesDuplicatePositionsKeepOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create hotcues with ascending positions, two of them sharing
    // the same position
    CuePointer pHotcue1 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            3,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue2 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            1,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue3 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            7,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue4 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            5,
            muxxx::audio::FramePos(400),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::KeepOffsets);

    // Hotcues indices by position should now be 1 3 5 7. The two hotcues
    // at position 200 retain their existing order (indices 1 and 7),
    // i.e. none of them is swallowed or reassigned to a duplicate index.
    EXPECT_EQ(pHotcue1->getHotCue(), 1);
    EXPECT_EQ(pHotcue2->getHotCue(), 3);
    EXPECT_EQ(pHotcue3->getHotCue(), 5);
    EXPECT_EQ(pHotcue4->getHotCue(), 7);
}

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesDuplicatePositionsRemoveOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create hotcues with ascending positions, two of them sharing
    // the same position
    CuePointer pHotcue1 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            3,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue2 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            1,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue3 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            7,
            muxxx::audio::FramePos(200),
            muxxx::audio::kInvalidFramePos);
    CuePointer pHotcue4 = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            5,
            muxxx::audio::FramePos(400),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::RemoveOffsets);

    // Hotcues indices by position should now be 0 1 2 3. The two hotcues
    // at position 200 retain their existing order (indices 1 and 7),
    // i.e. none of them is swallowed or reassigned to a duplicate index.
    EXPECT_EQ(pHotcue1->getHotCue(), 0);
    EXPECT_EQ(pHotcue2->getHotCue(), 1);
    EXPECT_EQ(pHotcue3->getHotCue(), 2);
    EXPECT_EQ(pHotcue4->getHotCue(), 3);
}

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesMixedTypesDuplicatePositionsKeepOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create a hotcue, a loop and a jump cue at the same position, with
    // indices defining an existing order that differs from the type order
    CuePointer pHotcue = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            9,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pLoop = pTrack->createAndAddCue(muxxx::CueType::Loop,
            7,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pJump = pTrack->createAndAddCue(muxxx::CueType::Jump,
            8,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::KeepOffsets);

    // The cues retain their existing order at the same position, i.e.
    // each of them keeps its current index: loop 7, jump 8, hotcue 9
    EXPECT_EQ(pLoop->getHotCue(), 7);
    EXPECT_EQ(pJump->getHotCue(), 8);
    EXPECT_EQ(pHotcue->getHotCue(), 9);
}

TEST_F(TrackHotcueOrderByPosTest, orderHotcuesMixedTypesDuplicatePositionsRemoveOffsets) {
    auto pTrack = newTestTrack();
    pTrack->markClean();

    // create a hotcue, a loop and a jump cue at the same position, with
    // indices defining an existing order that differs from the type order
    CuePointer pHotcue = pTrack->createAndAddCue(muxxx::CueType::HotCue,
            9,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pLoop = pTrack->createAndAddCue(muxxx::CueType::Loop,
            7,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);
    CuePointer pJump = pTrack->createAndAddCue(muxxx::CueType::Jump,
            8,
            muxxx::audio::FramePos(100),
            muxxx::audio::kInvalidFramePos);

    pTrack->setHotcueIndicesSortedByPosition(HotcueSortMode::RemoveOffsets);

    // The consecutive indices 0 1 2 are assigned keeping the existing
    // order at the same position: loop, jump, hotcue
    EXPECT_EQ(pLoop->getHotCue(), 0);
    EXPECT_EQ(pJump->getHotCue(), 1);
    EXPECT_EQ(pHotcue->getHotCue(), 2);
}
