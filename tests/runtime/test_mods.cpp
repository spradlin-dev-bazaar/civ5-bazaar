// Finding files and plugins among the mods the game has switched on, as the game's own mod database lists them.
#include "harness.h"
#include "CivHostMods.h"
#include "CivHostReport.h"

namespace
{
	CivActiveMod Mod(const char* id)
	{
		CivActiveMod mod;
		mod.id = id;
		mod.version = 1;
		mod.affectsSavedGames = true;
		return mod;
	}

	void Add(CivActiveMod* mod, const std::string& path, bool imported)
	{
		CivModFile file;
		file.path = path;
		file.imported = imported;
		mod->files.push_back(file);
	}
}

void TestActiveMods()
{
	CivActiveMod first = Mod("first");
	Add(&first, "C:\\MODS\\First (v 1)\\Plugin.dll", false);
	Add(&first, "C:\\MODS\\First (v 1)\\UI/Screen.lua", true);
	Add(&first, "C:\\MODS\\First (v 1)\\Older/same.lua", true);
	Add(&first, "C:\\MODS\\First (v 1)\\Newer/SAME.lua", true);
	Check(CivModImportedFilePath(first, "Plugin.dll").empty(), "a file the game does not import is left out of the imported ones");
	Check(CivModImportedFilePath(first, "screen.LUA") == "C:\\MODS\\First (v 1)\\UI\\Screen.lua",
		"an imported file is found by name in any case, and its path comes back with Windows slashes");
	Check(CivModImportedFilePath(first, "Same.lua") == "C:\\MODS\\First (v 1)\\Newer\\SAME.lua", "of two files with one name, the last listed is found");
	Check(CivModImportedFilePath(first, "Absent.lua").empty(), "a file the mod does not have is not found");

	std::vector<CivActiveMod> rows;
	CivAddModRow(&rows, "a", 1, "1", "C:\\MODS\\A\\One.dll", false);
	CivAddModRow(&rows, "a", 1, "1", "C:\\MODS\\A\\Two.lua", true);
	CivAddModRow(&rows, "a", 2, "true", "C:\\MODS\\A (v 2)\\One.dll", false);
	CivAddModRow(&rows, "b", 1, "", "", false);
	Check(rows.size() == 3 && rows[0].files.size() == 2 && rows[0].files[1].imported, "a mod's rows become one mod with all its files");
	Check(rows.size() == 3 && rows[1].version == 2, "another version of the same mod is a mod of its own");
	Check(rows.size() == 3 && rows[0].affectsSavedGames && !rows[1].affectsSavedGames && !rows[2].affectsSavedGames,
		"only the value 1 marks a mod as affecting saved games, as the game's own Mods screen reads it");
	Check(rows.size() == 3 && rows[2].files.empty(), "a row with no path adds no file");
}

void TestFindingPlugins()
{
	CivActiveMod own = Mod("{OWN}");
	Add(&own, OutFile("toy_basic.dll"), false);
	Add(&own, OutFile("toy_no_version.dll"), false);
	Add(&own, OutFile("toy_64bit.dll"), false);
	Add(&own, OutFile("toy_missing.dll"), false);
	Add(&own, OutFile("toy_basic.pdb"), false);
	Add(&own, OutFile("toy_bad_description.dll"), false);
	CivActiveMod unsaved = Mod("{UNSAVED}");
	unsaved.affectsSavedGames = false;
	Add(&unsaved, OutFile("toy_second.dll"), false);
	CivActiveMod other = Mod("{OTHER}");
	Add(&other, OutFile("toy_basic.dll"), false);
	std::vector<CivActiveMod> mods;
	mods.push_back(own);
	mods.push_back(unsaved);
	mods.push_back(other);
	ClearLog();
	const std::vector<CivFoundPlugin> found = CivFindPlugins(mods);

	Check(found.size() == 4, "only the DLLs that hold Bazaar's plugin API version are plugins");
	Check(LogHas(OutFile("toy_missing.dll").c_str()) && !LogHas(OutFile("toy_64bit.dll").c_str()),
		"a DLL that Windows cannot open is skipped and named in the log, and a 64-bit DLL is skipped without a word");
	if (found.size() != 4)
		return;
	Check(found[0].file.path == OutFile("toy_basic.dll") && found[0].file.modId == "{OWN}"
			&& found[0].file.key == CivPluginKey("{OWN}", "Toy Basic") && found[0].file.name == "Toy Basic" && found[0].version == "1.0"
			&& found[0].notLoaded.empty(),
		"a plugin is found with its mod's ID and is named by its description, before any of its code runs");
	Check(found[1].file.key == CivPluginKey("{OWN}", "toy_bad_description.dll") && found[1].file.name == "toy_bad_description.dll"
			&& found[1].notLoaded.empty(),
		"a plugin whose description Bazaar cannot read is named by its file, and is left for loading to refuse");
	Check(found[2].file.key == CivPluginKey("{UNSAVED}", "Toy Second") && found[2].notLoaded == CIV_REPORT_NOT_IN_SAVES,
		"a plugin whose mod does not affect saved games is not loaded, since a game loaded from a save would lack it");
	Check(found[3].file.key == CivPluginKey("{OTHER}", "Toy Basic"), "a DLL that two mods hold is a plugin of each");

	CivActiveMod depending = Mod("{OWN}");
	Add(&depending, OutFile("toy_depends.dll"), false);
	Add(&depending, OutFile("toy_depends_missing.dll"), false);
	const std::vector<CivFoundPlugin> dependents = CivFindPlugins(std::vector<CivActiveMod>(1, depending));
	Check(dependents.size() == 2 && dependents[0].dependsOn == std::vector<std::string>(1, CivPluginKey("{OWN}", "Toy Second"))
			&& dependents[1].dependsOn == std::vector<std::string>(1, CivPluginKey("{NOWHERE}", "Toy Ghost")),
		"a dependency is found by the key of the plugin it names, in the plugin's own mod when the record gives no mod ID");
}
