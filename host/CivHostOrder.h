#pragma once

#include "CivHostMods.h"
#include "CivHostRuntime.h"

#include <string>
#include <vector>

struct CivOrderSetting
{
	std::string name;
	// On or off, digits, or a choice's name.
	std::string value;
};

// The player's choices for one plugin, as the Plugins screen sends them and the order file keeps them.
struct CivOrderEntry
{
	CivOrderEntry() : skip(false) {}

	std::string key;
	bool skip;
	std::vector<std::string> useBothWith;
	std::vector<CivOrderSetting> settings;
};

struct CivPlacedPlugin
{
	CivPlacedPlugin(const CivFoundPlugin& plugin, const CivOrderEntry& choice) : plugin(plugin), choice(choice) {}

	CivFoundPlugin plugin;
	CivOrderEntry choice;
};

// The found plugins in the wanted order; those the wanted order lacks follow, in the order they were found.
std::vector<CivPlacedPlugin> CivPlacePlugins(const std::vector<CivFoundPlugin>& found, const std::vector<CivOrderEntry>& wanted);
// The ones to load: neither skipped nor turned away by the mods' rules.
std::vector<CivPluginFile> CivPluginsToLoad(const std::vector<CivPlacedPlugin>& placed);
// What to save: the order, then the saved entries it leaves out, so a plugin whose mod is off keeps its place, skip and
// settings. An entry in the order also keeps the saved values of the settings it gives none for, such as those of a
// skipped plugin, whose settings the Plugins screen does not show.
std::vector<CivOrderEntry> CivKeepUnlisted(const std::vector<CivOrderEntry>& order, const std::vector<CivOrderEntry>& saved);
// The order without the values that a running plugin's settings would not use: a setting's starting value, so that a
// later version of the plugin can change a starting value that the player never changed, and a value that the setting
// cannot take. A value of a setting that the plugin does not list stays for another version of the plugin, and a plugin
// that does not run keeps every value.
std::vector<CivOrderEntry> CivWithoutStartingValues(const std::vector<CivOrderEntry>& order, const std::vector<CivPluginRecord>& plugins);
CivChosenSettings CivChosenFrom(const std::vector<CivPlacedPlugin>& placed);
// The running plugins in load order with their settings' values and use-both choices, as a save keeps them.
std::vector<CivOrderEntry> CivGameOrder(const std::vector<CivPluginRecord>& plugins, const CivKeyPairs& useBoth);
// A plugin installed after a game started is not part of that game, so every placed plugin that the game does not list
// is skipped.
std::vector<CivPlacedPlugin> CivSkipOutsideGame(const std::vector<CivPlacedPlugin>& placed, const std::vector<CivOrderEntry>& game);
// Named as their descriptions name them, or by plugin ID when no active mod has them.
std::vector<std::string> CivNotRunningInGame(const std::vector<CivOrderEntry>& game, const std::vector<CivPluginRecord>& plugins,
	const std::vector<CivPlacedPlugin>& placed);
std::vector<CivOrderEntry> CivChoicesOf(const std::vector<CivPlacedPlugin>& placed);
// The player's use-both choices stay, even those that the save lacks, which change nothing in this game.
std::vector<CivOrderEntry> CivOrderAfterLoad(const std::vector<CivPlacedPlugin>& placed, const std::vector<CivOrderEntry>& saved,
	const std::vector<CivPluginRecord>& plugins);
std::string CivPluginsChangedText(const std::vector<std::string>& ranBefore, const std::vector<std::string>& running);
// Saved games keep this text too, so a later version may add kinds of line but must still read every line that
// earlier versions wrote.
std::string CivFormatOrder(const std::vector<CivOrderEntry>& order);
// Lines it does not recognise are ignored.
std::vector<CivOrderEntry> CivParseOrder(const std::string& text);
// False when a saved game's text is not empty but gives no plugin, such as a list in a format that this version cannot
// read.
bool CivParseGameOrder(const std::string& text, std::vector<CivOrderEntry>* order);
// Each plugin with each one in its useBothWith.
CivKeyPairs CivUseBothPairs(const std::vector<CivPlacedPlugin>& placed);
// The "Plugin not loaded" notice's lines: each plugin that the player did not skip and the mods' rules turn away, named
// with its DLL's file name when its name differs.
std::vector<std::string> CivNotLoadedLines(const std::vector<CivPlacedPlugin>& placed);
// One row per placed plugin. Each one neither skipped nor turned away takes the loaded plugin row with its key. A row's
// useBothWith lists every plugin paired with it, whichever of the two holds the choice.
std::vector<CivPluginReportRow> CivOrderReportRows(const std::vector<CivPlacedPlugin>& placed,
	const std::vector<CivPluginReportRow>& loaded);
// A row with no key is Bazaar's own note, which the Plugins screen keeps at the top.
std::vector<CivPluginReportRow> CivWithNote(const char* warning, const std::vector<CivPluginReportRow>& rows);
