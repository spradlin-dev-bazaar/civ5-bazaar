#pragma once

#include "CivHostDescription.h"
#include "CivPluginApi.h"

#include <string>
#include <utility>
#include <vector>

enum CivPluginStatus
{
	CIV_PLUGIN_LOADED,
	CIV_PLUGIN_FILE_NOT_LOADED,
	CIV_PLUGIN_NO_ENTRY,
	CIV_PLUGIN_NO_API_VERSION,
	CIV_PLUGIN_ENTRY_DECLINED,
	CIV_PLUGIN_NEWER_API,
	CIV_PLUGIN_OLDER_API,
	CIV_PLUGIN_FAULTED_AT_LOAD,
	CIV_PLUGIN_DUPLICATE,
	CIV_PLUGIN_STILL_IN_MEMORY,
	CIV_PLUGIN_REPLACE_CONFLICT,
	CIV_PLUGIN_POSSIBLE_CONFLICT,
	CIV_PLUGIN_ID_TAKEN,
	CIV_PLUGIN_NO_DESCRIPTION,
	CIV_PLUGIN_BAD_DESCRIPTION,
	CIV_PLUGIN_DEPENDENCY_NOT_LOADED,
	CIV_PLUGIN_DECLARED_CONFLICT,
	CIV_PLUGIN_EVENT_TAKEN,
	CIV_PLUGIN_EVENT_RESERVED,
};

enum CivApiFit
{
	CIV_API_RUNS,
	CIV_API_NEWER_VERSION,
	CIV_API_LATER_RELEASE,
	CIV_API_OLDER_VERSION,
};

struct CivApiNumbers
{
	int major;
	int minor;
	int release;
};

// How the Plugins screen, the saved order and the "Use both anyway" choices name a plugin: its mod's ID and its plugin
// ID, joined by a tab, or the mod's ID and the DLL's file name when Bazaar cannot read a plugin ID from the file.
// Compared ignoring case.
std::string CivPluginKey(const std::string& modId, const std::string& plugin);

struct CivPluginFile
{
	// With no key, the mod's ID and the DLL's file name make it, as for a DLL whose plugin ID Bazaar cannot read. With no
	// name, the DLL's file name is the name.
	CivPluginFile(const std::string& path, const std::string& modId, const std::string& key = std::string(), const std::string& name = std::string());

	std::string path;
	std::string modId;
	std::string key;
	// The name messages use for it before it loads.
	std::string name;
};

// A value that the player chose, or that a save holds, for a plugin's setting: on or off, digits, or a choice's name.
struct CivChosenSetting
{
	std::string key;
	std::string name;
	std::string value;
};

typedef std::vector<CivChosenSetting> CivChosenSettings;

struct CivPluginSetting
{
	CivPluginSetting() : chosen(0), value(0) {}

	CivSettingInfo info;
	// The value chosen for this game, or the starting value.
	int chosen;
	// What GetSetting reads: the chosen value, or 0 when Bazaar switched the setting off.
	int value;
	// Why Bazaar switched this setting off for this game, or empty.
	std::string switchedOff;
};

struct CivPluginRecord
{
	CivPluginRecord()
		: builtApiMajor(0), builtApiMinor(0), builtApiRelease(0), status(CIV_PLUGIN_FILE_NOT_LOADED), quarantined(false), module(0), host(0),
		  serial(0), saveFn(0), loadFn(0)
	{
	}

	std::string path;
	std::string modId;
	std::string key;
	std::string pluginId;
	std::string name;
	std::string version;
	// From its description, each with its mod's ID filled in.
	std::vector<CivPluginRef> dependsOn;
	std::vector<CivPluginRef> declaredConflicts;
	std::vector<std::string> events;
	std::vector<CivPluginSetting> settings;
	int builtApiMajor;
	int builtApiMinor;
	int builtApiRelease;
	CivPluginStatus status;
	bool quarantined;
	std::vector<std::string> problems;
	// Shown on the Plugins screen after the problems, but never announced in the game.
	std::vector<std::string> notes;
	// Keys of plugins higher in the list where one of the two replaces a function that runs a hand-placed hook the
	// other uses.
	std::vector<std::string> conflictsWith;
	void* module;
	CivHostInfo* host;
	// Never reused, so a Lua function a plugin pushed before an unload or reload can tell its plugin is gone.
	unsigned int serial;
	CivSaveDataFn saveFn;
	CivLoadDataFn loadFn;
};

struct CivPluginReportRow
{
	CivPluginReportRow() : failed(false), skipped(false) {}

	std::string key;
	// The DLL's file name, by which the in-game checker finds the row.
	std::string file;
	std::string name;
	std::string version;
	std::string status;
	std::string problems;
	// The Plugins screen shows a failed row in red; other rows' problems are warnings.
	bool failed;
	bool skipped;
	std::vector<std::string> conflictsWith;
	// The plugins the player chose to use this one with despite a possible conflict.
	std::vector<std::string> useBothWith;
	std::vector<CivPluginSetting> settings;
};

enum CivPluginListResult
{
	CIV_PLUGINS_UNCHANGED,
	CIV_PLUGINS_CHANGED,
	CIV_PLUGINS_BUSY,
};

// Two plugin keys, in either order.
typedef std::pair<std::string, std::string> CivKeyPair;
typedef std::vector<CivKeyPair> CivKeyPairs;

typedef void (*CivHostLogSink)(const char* line);

void CivHostSetLogSink(CivHostLogSink sink);

// Adds plugins without unloading any; CivHostSetPlugins is the way to change the list. Both take the list sorted so that
// each plugin comes after the plugins it depends on, as CivSortByDependencies sorts it. A setting that chosen gives no
// value it can take, such as a number out of its range, gets its starting value.
void CivHostLoadPlugins(const std::vector<CivPluginFile>& files, const CivChosenSettings& chosen = CivChosenSettings());
// Replaces the loaded plugins with these, unless they are the ones already listed with the same useBoth and chosen. BUSY
// changes nothing. A pair in useBoth loads despite a possible conflict between the two.
CivPluginListResult CivHostSetPlugins(const std::vector<CivPluginFile>& files, const CivKeyPairs& useBoth = CivKeyPairs(),
	const CivChosenSettings& chosen = CivChosenSettings());
// False, with nothing changed, when called while a plugin is running.
bool CivHostUnloadPlugins();
const std::vector<CivPluginRecord>& CivHostPlugins();
void CivHostLogLine(const char* line);
// Every version may change what plugins use, so a plugin runs only on its own version, from the release it was built
// for on.
CivApiFit CivApiFitOf(const CivApiNumbers& host, const CivApiNumbers& built);
// The refusal of a second plugin with the same key, the lookup of saved data and the finding of published values all
// use this, or data would mix.
bool CivSameSaveKey(const std::string& modIdA, const std::string& pluginIdA, const std::string& modIdB, const std::string& pluginIdB);
bool CivSameSaveKey(const CivPluginRecord& plugin, const std::string& modId, const std::string& pluginId);
// Turns off every running plugin that depends on this one, directly or through others, when this one stops working.
void CivHostTurnOffDependents(int plugin);
// What the Plugins screen shows for each plugin record, in load order; problems are separated by "\n".
std::vector<CivPluginReportRow> CivHostReportRows();

// For the host's other files, which share the plugin list and the log.
CivPluginRecord& CivHostRecord(int plugin);
// Not turned off and its DLL still loaded, so it stays true for a plugin being turned away until Bazaar unloads it.
bool CivHostAlive(int plugin);
// Loaded, and not turned off since.
bool CivHostRunning(const CivPluginRecord& rec);
// Loaded and not turned away since, even if turned off later after a crash.
bool CivHostLoaded(int plugin);
// Skips a text that texts already holds.
void CivHostAddAndLog(CivPluginRecord& rec, std::vector<std::string>& texts, const std::string& text);
const char* CivHostPluginName(int plugin);
void CivHostLog(const char* format, ...);
std::string CivHostFormat(const char* format, ...);
