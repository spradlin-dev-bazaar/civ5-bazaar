#pragma once

#include "CivHostRuntime.h"

#include <string>
#include <vector>

struct CivModFile
{
	// Full for a mod in MODS, but relative to the game's folder for the game's own scenarios.
	std::string path;
	// The game loads the file into its own file system, where screens and scripts are found by name.
	bool imported;
};

struct CivActiveMod
{
	CivActiveMod() : version(0), affectsSavedGames(false) {}

	std::string id;
	int version;
	bool affectsSavedGames;
	std::vector<CivModFile> files;
};

// The rows must keep each mod's rows together, its files in the order the mod lists them. Only exactly "1" affects
// saved games, as on the game's own Mods screen.
void CivAddModRow(std::vector<CivActiveMod>* mods, const std::string& id, int version, const std::string& affectsSavedGames,
	const std::string& path, bool imported);

// The last file the mod lists with this name, in any case, among only the files the game loads into its file system,
// with Windows slashes; empty when there is none.
std::string CivModImportedFilePath(const CivActiveMod& mod, const std::string& fileName);

// A plugin that a switched-on mod holds, as Bazaar names it before running any of its code.
struct CivFoundPlugin
{
	explicit CivFoundPlugin(const CivPluginFile& file) : file(file) {}

	CivPluginFile file;
	// From its description, or the DLL's file name when Bazaar cannot read one.
	std::string name;
	std::string version;
	// Why Bazaar does not load it, or empty.
	std::string notLoaded;
	// The keys of the plugins its description says it depends on.
	std::vector<std::string> dependsOn;
	// Shown on its row on the Plugins screen, whether or not it loads.
	std::string note;
};

// Every DLL that a mod lists and that holds Bazaar's plugin API version, in the mods' order and each mod's order of its
// files. Bazaar refuses the plugins of a mod that does not affect saved games, in every game, because they would be
// missing from games loaded from a save.
std::vector<CivFoundPlugin> CivFindPlugins(const std::vector<CivActiveMod>& mods);
