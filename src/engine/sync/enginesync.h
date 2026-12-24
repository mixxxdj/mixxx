#pragma once

#include <gtest/gtest_prod.h>

#include <optional>

#include "engine/sync/syncable.h"
#include "preferences/usersettings.h"

class InternalClock;
class EngineChannel;

const QString kBpmConfigGroup = QStringLiteral("[BPM]");
const QString kSyncLockAlgorithmConfigKey = QStringLiteral("sync_lock_algorithm");

/// EngineSync is the heart of the Mixxx Sync Lock engine.  It knows which objects
/// (Decks, Internal Clock, etc) are participating in Sync and what their statuses
/// are. It also orchestrates sync handoffs between different decks as they play,
/// stop, or request their status to change.
class EngineSync : public SyncableListener {
  public:
    // Remove pick SyncLockAlgorithm when new beatgrid detection
    // and editing code is committed and we no longer need the lock bpm fallback option.
    enum SyncLockAlgorithm {
        // New behavior, which should work if beatgrids are reliable.
        PREFER_SOFT_LEADER,
        // Old 2.3 behavior, which works around some issues with bad beatgrid detection, mostly
        // for auto DJ mode.
        PREFER_LOCK_BPM
    };

    /// Beat distance and tempo of a phase reference.
    struct PhaseReference {
        double beatDistance;
        mixxx::Bpm bpm;
    };

    explicit EngineSync(UserSettingsPointer pConfig);
    ~EngineSync() override;

    /// Used by Syncables to tell EngineSync it wants to be enabled in a
    /// specific mode. If the state change is accepted, EngineSync calls
    /// Syncable::notifySyncModeChanged.
    void requestSyncMode(Syncable* pSyncable, SyncMode state) override;

    /// Syncables notify EngineSync directly about various events. EngineSync
    /// does not have a say in whether these succeed or not, they are simply
    /// notifications.
    void notifyBaseBpmChanged(Syncable* pSyncable, mixxx::Bpm bpm) override;
    void notifyRateChanged(Syncable* pSyncable, mixxx::Bpm bpm) override;
    void requestBpmUpdate(Syncable* pSyncable, mixxx::Bpm bpm) override;

    /// Instantaneous BPM refers to the actual, honest-to-god speed of playback
    /// at any moment, including any scratching that may be happening.
    void notifyInstantaneousBpmChanged(Syncable* pSyncable, mixxx::Bpm bpm) override;

    /// the beat distance is updated on every callback.
    void notifyBeatDistanceChanged(Syncable* pSyncable, double beatDistance) override;

    /// Notify the engine that a syncable has started or stopped playing
    void notifyPlayingAudible(Syncable* pSyncable, bool playingAudible) override;
    void notifyScratching(Syncable* pSyncable, bool scratching) override;
    void notifySeek(Syncable* pSyncable, mixxx::audio::FramePos position) override;

    /// Used to pick a sync target for cases where Leader sync mode is not sufficient.
    /// Guaranteed to pick a Syncable that is a real deck and has an EngineBuffer,
    /// but can return nullptr if there are no choices.
    /// First choice is Leader sync, if it's a real deck,
    /// then it will fall back to the first playing syncable deck,
    /// then it will fall back to the first playing deck,
    /// then it will fall back to the first non-playing deck.
    /// If there is literally nothing loaded, returns nullptr.
    Syncable* pickNonSyncSyncTarget(EngineChannel* pDontPick) const;

    /// Used to test whether changing the rate of a Syncable would change the rate
    /// of other Syncables that are playing. Returns true even if the other decks
    /// are not audible.
    bool otherSyncedPlaying(const QString& group);

    /// Returns the phase reference of the synced deck `group`, or
    /// std::nullopt if it has none. The reference is the internal clock while
    /// another synced deck plays.
    std::optional<PhaseReference> phaseReference(const QString& group);

    void addSyncableDeck(Syncable* pSyncable);
    EngineChannel* getLeaderChannel() const;
    void onCallbackStart(mixxx::audio::SampleRate sampleRate, std::size_t bufferSize);
    void onCallbackEnd(mixxx::audio::SampleRate sampleRate, std::size_t bufferSize);

  private:
    /// Iterate over decks, and based on sync and play status, pick a new Leader, or return the
    /// explicit leader if the one has been selected. If triggering_syncable is not null, we treat
    /// it as if it had newStatus because we may be in the process of enabling or disabling it.
    Syncable* pickLeader(Syncable* triggering_syncable, bool newStatus);

    /// Find a deck to match against, used in the case where there is no sync Leader.
    /// Looks first for a playing deck, and falls back to the first non-playing deck.
    /// If the requester is playing, don't match against a non-playing deck because
    /// that would be strange behavior for the user.
    /// Returns nullptr if none can be found.
    Syncable* findBpmMatchTarget(Syncable* requester);

    /// Activate a specific syncable as Leader.
    void activateLeader(Syncable* pSyncable, bool explicitLeader);

    /// Activate a specific channel as Follower. Sets the syncable's bpm and
    /// beatDistance to match the Leader.
    void activateFollower(Syncable* pSyncable);

    // Activate a specific syncable as Leader, with the appropriate submode.
    void activateLeader(Syncable* pSyncable, SyncMode leaderType);

    /// Unsets all sync state on a Syncable.
    void deactivateSync(Syncable* pSyncable);

    /// This utility method returns true if it finds a deck not in SyncMode::None.
    bool syncDeckExists() const;

    /// Return the current BPM of the Leader Syncable. If no Leader syncable is
    /// set then returns the BPM of the internal clock.
    mixxx::Bpm leaderBpm() const;

    /// Returns the current beat distance of the Leader Syncable. If no Leader
    /// Syncable is set, then returns the beat distance of the internal clock.
    double leaderBeatDistance() const;

    /// Returns the overall average BPM of the Leader Syncable if it were playing
    /// at 1.0 rate. This is used to calculate half/double multipliers and whether
    /// the Leader has a bpm at all.
    mixxx::Bpm leaderBaseBpm() const;

    /// Set the BPM on every sync-enabled Syncable except pSource.
    void updateLeaderBpm(Syncable* pSource, mixxx::Bpm bpm);

    /// Set the Leader instantaneous BPM on every sync-enabled Syncable except
    /// pSource.
    void updateLeaderInstantaneousBpm(Syncable* pSource, mixxx::Bpm bpm);

    /// Set the Leader beat distance on every sync-enabled Syncable except
    /// pSource.
    void updateLeaderBeatDistance(Syncable* pSource, double beatDistance);

    /// Initialize the leader parameters using the provided syncable as the source.
    /// This should only be called for "major" updates, like a new track or change in
    /// leader. Should not be called on every buffer callback.
    void reinitLeaderParams(Syncable* pSource);

    /// Returns true if a synced deck other than `pSyncable` plays. `pSyncable`
    /// may be null.
    bool isOtherSyncedDeckPlaying(const Syncable* pSyncable) const;

    /// Iff there is a single playing syncable in sync mode, return it.
    /// This is used to initialize leader params.
    Syncable* getUniquePlayingSyncedDeck() const;

    /// Only for testing. Do not use.
    Syncable* getSyncableForGroup(const QString& group);

    /// Only for testing. Do not use.
    Syncable* getLeaderSyncable() override {
        return m_pLeaderSyncable;
    }

    bool isSyncLeader(Syncable* pSyncable) {
        if (isLeader(pSyncable->getSyncMode())) {
            DEBUG_ASSERT(m_pLeaderSyncable == pSyncable);
            return true;
        }
        return false;
    }

    FRIEND_TEST(EngineSyncTest, EnableOneDeckInitsLeader);
    FRIEND_TEST(EngineSyncTest, EnableOneDeckInitializesLeader);
    FRIEND_TEST(EngineSyncTest, SyncToNonSyncDeck);
    FRIEND_TEST(EngineSyncTest, SetFileBpmUpdatesLocalBpm);
    FRIEND_TEST(EngineSyncTest, BpmAdjustFactor);
    FRIEND_TEST(EngineSyncTest, MomentarySyncAlgorithmTwo);
    friend class EngineSyncTest;

    UserSettingsPointer m_pConfig;
    /// The InternalClock syncable.
    InternalClock* m_pInternalClock;
    /// The current Syncable that is the leader.
    Syncable* m_pLeaderSyncable;
    /// The list of all Syncables registered via addSyncableDeck.
    QList<Syncable*> m_syncables;
};
