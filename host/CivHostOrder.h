#pragma once

#include "CivHostMods.h"
#include "CivHostRuntime.h"

#include <string>
#include <vector>

// The player's choices for one plugin, as the Plugins screen sends them and the order file keeps them.
struct CivOrderEntry
{
	CivOrderEntry() : skip(false) {}

	std::string key;
	bool skip;
	std::vector<std::string> useBothWith;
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
// What to save: the order, then the saved entries it leaves out, so a plugin whose mod is off keeps its place and skip.
std::vector<CivOrderEntry> CivKeepUnlisted(const std::vector<CivOrderEntry>& order, const std::vector<CivOrderEntry>& saved);
std::string CivFormatOrder(const std::vector<CivOrderEntry>& order);
// Lines it does not recognise are ignored.
std::vector<CivOrderEntry> CivParseOrder(const std::string& text);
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
