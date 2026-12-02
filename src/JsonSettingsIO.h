#pragma once

class InkOptimumSettings;
class InkOptimumState;
class WifiCredentialStore;
class RecentBooksStore;
class OpdsServerStore;

namespace JsonSettingsIO {

// InkOptimumSettings
bool saveSettings(const InkOptimumSettings& s, const char* path);
bool loadSettings(InkOptimumSettings& s, const char* json, bool* needsResave = nullptr);

// InkOptimumState
bool saveState(const InkOptimumState& s, const char* path);
bool loadState(InkOptimumState& s, const char* json);

// WifiCredentialStore
bool saveWifi(const WifiCredentialStore& store, const char* path);
bool loadWifi(WifiCredentialStore& store, const char* json, bool* needsResave = nullptr);

// RecentBooksStore
bool saveRecentBooks(const RecentBooksStore& store, const char* path);
bool loadRecentBooks(RecentBooksStore& store, const char* json);

// OpdsServerStore
bool saveOpds(const OpdsServerStore& store, const char* path);
bool loadOpds(OpdsServerStore& store, const char* json, bool* needsResave = nullptr);

}  // namespace JsonSettingsIO
