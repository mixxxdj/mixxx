#include "library/library_prefs.h"

// Don't use nested namespaces here to ensure that both the
// definition and declaration of the constants match! Typos
// or missing definitions/declarations will then be detected
// reliably at compile time.

const ConfigKey muxxx::library::prefs::kLegacyDirectoryConfigKey =
        ConfigKey{
                QStringLiteral("[Playlist]"),
                QStringLiteral("Directory")};

const QString muxxx::library::prefs::kConfigGroup =
        QStringLiteral("[Library]");

const ConfigKey muxxx::library::prefs::kRescanOnStartupConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("RescanOnStartup")};

const ConfigKey muxxx::library::prefs::kRepairDatabaseOnNextRestartConfigKey =
        ConfigKey{
                QStringLiteral("[TrackCollection]"),
                QStringLiteral("RepairDatabaseOnNextRestart")};

const ConfigKey muxxx::library::prefs::kShowScanSummaryConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("show_library_scan_summary")};

const ConfigKey muxxx::library::prefs::kKeyNotationConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("key_notation")};

const ConfigKey muxxx::library::prefs::kTrackDoubleClickActionConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("TrackLoadAction")};

const ConfigKey muxxx::library::prefs::kEditMetadataSelectedClickConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("EditMetadataSelectedClick")};

const ConfigKey muxxx::library::prefs::kHistoryMinTracksToKeepConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("history_min_tracks_to_keep")};

const ConfigKey muxxx::library::prefs::kHistoryTrackDuplicateDistanceConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("history_track_duplicate_distance")};

const ConfigKey muxxx::library::prefs::kSearchDebouncingTimeoutMillisConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("SearchDebouncingTimeoutMillis")};

const ConfigKey muxxx::library::prefs::kSearchBpmFuzzyRangeConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("search_bpm_fuzzy_range")};

const ConfigKey muxxx::library::prefs::kEnableSearchCompletionsConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("EnableSearchCompletions")};

const ConfigKey muxxx::library::prefs::kEnableSearchHistoryShortcutsConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("EnableSearchHistoryShortcuts")};

const ConfigKey muxxx::library::prefs::kBpmColumnPrecisionConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("BpmColumnPrecision")};

const ConfigKey muxxx::library::prefs::kApplyTrackColorConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("ApplyTrackColor")};

const ConfigKey muxxx::library::prefs::kApplyPlayedTrackColorConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("ApplyPlayedTrackColor")};

// The "Export" suffix in the key is kept for backward compatibility
const ConfigKey muxxx::library::prefs::kSyncTrackMetadataConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("SyncTrackMetadataExport")};

const ConfigKey muxxx::library::prefs::kResetMissingTagMetadataOnImportConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("ResetMissingTagMetadataOnImport")};

// The naming is unchanged for backward compatibility
const ConfigKey muxxx::library::prefs::kSyncSeratoMetadataConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("SeratoMetadataExport")};

const ConfigKey muxxx::library::prefs::kUseRelativePathOnExportConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("UseRelativePathOnExport")};

const ConfigKey muxxx::library::prefs::kCoverArtFetcherQualityConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("CoverArtFetcherQuality")};

const ConfigKey muxxx::library::prefs::kTagFetcherApplyTagsConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("TagFetcherApplyTags")};

const ConfigKey muxxx::library::prefs::kTagFetcherApplyCoverConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("TagFetcherApplyCover")};

const ConfigKey muxxx::library::prefs::kDateFormatConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("DateFormat")};

const ConfigKey muxxx::library::prefs::kSidebarHoverExpandDelayConfigKey =
        ConfigKey{
                muxxx::library::prefs::kConfigGroup,
                QStringLiteral("sidebar_hover_expand_delay")};
