// The Plugins screen's host logic, which needs no plugins: the player's order, Bazaar's notes and notices, the Advanced
// Setup screen it replaced, and whether another mod's Advanced Setup comes first.
#include "harness.h"
#include "CivHostNotices.h"
#include "CivHostOrder.h"
#include "CivHostPath.h"
#include "CivHostReport.h"
#include "CivHostSetup.h"
#include "CivHostText.h"

#include <stdio.h>

namespace
{
	std::string Key(const char* plugin)
	{
		return CivPluginKey("{MOD}", plugin);
	}

	CivOrderEntry Entry(const char* plugin, bool skip)
	{
		CivOrderEntry entry;
		entry.key = Key(plugin);
		entry.skip = skip;
		return entry;
	}

	CivOrderSetting Chosen(const char* name, const char* value)
	{
		const CivOrderSetting setting = {name, value};
		return setting;
	}

	CivFoundPlugin Found(const char* plugin, const char* name)
	{
		CivFoundPlugin found(CivPluginFile(std::string("C:\\MODS\\Mod\\") + plugin + ".dll", "{MOD}", Key(plugin)));
		found.file.name = name;
		return found;
	}

	void WriteText(const std::string& path, const std::string& text)
	{
		for (size_t slash = path.find('\\', 3); slash != std::string::npos; slash = path.find('\\', slash + 1))
			CreateDirectoryW(CivWide(path.substr(0, slash)).c_str(), 0);
		SetFileAttributesW(CivWide(path).c_str(), FILE_ATTRIBUTE_NORMAL);
		FILE* f = 0;
		if (_wfopen_s(&f, CivWide(path).c_str(), L"wb") == 0 && f)
		{
			fwrite(text.data(), 1, text.size(), f);
			fclose(f);
		}
	}

	std::string ReadText(const std::string& path)
	{
		std::string text;
		CivReadFile(path, &text);
		return text;
	}

	void RemoveTree(const std::string& folder)
	{
		WIN32_FIND_DATAW found;
		HANDLE search = FindFirstFileW(CivWide(folder + "\\*").c_str(), &found);
		if (search != INVALID_HANDLE_VALUE)
		{
			do
			{
				const std::string path = folder + "\\" + CivUtf8(found.cFileName);
				if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
					DeleteFileW(CivWide(path).c_str());
				else if (wcscmp(found.cFileName, L".") != 0 && wcscmp(found.cFileName, L"..") != 0)
					RemoveTree(path);
			} while (FindNextFileW(search, &found));
			FindClose(search);
		}
		RemoveDirectoryW(CivWide(folder).c_str());
	}

	std::string Folder(const char* folder)
	{
		return std::string("      <Directory>") + folder + "</Directory>\r\n";
	}

	std::string Listed(const char* file)
	{
		return std::string("      <File>") + file + "</File>\r\n";
	}

	// One UI skin of a DLC pack, with its folders listed under kind: Skin or GameplaySkin.
	std::string Skin(const char* set, const char* platform, const char* kind, const std::string& folders)
	{
		return std::string("  <UISkin name=\"Primary\" set=\"") + set + "\" platform=\"" + platform + "\">\r\n    <" + kind + ">\r\n" + folders
			+ "    </" + kind + ">\r\n  </UISkin>\r\n";
	}

	enum PackText
	{
		kPlain,
		kUtf8Mark,
		kUtf16
	};

	// The name is written as given, so it can hold bytes that are not UTF-8. Every form declares UTF-8, as packs do.
	void WritePack(const std::string& path, int priority, const std::string& skins, const std::string& name = "A pack", PackText form = kPlain)
	{
		char number[16];
		_snprintf_s(number, sizeof(number), _TRUNCATE, "%d", priority);
		const std::string text = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n<Civ5Package>\r\n  <Priority>" + std::string(number)
			+ "</Priority>\r\n  <Name>\r\n    <Value language=\"en_US\">" + name + "</Value>\r\n  </Name>\r\n" + skins + "</Civ5Package>\r\n";
		const std::wstring wide = CivWide(text);
		if (form == kUtf16)
			WriteText(path, "\xFF\xFE" + std::string((const char*)wide.data(), wide.size() * sizeof(wchar_t)));
		else
			WriteText(path, (form == kUtf8Mark ? "\xEF\xBB\xBF" : "") + text);
	}

	CivActiveMod Mod(const char* id, int version)
	{
		CivActiveMod mod;
		mod.id = id;
		mod.version = version;
		return mod;
	}

	CivModFile File(const std::string& path, bool imported)
	{
		CivModFile file;
		file.path = path;
		file.imported = imported;
		return file;
	}

	void TestPlacePlugins()
	{
		std::vector<CivFoundPlugin> found;
		found.push_back(Found("a", "Toy A"));
		found.push_back(Found("b", "Toy B"));
		found.push_back(Found("c", "Toy C"));
		found.push_back(Found("a", "Toy A Copy"));
		std::vector<CivOrderEntry> saved;
		saved.push_back(Entry("c", true));
		saved.push_back(Entry("gone", false));
		saved.push_back(Entry("A", false));
		const std::vector<CivPlacedPlugin> placed = CivPlacePlugins(found, saved);
		Check(placed.size() == 4, "every found plugin is placed once, and a saved one no longer found is not");
		if (placed.size() != 4)
			return;
		Check(placed[0].plugin.file.name == "Toy C" && placed[1].plugin.file.name == "Toy A" && placed[2].plugin.file.name == "Toy B",
			"saved plugins come first in the saved order, matched in any case, then the rest in the order they were found");
		Check(placed[0].choice.skip, "a saved skip is kept");
		Check(!placed[1].choice.skip && placed[1].choice.key == Key("a"),
			"a saved plugin that was not skipped stays unskipped, and takes the found plugin's key");
		Check(!placed[2].choice.skip, "a plugin new to the order is not skipped");
		Check(placed[3].plugin.file.name == "Toy A Copy", "a second plugin with the same key stays in the order, so loading can refuse it");

		found[1].notLoaded = CIV_REPORT_NOT_IN_SAVES;
		const std::vector<CivPluginFile> loading = CivPluginsToLoad(CivPlacePlugins(found, saved));
		Check(loading.size() == 2 && loading[0].key == Key("a") && loading[1].key == Key("a"),
			"only the plugins neither skipped nor turned away by the mods' rules are loaded, in their order");
	}

	void TestOrderText()
	{
		std::vector<CivOrderEntry> order;
		order.push_back(Entry("c", true));
		order.push_back(Entry("My Plugin", false));
		order.push_back(Entry("toy.dll", false));
		Check(CivFormatOrder(order).find("skip\t{MOD}\tc\r\n") == 0,
			"a saved line holds the mod's ID and the plugin ID in fields of their own");
		const std::vector<CivOrderEntry> parsed = CivParseOrder(CivFormatOrder(order));
		Check(parsed.size() == 3 && parsed[0].skip && parsed[0].key == Key("c") && !parsed[1].skip && parsed[1].key == Key("My Plugin")
				&& parsed[2].key == Key("toy.dll"),
			"a saved order reads back in the same order, with the same keys and skips");

		const std::vector<CivOrderEntry> messy = CivParseOrder("junk\nskip\t{MOD}\tx\nload\t{MOD}\t\nload\t{MOD}\nload\t{MOD}\ty\r\n");
		Check(messy.size() == 2 && messy[0].skip && messy[0].key == Key("x"), "lines it does not recognise are ignored");
		Check(messy.size() == 2 && messy[1].key == Key("y"), "a Windows line end is not read as part of the plugin ID");
		const std::vector<CivOrderEntry> marked = CivParseOrder("\xEF\xBB\xBFskip\t{MOD}\tx\n");
		Check(marked.size() == 1 && marked[0].skip, "a byte-order mark an editor added does not hide the first line");

		std::vector<CivOrderEntry> game;
		Check(CivParseGameOrder("", &game) && game.empty(), "a saved game that ran no plugins reads as an empty list");
		Check(CivParseGameOrder(CivFormatOrder(order), &game) && game.size() == 3, "a saved game's list of plugins reads back");
		Check(!CivParseGameOrder("plugin\t{MOD}\tc\r\n", &game),
			"a saved game's list that gives no plugin that this version can read is refused, so the plugins stay as they were");

		std::vector<CivOrderEntry> applied;
		applied.push_back(Entry("a", false));
		applied.push_back(Entry("b", false));
		std::vector<CivOrderEntry> before;
		before.push_back(Entry("off", true));
		before.push_back(Entry("A", true));
		const std::vector<CivOrderEntry> kept = CivKeepUnlisted(applied, before);
		Check(kept.size() == 3 && kept[2].key == Key("off"), "saving keeps a plugin whose mod is off, after the plugins listed now");
		Check(kept.size() == 3 && kept[2].skip, "a plugin whose mod is off keeps its skip when the order is saved");
		Check(kept.size() == 3 && kept[0].key == Key("a") && !kept[0].skip, "an older saved choice does not override the order being saved");
	}

	void TestOrderRows()
	{
		std::vector<CivFoundPlugin> found;
		found.push_back(Found("first", "Toy First"));
		found.push_back(Found("skipped", "Toy Skipped"));
		found.push_back(Found("unsaved", "Toy Unsaved"));
		found.push_back(Found("last", "Toy Last"));
		found.push_back(Found("ghost", "Toy Ghost"));
		found[1].notLoaded = CIV_REPORT_NOT_IN_SAVES;
		found[2].notLoaded = CIV_REPORT_NOT_IN_SAVES;
		found[2].version = "2.0";
		std::vector<CivPluginReportRow> loaded(2);
		loaded[0].key = Key("last");
		loaded[0].status = CIV_REPORT_LOADED;
		loaded[1].key = Key("FIRST");
		loaded[1].status = CIV_REPORT_LOADED;
		const std::vector<CivPluginReportRow> rows = CivOrderReportRows(CivPlacePlugins(found, std::vector<CivOrderEntry>(1, Entry("skipped", true))),
			loaded);
		Check(rows.size() == 5, "the Plugins screen gets one row per plugin in the order");
		if (rows.size() != 5)
			return;
		Check(rows[0].name == "Toy Skipped" && rows[1].status == CIV_REPORT_LOADED && rows[3].status == CIV_REPORT_LOADED,
			"each loaded plugin's row is matched by its key, in any case, and keeps its place among skipped ones and ones not loaded");
		Check(rows[0].skipped && !rows[0].failed && rows[0].status == CIV_REPORT_SKIPPED && rows[0].problems.empty(),
			"a skipped plugin is listed as Skipped, not as a failure, even with a reason not to load it");
		Check(rows[2].failed && rows[2].status == CIV_REPORT_NOT_LOADED && rows[2].problems == CIV_REPORT_NOT_IN_SAVES,
			"a plugin that the mods' rules turn away is listed in its place as Not loaded, with the reason");
		Check(rows[2].name == "Toy Unsaved" && rows[2].version == "2.0", "a plugin that is not loaded is listed by its description's name and version");
		Check(rows[4].failed && rows[4].status == CIV_REPORT_NOT_LOADED, "a plugin with no loaded row is listed as Not loaded, not as blank");
		Check(rows[1].key == Key("first") && rows[1].file == "first.dll",
			"each row carries the plugin's key, which the screen sends back, and its DLL's file name, which the in-game checker reads");

		found.push_back(Found("bare", "BARE.dll"));
		found[5].notLoaded = CIV_REPORT_NOT_IN_SAVES;
		const std::vector<std::string> lines = CivNotLoadedLines(CivPlacePlugins(found, std::vector<CivOrderEntry>(1, Entry("skipped", true))));
		Check(lines.size() == 2 && lines[0] == std::string("Toy Unsaved (unsaved.dll): ") + CIV_REPORT_NOT_IN_SAVES,
			"the notice names a plugin that the mods' rules turn away by its name and its DLL, and leaves out a skipped one");
		Check(lines.size() == 2 && lines[1] == std::string("bare.dll: ") + CIV_REPORT_NOT_IN_SAVES,
			"the notice names a plugin whose name is its DLL's file name only once");
	}

	void TestUseBoth()
	{
		std::vector<CivOrderEntry> order;
		order.push_back(Entry("a", false));
		order.push_back(Entry("b", false));
		order[1].useBothWith.push_back(Key("a"));
		order[1].useBothWith.push_back(CivPluginKey("{OTHER}", "c"));
		const std::vector<CivOrderEntry> parsed = CivParseOrder(CivFormatOrder(order));
		Check(parsed.size() == 2 && parsed[0].useBothWith.empty(), "a plugin with no Use both anyway choice reads back with none");
		Check(parsed.size() == 2 && parsed[1].useBothWith == order[1].useBothWith,
			"a plugin's Use both anyway choices read back, each with its mod's ID");
		const std::vector<CivOrderEntry> gap = CivParseOrder("load\t{MOD}\tx\t{MOD}\t\t{MOD}\ty\n");
		Check(gap.size() == 1 && gap[0].useBothWith == std::vector<std::string>(1, Key("y")), "an empty choice in a saved line is ignored");

		std::vector<CivFoundPlugin> found;
		found.push_back(Found("a", "Toy A"));
		found.push_back(Found("b", "Toy B"));
		const std::vector<CivPlacedPlugin> placed = CivPlacePlugins(found, order);
		const CivKeyPairs pairs = CivUseBothPairs(placed);
		Check(pairs.size() == 2 && pairs[0] == CivKeyPair(Key("b"), Key("a")) && pairs[1] == CivKeyPair(Key("b"), CivPluginKey("{OTHER}", "c")),
			"each choice pairs the plugin with the one it is used with");
		const std::vector<CivPluginReportRow> rows = CivOrderReportRows(placed, std::vector<CivPluginReportRow>());
		Check(rows.size() == 2 && rows[1].useBothWith == order[1].useBothWith, "the Plugins screen gets each plugin's choices");
		Check(rows.size() == 2 && rows[0].useBothWith == std::vector<std::string>(1, Key("b")),
			"a choice saved on one plugin's line also shows on the other plugin's row");
		std::vector<CivOrderEntry> bothLines = order;
		bothLines[0].useBothWith.push_back(Key("B"));
		const std::vector<CivPluginReportRow> bothRows = CivOrderReportRows(CivPlacePlugins(found, bothLines), std::vector<CivPluginReportRow>());
		Check(bothRows.size() == 2 && bothRows[0].useBothWith.size() == 1 && bothRows[1].useBothWith.size() == 2,
			"a choice saved on both plugins' lines is listed once on each row");
		const std::vector<CivOrderEntry> kept = CivKeepUnlisted(std::vector<CivOrderEntry>(1, order[0]), order);
		Check(kept.size() == 2 && kept[1].useBothWith == order[1].useBothWith, "a plugin whose mod is off keeps its choices when the order is saved");
	}

	CivPluginSetting NumberSetting(const char* name, int defaultValue)
	{
		CivPluginSetting setting;
		setting.info.name = name;
		setting.info.kind = CIV_SETTING_KIND_NUMBER;
		setting.info.defaultValue = defaultValue;
		setting.info.minValue = 0;
		setting.info.maxValue = 100;
		return setting;
	}

	CivPluginSetting OnOffSetting(const char* name, bool on)
	{
		CivPluginSetting setting;
		setting.info.name = name;
		setting.info.defaultValue = on ? 1 : 0;
		return setting;
	}

	CivPluginSetting ChoiceSetting(const char* name, const char* first, const char* second)
	{
		CivPluginSetting setting;
		setting.info.name = name;
		setting.info.kind = CIV_SETTING_KIND_CHOICE;
		const CivSettingChoice choices[] = {{first, first}, {second, second}};
		setting.info.choices.assign(choices, choices + 2);
		setting.info.maxValue = 2;
		return setting;
	}

	void TestOrderSettings()
	{
		std::vector<CivOrderEntry> order;
		order.push_back(Entry("a", false));
		order[0].settings.push_back(Chosen("SPEED", "30"));
		order[0].settings.push_back(Chosen("MODE", "fast"));
		order.push_back(Entry("b", true));
		const std::string text = CivFormatOrder(order);
		Check(text.find("load\t{MOD}\ta\r\nsetting\t{MOD}\ta\tSPEED\t30\r\nsetting\t{MOD}\ta\tMODE\tfast\r\nskip\t{MOD}\tb\r\n") == 0,
			"each chosen setting is saved on a line of its own after its plugin's line, with the plugin's mod ID and plugin ID");
		const std::vector<CivOrderEntry> parsed = CivParseOrder(text);
		Check(parsed.size() == 2 && parsed[0].settings.size() == 2 && parsed[0].settings[0].name == "SPEED" && parsed[0].settings[0].value == "30"
				&& parsed[0].settings[1].name == "MODE" && parsed[0].settings[1].value == "fast" && parsed[1].settings.empty(),
			"saved settings read back on their plugin, in the same order, and add no plugin to the order");

		const std::vector<CivOrderEntry> messy = CivParseOrder("setting\t{MOD}\tA\tEARLY\ton\nload\t{MOD}\ta\nsetting\t{MOD}\ta\tSPEED\t1\n"
															   "setting\t{MOD}\ta\tSPEED\t2\nsetting\t{MOD}\ta\tSHORT\nsetting\t{MOD}\ta\t\ton\n"
															   "setting\t{MOD}\tghost\tSPEED\t3\nsetting\t{MOD}\ta\tEMPTY\t\r\n");
		Check(messy.size() == 1, "a setting line for a plugin the order does not list adds no plugin");
		if (messy.size() != 1)
			return;
		const std::vector<CivOrderSetting>& read = messy[0].settings;
		Check(read.size() == 3 && read[0].name == "EARLY" && read[0].value == "on",
			"a setting line before its plugin's line still counts, matched by the plugin ID in any case");
		Check(read.size() == 3 && read[1].name == "SPEED" && read[1].value == "2", "when a setting is saved twice, the later line counts");
		Check(read.size() == 3 && read[2].name == "EMPTY" && read[2].value.empty(),
			"a line with too few fields or no setting name is ignored, and an empty value is read as one, without the Windows line end");

		std::vector<CivOrderEntry> saved;
		saved.push_back(Entry("a", false));
		saved[0].settings.push_back(Chosen("SPEED", "10"));
		saved[0].settings.push_back(Chosen("MODE", "slow"));
		saved.push_back(Entry("off", false));
		saved[1].settings.push_back(Chosen("SPEED", "40"));
		std::vector<CivOrderEntry> applied;
		applied.push_back(Entry("A", false));
		applied[0].settings.push_back(Chosen("SPEED", "20"));
		const std::vector<CivOrderEntry> kept = CivKeepUnlisted(applied, saved);
		Check(kept.size() == 2 && kept[0].settings.size() == 2 && kept[0].settings[0].value == "20" && kept[0].settings[1].name == "MODE"
				&& kept[0].settings[1].value == "slow",
			"saving keeps the chosen value of a setting and the older saved value of a setting not chosen now, such as one of a skipped plugin");
		Check(kept.size() == 2 && kept[1].settings.size() == 1 && kept[1].settings[0].value == "40",
			"a plugin whose mod is off keeps its settings when the order is saved");

		std::vector<CivPluginRecord> plugins(2);
		plugins[0].key = Key("a");
		plugins[0].status = CIV_PLUGIN_LOADED;
		plugins[0].settings.push_back(NumberSetting("SPEED", 20));
		plugins[0].settings.push_back(NumberSetting("LIMIT", 5));
		plugins[0].settings.push_back(OnOffSetting("FAST", true));
		plugins[0].settings.push_back(OnOffSetting("SLOW", false));
		plugins[0].settings.push_back(ChoiceSetting("STYLE", "CALM", "BOLD"));
		plugins[0].settings.push_back(NumberSetting("COUNT", 1));
		plugins[1].key = Key("off");
		plugins[1].settings.push_back(NumberSetting("SPEED", 40));
		std::vector<CivOrderEntry> chosen = kept;
		chosen[0].settings.push_back(Chosen("LIMIT", "500"));
		chosen[0].settings.push_back(Chosen("FAST", "off"));
		chosen[0].settings.push_back(Chosen("SLOW", "off"));
		chosen[0].settings.push_back(Chosen("STYLE", "BOLD"));
		chosen[0].settings.push_back(Chosen("COUNT", "7"));
		const std::vector<CivOrderEntry> trimmed = CivWithoutStartingValues(chosen, plugins);
		const std::vector<CivOrderSetting>& left = trimmed[0].settings;
		Check(trimmed.size() == 2 && left.size() == 4 && left[1].name == "FAST" && left[2].name == "STYLE" && left[3].name == "COUNT",
			"for a running plugin, the order keeps the values that differ from their settings' starting values, for on-or-off, number and "
			"choice settings, and drops a value that the setting cannot take");
		Check(trimmed.size() == 2 && left.size() == 4 && left[0].name == "MODE" && left[0].value == "slow",
			"a value of a setting that the running plugin does not list stays, for another version of the plugin that lists it");
		Check(trimmed.size() == 2 && trimmed[1].settings.size() == 1 && trimmed[1].settings[0].value == "40",
			"a plugin that does not run keeps every saved value, even one that is its setting's starting value");

		std::vector<CivFoundPlugin> found;
		found.push_back(Found("a", "Toy A"));
		found.push_back(Found("b", "Toy B"));
		const CivChosenSettings forGame = CivChosenFrom(CivPlacePlugins(found, kept));
		Check(forGame.size() == 2 && forGame[0].key == Key("a") && forGame[0].name == "SPEED" && forGame[0].value == "20" && forGame[1].name == "MODE",
			"the placed plugins' chosen settings go to the game with each plugin's key");
	}

	void TestGameOrder()
	{
		std::vector<CivPluginRecord> plugins(3);
		plugins[0].key = Key("a");
		plugins[0].status = CIV_PLUGIN_LOADED;
		plugins[0].settings.push_back(NumberSetting("SPEED", 20));
		plugins[0].settings.push_back(OnOffSetting("FAST", true));
		plugins[0].settings.push_back(ChoiceSetting("STYLE", "CALM", "BOLD"));
		plugins[0].settings[0].value = 35;
		plugins[0].settings[1].value = 0;
		plugins[0].settings[2].value = 1;
		plugins[1].key = Key("declined");
		plugins[1].status = CIV_PLUGIN_ENTRY_DECLINED;
		plugins[2].key = Key("b");
		plugins[2].status = CIV_PLUGIN_LOADED;
		CivKeyPairs useBoth;
		useBoth.push_back(CivKeyPair(Key("a"), Key("b")));
		useBoth.push_back(CivKeyPair(Key("b"), Key("declined")));
		const std::vector<CivOrderEntry> game = CivGameOrder(plugins, useBoth);
		Check(game.size() == 2 && game[0].key == Key("a") && game[1].key == Key("b") && !game[0].skip && !game[1].skip,
			"a save keeps the running plugins in load order, and no plugin that does not run");
		if (game.size() != 2)
			return;
		const std::vector<CivOrderSetting>& values = game[0].settings;
		Check(values.size() == 3 && values[0].value == "35" && values[1].value == "off" && values[2].value == "BOLD" && game[1].settings.empty(),
			"a save keeps every setting of a running plugin with its value in the game: on or off, digits, or a choice's name");
		Check(game[0].useBothWith == std::vector<std::string>(1, Key("b")) && game[1].useBothWith.empty(),
			"a save keeps the choice to use two running plugins together, and drops one with a plugin that does not run");
		Check(CivFormatOrder(CivParseOrder(CivFormatOrder(game))) == CivFormatOrder(game), "the game's plugins read back from a save as they were written");

		std::vector<CivOrderEntry> player;
		player.push_back(Entry("b", true));
		player.push_back(Entry("gone", false));
		std::vector<CivFoundPlugin> found;
		found.push_back(Found("new", "Toy New"));
		found.push_back(Found("b", "Toy B"));
		found.push_back(Found("a", "Toy A"));
		const std::vector<CivPlacedPlugin> placed = CivSkipOutsideGame(CivPlacePlugins(found, CivKeepUnlisted(game, player)), game);
		Check(placed.size() == 3 && placed[0].choice.key == Key("a") && placed[1].choice.key == Key("b") && placed[2].choice.key == Key("new"),
			"loading a save places its plugins in the save's order, before the plugins it does not list");
		Check(placed.size() == 3 && !placed[0].choice.skip && !placed[1].choice.skip && placed[2].choice.skip,
			"loading a save loads its plugins, even one that the player skipped since, and skips a plugin installed since");
		Check(placed.size() == 3 && CivChoicesOf(placed).size() == 3 && CivChoicesOf(placed)[0].settings.size() == 3 && CivChoicesOf(placed)[2].skip,
			"the choices of the placed plugins carry the save's settings and the skips");

		std::vector<CivOrderEntry> saved;
		saved.push_back(Entry("b", false));
		saved[0].useBothWith.push_back(Key("new"));
		saved.push_back(Entry("gone", false));
		saved[1].settings.push_back(Chosen("SPEED", "9"));
		const std::vector<CivOrderEntry> after = CivOrderAfterLoad(placed, saved, plugins);
		Check(after.size() == 4 && after[0].key == Key("a") && after[0].settings.size() == 3 && after[2].key == Key("new") && after[2].skip
				&& after[3].key == Key("gone") && after[3].settings.size() == 1,
			"after a load, the order holds the save's plugins with the save's values, then the plugins the save "
			"does not list, skipped, and keeps a plugin whose mod is off with its values");
		Check(after.size() == 4 && after[1].useBothWith.size() == 1 && after[1].useBothWith[0] == Key("new"),
			"after a load, the order keeps the player's choice to use a plugin of the save together with one the save does not list");

		std::vector<std::string> before;
		before.push_back("Toy A");
		before.push_back("Toy C");
		std::vector<std::string> now;
		now.push_back("Toy A");
		now.push_back("Toy B");
		const std::string changed = CivPluginsChangedText(before, now);
		Check(changed.find("This game uses Toy A and Toy B. Toy C is skipped now.") != std::string::npos
				&& CivPluginsChangedText(now, std::vector<std::string>()).find("This game uses no plugins. Toy A and Toy B are skipped now.") != std::string::npos,
			"the notice after a load names the plugins that the game uses and those that ran before and are skipped now");

		Check(CivNotRunningInGame(game, plugins, placed).empty(), "no plugin is named when every plugin of the game runs");
		std::vector<CivOrderEntry> lacking = game;
		lacking.push_back(Entry("declined", false));
		lacking.push_back(Entry("gone", false));
		found.push_back(Found("declined", "Toy Declined"));
		const std::vector<std::string> missing = CivNotRunningInGame(lacking, plugins, CivPlacePlugins(found, lacking));
		Check(missing.size() == 2 && missing[0] == "Toy Declined" && missing[1] == "gone",
			"the game's plugins that do not run are named as their descriptions name them, or by plugin ID when no active mod has them");
	}

	void TestNameList()
	{
		std::vector<std::string> names;
		const std::string none = CivNameList(names);
		names.push_back("A");
		const std::string one = CivNameList(names);
		names.push_back("B");
		const std::string two = CivNameList(names);
		names.push_back("C");
		Check(none.empty() && one == "A" && two == "A and B" && CivNameList(names) == "A, B and C", "names are joined as in a sentence");
	}

	void TestNotes()
	{
		const std::vector<CivPluginReportRow> plugins(1);
		const std::vector<CivPluginReportRow> rows = CivWithNote("outer", CivWithNote("inner", plugins));
		Check(rows.size() == 3 && rows[0].problems == "outer" && rows[1].problems == "inner" && rows[0].key.empty(),
			"Bazaar's notes come before the plugins, the last one added first");
		Check(CivWithNote(NULL, plugins).size() == 1, "no warning adds no note");

		CivTakeNotices();
		CivQueueNotice("Plugin not loaded", "a.dll: old");
		CivQueueNotice("Plugin disabled", "b.dll crashed");
		CivQueueNotice("Plugin not loaded", "c.dll: old");
		CivReplaceNotices("Plugin not loaded", std::vector<std::string>(1, "a.dll: new"));
		Check(CivNoticesWaiting(), "queued notices wait for a game");
		const std::vector<CivNotice> taken = CivTakeNotices();
		Check(taken.size() == 2 && taken[0].message == "b.dll crashed" && taken[1].message == "a.dll: new",
			"new notices of one kind replace the waiting ones of that kind and leave the others");
		Check(!CivNoticesWaiting(), "taking the notices empties the queue");

		CivQueueReturnPopup("Toy B stopped working, so you will now be returned to the main menu.", "Toy B stopped working.");
		CivReplaceNotices("Plugin not loaded", std::vector<std::string>());
		const std::vector<CivNotice> popups = CivTakeNotices();
		Check(popups.size() == 1 && popups[0].message == "Toy B stopped working, so you will now be returned to the main menu."
				&& popups[0].fallback == "Toy B stopped working.",
			"a pop-up waits with the notices, with its text for the game's own pop-up, and replacing notices leaves it");
		CivQueueReturnPopup("Toy C stopped working, so you will now be returned to the main menu.", "Toy C stopped working.");
		CivQueueNotice("Plugin problem", "kept");
		CivDropReturnPopups();
		const std::vector<CivNotice> afterDrop = CivTakeNotices();
		Check(afterDrop.size() == 1 && afterDrop[0].message == "kept", "the main menu drops waiting pop-ups and keeps the notices");

		std::vector<std::string> both;
		both.push_back("a.dll: x");
		both.push_back("b.dll: y");
		const std::vector<std::string> swapped(both.rbegin(), both.rend());
		CivForgetNamedNotices();
		Check(CivReplaceNoticesOnce("Plugin not loaded", both) && CivTakeNotices().size() == 2, "plugins not loaded are named");
		Check(!CivReplaceNoticesOnce("Plugin not loaded", swapped) && !CivNoticesWaiting(),
			"plugins still not loaded are not named again, in whatever order they come");
		Check(CivReplaceNoticesOnce("Plugin not loaded", std::vector<std::string>(1, "a.dll: z")) && CivNoticesWaiting(),
			"a plugin not loaded for another reason is named again");
		Check(CivReplaceNoticesOnce("Plugin not loaded", std::vector<std::string>()) && !CivNoticesWaiting(),
			"a waiting notice goes once its plugin loads");
		CivReplaceNoticesOnce("Plugin not loaded", both);
		CivTakeNotices();
		CivForgetNamedNotices();
		Check(CivReplaceNoticesOnce("Plugin not loaded", both), "once forgotten, as when the game restarts its core, the same plugins are named again");
		CivTakeNotices();
	}
}

void TestOrder()
{
	TestPlacePlugins();
	TestOrderText();
	TestOrderRows();
	TestUseBoth();
	TestOrderSettings();
	TestGameOrder();
	TestNameList();
	TestNotes();
}

void TestReplacedSetup()
{
	// The folder name has Cyrillic letters, which no Western code page has.
	const std::string root = OutFile("setup_test \xD0\x9C\xD0\xBE\xD0\xB4\xD1\x8B");
	const std::string mods = root + "\\MODS";
	const std::string own = mods + "\\Bazaar (v 1)";
	const std::string game = root + "\\Game";
	const std::string rasXml = mods + "\\RAS (v 15)\\UI Overrides\\AdvancedSetup.xml";
	WriteText(rasXml, "ras xml");
	WriteText(mods + "\\RAS (v 15)\\UI Overrides\\AdvancedSetup.lua", "ras lua");
	WriteText(own + "\\frontend\\AdvancedSetup.xml", "bazaar xml");
	WriteText(game + "\\Assets\\UI\\FrontEnd\\GameSetup\\AdvancedSetup.xml", "game xml");
	WriteText(game + "\\Assets\\UI\\FrontEnd\\GameSetup\\AdvancedSetup.lua", "game lua");
	const std::string dlc = game + "\\Assets\\DLC";
	// Packs an earlier run of this section wrote would win before the checks that expect none.
	RemoveTree(dlc);
	// Gods and Kings' pack has its own layout, in a skin the game does not use with Brave New World.
	WritePack(dlc + "\\Expansion\\Expansion1.Civ5Pkg", 100, Skin("Expansion1", "Common", "Skin", Folder("UI/Frontend")));
	WriteText(dlc + "\\Expansion\\UI\\FrontEnd\\GameSetup\\AdvancedSetup.xml", "expansion xml");

	// Mixed slashes, as the game's mod database gives them.
	std::vector<CivActiveMod> active;
	active.push_back(Mod("ras-id", 15));
	active.back().files.push_back(File(mods + "\\RAS (v 15)\\Unused/AdvancedSetup.xml", false));
	active.back().files.push_back(File(mods + "\\RAS (v 15)\\UI Overrides/AdvancedSetup.xml", true));
	active.back().files.push_back(File(mods + "\\RAS (v 15)\\UI Overrides/AdvancedSetup.lua", true));
	active.push_back(Mod("other-id", 1));
	active.back().files.push_back(File(mods + "\\Other (v 1)\\Other.lua", true));
	active.push_back(Mod("bazaar-id", 1));
	active.back().files.push_back(File(own + "\\frontend/AdvancedSetup.xml", true));

	const CivReplacedSetup first = CivCopyReplacedSetup(game, own, active);
	const std::string copy = own + "\\BazaarNextSetup";
	Check(first.copy == copy, "another active mod's screen is copied beside Bazaar under a name of its own");
	Check(ReadText(copy + ".xml") == "ras xml", "its layout is that mod's, and Bazaar's own is passed over");
	Check(ReadText(copy + ".lua") == "ras lua", "the copied script is that mod's too");
	Check(first.xmlSource == rasXml, "it says which file it copied, with Windows slashes");

	SetFileAttributesW(CivWide(rasXml).c_str(), FILE_ATTRIBUTE_READONLY);
	// This copy is read-only too, and the next copy must still overwrite it.
	CivCopyReplacedSetup(game, own, active);
	Check(!CivCopyReplacedSetup(game, own, active).copy.empty(), "a read-only source does not stop the next copy");
	SetFileAttributesW(CivWide(rasXml).c_str(), FILE_ATTRIBUTE_NORMAL);

	std::vector<CivActiveMod> late(active);
	late.push_back(Mod("late-id", 2));
	late.back().files.push_back(File(mods + "\\Late (v 2)\\AdvancedSetup.xml", true));
	WriteText(mods + "\\Late (v 2)\\AdvancedSetup.xml", "late xml");
	const CivReplacedSetup lastWins = CivCopyReplacedSetup(game, own, late);
	Check(ReadText(copy + ".xml") == "late xml" && lastWins.luaSource == mods + "\\RAS (v 15)\\UI Overrides\\AdvancedSetup.lua",
		"of two mods replacing one file, the later one is copied");

	std::vector<CivActiveMod> withoutRas(active.begin() + 1, active.end());
	CivCopyReplacedSetup(game, own, withoutRas);
	Check(ReadText(copy + ".xml") == "game xml", "with no such mod active, the game's own layout is copied, not Gods and Kings'");
	Check(ReadText(copy + ".lua") == "game lua", "with no such mod active, the game's own script is copied");

	// An in-game skin with two folders, the screen deep inside the second. Saved with a byte order mark.
	WritePack(dlc + "\\Lek\\Lek.Civ5Pkg", 300, Skin("Expansion2", "Common", "GameplaySkin", Folder("Art") + Folder("Lua")), "Lek", kUtf8Mark);
	WriteText(dlc + "\\Lek\\Art\\Icons.dds", "art");
	WriteText(dlc + "\\Lek\\Lua\\UI\\Deeper\\AdvancedSetup.lua", "lek lua");
	WriteText(dlc + "\\Lek\\Lua\\UI\\AdvancedSetup.lua.ignore", "ignored");
	CivCopyReplacedSetup(game, own, withoutRas);
	Check(ReadText(copy + ".lua") == "lek lua", "a DLC pack's Brave New World skin takes the game's place, from any folder inside the skin's");
	Check(ReadText(copy + ".xml") == "game xml", "the game's own layout stays when the pack has none");

	WritePack(dlc + "\\Listed\\Listed.Civ5Pkg", 350, Skin("Expansion2", "Common", "Skin", Listed("Front/AdvancedSetup.*")), "Listed", kUtf16);
	WriteText(dlc + "\\Listed\\Front\\AdvancedSetup.lua", "listed lua");
	CivCopyReplacedSetup(game, own, withoutRas);
	Check(ReadText(copy + ".lua") == "listed lua", "a file a skin lists by name counts too, wildcards included, from a package file saved as UTF-16");

	// The highest priority sits between a lower one before it and one after it, so the order packs are read in decides nothing.
	// Its name is in the system's code page, not UTF-8, and its folder name has spaces and line breaks around it.
	WritePack(dlc + "\\Mid\\Mid.Civ5Pkg", 400, Skin("Expansion2", "Common", "Skin", "      <Directory>\r\n        UI/Front\r\n      </Directory>\r\n"),
		"Caf\xE9");
	WriteText(dlc + "\\Mid\\UI\\Front\\AdvancedSetup.lua", "mid lua");
	WriteText(dlc + "\\Mid\\UI\\Front\\AdvancedSetup.xml", "mid xml");
	WritePack(dlc + "\\Zlow\\Zlow.Civ5Pkg", 100, Skin("Expansion2", "Common", "Skin", Folder("UI")));
	WriteText(dlc + "\\Zlow\\UI\\AdvancedSetup.lua", "low lua");
	WritePack(dlc + "\\Other\\Other.Civ5Pkg", 900, Skin("Expansion1", "Common", "Skin", Folder("UI")));
	WriteText(dlc + "\\Other\\UI\\AdvancedSetup.lua", "other set lua");
	// As Brave New World's own pack does: a PC skin, then a tablet one.
	WritePack(dlc + "\\Pad\\Pad.Civ5Pkg", 900, Skin("Expansion2", "Common", "Skin", Folder("PC")) + Skin("Expansion2", "Tablet", "Skin", Folder("UI")));
	WriteText(dlc + "\\Pad\\UI\\AdvancedSetup.lua", "tablet lua");
	const std::string broken = dlc + "\\Broken\\Broken.Civ5Pkg";
	WriteText(broken, "<Civ5Package><Priority>900</Priority><UISkin set=\"Expansion2\" platform=\"Common\"><Skin><Directory>UI</Directory>");
	WriteText(dlc + "\\Broken\\UI\\AdvancedSetup.lua", "broken lua");
	const CivReplacedSetup packs = CivCopyReplacedSetup(game, own, withoutRas);
	Check(ReadText(copy + ".lua") == "mid lua",
		"the pack with the highest priority wins; other skin sets, tablet skins and broken package files count for nothing");
	Check(ReadText(copy + ".xml") == "mid xml", "a pack's layout takes the game's place too");
	Check(packs.luaSource == dlc + "\\Mid\\UI\\Front\\AdvancedSetup.lua", "it says which pack's file it copied, with Windows slashes");
	Check(packs.unreadablePacks.size() == 1 && packs.unreadablePacks[0] == broken, "a package file that cannot be read is named");
	CivCopyReplacedSetup(game, own, active);
	Check(ReadText(copy + ".lua") == "ras lua", "an active mod's screen still comes before a DLC pack's");

	const CivReplacedSetup failed = CivCopyReplacedSetup(root + "\\NoGame", own, withoutRas);
	Check(failed.copy.empty(), "a screen that cannot be copied gives no path");
	Check(failed.problem.find("Could not copy") == 0, "a screen that cannot be copied gives a reason");
}

void TestSetupOrder()
{
	std::vector<CivActiveMod> active;
	active.push_back(Mod("ras-id", 15));
	active.back().files.push_back(File("C:\\MODS\\RAS (v 15)\\UI Overrides/AdvancedSetup.lua", true));
	active.push_back(Mod("bazaar-id", 4));
	active.back().files.push_back(File("C:\\MODS\\Bazaar (v 4)/CvGameCore_Expansion2.dll", true));
	Check(CivOwnModId(active, "C:\\MODS\\Bazaar (v 4)") == "bazaar-id", "Bazaar's own mod is the one with a file in its folder");
	Check(CivOwnModId(active, "C:\\MODS\\Bazaar").empty(), "a folder whose name only starts the same is not Bazaar's");

	// Mixed slashes and cases, as the game's mod database gives them.
	std::vector<CivInstalledMod> mods;
	CivAddInstalledModRow(&mods, 21, "ras-id", "Really Advanced Setup", true, "C:\\MODS\\RAS (v 15)\\UI Overrides/advancedsetup.LUA");
	CivAddInstalledModRow(&mods, 21, "ras-id", "Really Advanced Setup", true, "C:\\MODS\\RAS (v 15)\\UI Overrides/AdvancedSetup.xml");
	CivAddInstalledModRow(&mods, 360, "bazaar-id", "Bazaar", true, "C:\\MODS\\Bazaar (v 4)\\frontend/AdvancedSetup.lua");
	CivAddInstalledModRow(&mods, 365, "mcp-id", "MCP Server", true, "");
	CivAddInstalledModRow(&mods, 367, "other-id", "Other", true, "C:\\MODS\\Other (v 1)/Other.lua");
	Check(mods.size() == 4, "each installed version is one mod, whatever number of files it imports");
	Check(mods[0].replacesSetup && !mods[2].replacesSetup && !mods[3].replacesSetup,
		"a mod replaces Advanced Setup when it imports either of its files, in any case");

	const CivSetupOrder first = CivCheckSetupOrder(mods, "bazaar-id");
	Check(!first.newer && !first.newerOn, "Bazaar installed after every other mod that replaces Advanced Setup stays where it is");

	// The rows below are added in RowID order, as the game's mod database gives them.
	std::vector<CivInstalledMod> off(mods);
	CivAddInstalledModRow(&off, 370, "aaa-id", "AAA Setup Check", false, "C:\\MODS\\AAA (v 1)\\AdvancedSetup.xml");
	const CivSetupOrder moveOnly = CivCheckSetupOrder(off, "bazaar-id");
	Check(moveOnly.newer && !moveOnly.newerOn && moveOnly.newerName == "AAA Setup Check",
		"a newer mod that replaces Advanced Setup but is switched off moves Bazaar to the end, with no reload");

	std::vector<CivInstalledMod> on(mods);
	CivAddInstalledModRow(&on, 368, "late-id", "", true, "C:\\MODS\\Late (v 2)\\AdvancedSetup.lua");
	CivAddInstalledModRow(&on, 370, "aaa-id", "AAA Setup Check", false, "C:\\MODS\\AAA (v 1)\\AdvancedSetup.xml");
	const CivSetupOrder reload = CivCheckSetupOrder(on, "bazaar-id");
	Check(reload.newer && reload.newerOn, "a newer mod that replaces Advanced Setup and is switched on needs a reload, even below a newer one switched off");
	Check(reload.newerName == "late-id", "the one named is the newest switched on, by ID when it has no name, before a newer one switched off");

	std::vector<CivInstalledMod> twice(on);
	CivAddInstalledModRow(&twice, 380, "both-id", "Both", true, "C:\\MODS\\Both (v 1)\\AdvancedSetup.lua");
	Check(CivCheckSetupOrder(twice, "bazaar-id").newerName == "Both", "of two newer ones switched on, the newest is named");

	std::vector<CivInstalledMod> versions(mods);
	CivAddInstalledModRow(&versions, 390, "bazaar-id", "Bazaar", false, "C:\\MODS\\Bazaar (v 5)\\frontend/AdvancedSetup.lua");
	Check(!CivCheckSetupOrder(versions, "bazaar-id").newer, "a newer install of Bazaar itself is not another mod");
	std::vector<CivInstalledMod> update(mods);
	CivAddInstalledModRow(&update, 380, "both-id", "Both", true, "C:\\MODS\\Both (v 1)\\AdvancedSetup.lua");
	CivAddInstalledModRow(&update, 390, "bazaar-id", "Bazaar", false, "C:\\MODS\\Bazaar (v 5)\\frontend/AdvancedSetup.lua");
	const CivSetupOrder updated = CivCheckSetupOrder(update, "bazaar-id");
	Check(updated.newer && updated.newerOn && updated.newerName == "Both",
		"Bazaar's place is its switched-on install's row, not a newer install's that is switched off");
	Check(!CivCheckSetupOrder(on, "").newer, "with Bazaar's own mod unknown, nothing moves");

	Check(!CivSetupMoveOutcome(first, true).reload && CivSetupMoveOutcome(first, true).logLine.empty(),
		"with no newer mod, nothing is reloaded or logged");
	const CivSetupMove offMoved = CivSetupMoveOutcome(moveOnly, true);
	Check(!offMoved.reload && offMoved.logLine.find("after AAA Setup Check, which also replaces Advanced Setup but is turned off") != std::string::npos,
		"moving past a mod that is switched off needs no reload, and is logged");
	const CivSetupMove offStuck = CivSetupMoveOutcome(moveOnly, false);
	Check(!offStuck.reload && offStuck.logLine.empty(), "a failed move past a mod that is switched off is not logged, since nothing is hidden yet");
	const CivSetupMove onMoved = CivSetupMoveOutcome(reload, true);
	Check(onMoved.reload && onMoved.logLine.find("late-id's Advanced Setup screen was newer") == 0,
		"moving past a mod that is switched on reloads the mods, and is logged");
	const CivSetupMove onStuck = CivSetupMoveOutcome(reload, false);
	Check(!onStuck.reload && onStuck.logLine.find("could not move itself") != std::string::npos,
		"a failed move past a mod that is switched on is logged, with no reload");

	Check(CivSetupWinnerOutcome(first, true).popup.empty() && CivSetupWinnerOutcome(moveOnly, true).popup.empty(),
		"no pop-up when no switched-on mod's screen comes first");
	const CivSetupWinner afterReload = CivSetupWinnerOutcome(reload, true);
	Check(afterReload.popup == CivSetupPopupText("late-id") && afterReload.logLine.find("After switching the mods off and on again, late-id") == 0,
		"a screen still first after the reload gets the pop-up and a log line");
	const CivSetupWinner withoutReload = CivSetupWinnerOutcome(reload, false);
	Check(!withoutReload.popup.empty() && withoutReload.logLine.empty(), "without a reload, the pop-up alone, since the failed move was logged already");

	const std::string popup = CivSetupPopupText("AAA Setup Check");
	Check(popup.find("AAA Setup Check's Advanced Setup screen") == 0, "the pop-up names the mod whose screen shows");
	const std::string longName(300, 'x');
	const std::string longPopup = CivSetupPopupText(longName);
	Check(longPopup.size() <= CIV_SETUP_POPUP_MOST && longPopup.find("...'s Advanced Setup") != std::string::npos,
		"a long name is shortened so the whole pop-up fits");
	const std::string cyrillic = std::string(1, '\xD0') + "\x9C";
	std::string longCyrillic;
	for (int i = 0; i < 100; ++i)
		longCyrillic += cyrillic;
	const std::string cyrillicPopup = CivSetupPopupText(longCyrillic);
	Check(cyrillicPopup.size() <= CIV_SETUP_POPUP_MOST && CivUtf8(CivWide(cyrillicPopup)) == cyrillicPopup,
		"a long name is shortened between letters, not inside one");
}
