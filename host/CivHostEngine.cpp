#include "CvGameCoreDLLPCH.h"
#include "CvNotifications.h"

#include "CivHostCalls.h"
#include "CivHostConflicts.h"
#include "CivHostDepends.h"
#include "CivHostEngine.h"
#include "CivHostLock.h"
#include "CivHostMods.h"
#include "CivHostModSwitch.h"
#include "CivHostNotices.h"
#include "CivHostOrder.h"
#include "CivHostPath.h"
#include "CivHostRegister.h"
#include "CivHostRuntime.h"
#include "CivHostSaves.h"
#include "CivHostSettings.h"
#include "CivHostSetup.h"
#include "CivHostText.h"
#include "CivHostValues.h"

#include <stdio.h>
#include <string.h>

// shlobj.h does not compile under the engine's trimmed windows.h, so declare the one call we need.
extern "C" __declspec(dllimport) HRESULT __stdcall SHGetFolderPathW(HWND, int, HANDLE, DWORD, LPWSTR);
#pragma comment(lib, "shell32.lib")

namespace
{
	const int kCsidlPersonal = 0x0005;

	std::string s_userFolder;

	std::string UserFolder()
	{
		if (s_userFolder.empty())
		{
			wchar_t docs[MAX_PATH];
			if (SHGetFolderPathW(NULL, kCsidlPersonal, NULL, 0, docs) == S_OK)
				s_userFolder = CivUtf8(docs) + "\\My Games\\Sid Meier's Civilization 5";
		}
		return s_userFolder;
	}

	// The game unloads and reloads this DLL at the main menu, which resets a static flag but not the process's environment,
	// so the log is emptied once per run of the game rather than before each game.
	const char* const kLogStarted = "BAZAAR_LOG_STARTED";
	CivLock s_logLock;

	void LogLine(const char* line)
	{
		CivLockHold hold(s_logLock);
		if (UserFolder().empty())
			return;
		const bool fresh = GetEnvironmentVariableA(kLogStarted, NULL, 0) == 0;
		FILE* f = 0;
		if (_wfopen_s(&f, CivWide(UserFolder() + "\\Logs\\Bazaar.log").c_str(), fresh ? L"w" : L"a") == 0 && f)
		{
			if (fresh)
				SetEnvironmentVariableA(kLogStarted, "1");
			fprintf(f, "%s\n", line);
			fclose(f);
		}
	}

	const size_t kFallbackRoom = sizeof(((CvPopupInfo*)0)->szText) - 1;

	void OnFault(int, const char* name, bool shuttingDown, unsigned int)
	{
		if (shuttingDown)
		{
			CivQueueNotice("Plugin disabled", std::string(name) + " stopped working while shutting down, so it stays off until you restart Civilization V. Details are in Logs\\Bazaar.log.");
			return;
		}
		const std::string rest = " stopped working.[NEWLINE][NEWLINE]The game may now be damaged, so do not save it. Go back to the main menu, then load your most recent save or autosave to play on.[NEWLINE][NEWLINE]Details are in Logs\\Bazaar.log.";
		CivQueueReturnPopup(std::string(name) + " stopped working, so you will now be returned to the main menu.[NEWLINE][NEWLINE]The game may now be damaged, so it will not be saved. To play on, load your most recent save or autosave.[NEWLINE][NEWLINE]Details are in Logs\\Bazaar.log.",
			CivShortened(name, kFallbackRoom - rest.size()) + rest);
	}

	void QueueMissingPopup(const std::vector<std::string>& names)
	{
		const std::string list = CivNameList(names);
		const std::string start = "This saved game uses ";
		const std::string rest = ", which did not load.[NEWLINE][NEWLINE]Do not save the game, because a game loaded from a save made now would run without the plugins that did not load. Go back to the main menu instead.[NEWLINE][NEWLINE]Details are in Logs\\Bazaar.log.";
		CivQueueReturnPopup(start + list + ", which did not load, so you will now be returned to the main menu.[NEWLINE][NEWLINE]Details are in Logs\\Bazaar.log.",
			start + CivShortened(list, kFallbackRoom - start.size() - rest.size()) + rest);
	}

	// Bazaar's own pop-up, ingame/BazaarStopped.lua, returns the player to the main menu when closed. The game's text
	// pop-up, for when that one did not load, only closes, so its text asks the player to go there.
	void ShowReturnPopup(const CivNotice& popup)
	{
		bool handled = false;
		if (ICvEngineScriptSystem1* scripts = gDLL->GetScriptSystem())
		{
			CvLuaArgsHandle args;
			args->Push(popup.message.c_str(), popup.message.size());
			LuaSupport::CallTestAny(scripts, "BazaarPluginStopped", args.get(), handled);
		}
		if (handled)
			return;
		// The game's TextPopup.lua takes Data1 as the width to wrap the text at.
		CvPopupInfo info(BUTTONPOPUP_TEXT, 500);
		strncpy_s(info.szText, sizeof(info.szText), popup.fallback.c_str(), _TRUNCATE);
		GC.GetEngineUserInterface()->AddPopup(info);
	}

	const char* const kPluginProblem = "Plugin problem";
	const char* const kPluginNotLoaded = "Plugin not loaded";
	const char* const kModsUnreadable = "Bazaar could not read the game's list of mods, so any plugins already loaded were left as they were.";
	const char* const kBusy = "Your plugin changes were not applied because a plugin was busy. They will be applied the next time your mods change, or when you restart Civilization V.";
	const char* const kNotSaved = "Bazaar could not save your plugin order, so the old order comes back when a game starts. Details are in Logs\\Bazaar.log.";
	const char* const kPluginDataNotLoaded = "Plugin data not loaded";
	const char* const kSavedAfterCrash = "This game was saved after a plugin stopped working, so it may be damaged. An earlier save is safer.";
	const char* const kSaveOverWarning = " If you save over this game, that data is lost for good; save in a new slot to keep the old save as it is.";

	void WriteSavePart(FDataStream& stream, const std::string& part)
	{
		stream << (uint)part.size();
		stream.WriteIt((uint)part.size(), part.data());
	}

	// A damaged length must not crash the load, and the game's stream throws when it runs out. False, with the part empty,
	// when it was not read in full.
	bool ReadSavePart(FDataStream& stream, std::string* part)
	{
		part->clear();
		try
		{
			uint size = 0;
			stream >> size;
			part->resize(size);
			if (size && stream.ReadIt(size, &(*part)[0]) != size)
			{
				part->clear();
				return false;
			}
		}
		catch (...)
		{
			part->clear();
			return false;
		}
		return true;
	}

	std::string Lines(const std::vector<std::string>& lines)
	{
		std::string text;
		for (size_t i = 0; i < lines.size(); ++i)
			text += (i ? "\n" : "") + lines[i];
		return text;
	}

	// The in-game checker that mod authors keep a copy of reads Position, File, Status and Problems, so those columns
	// stay.
	bool InsertPluginRows(const std::vector<CivPluginReportRow>& rows)
	{
		Database::Results insert;
		if (!DB.Execute("DROP TABLE IF EXISTS BazaarPlugins")
			|| !DB.Execute("CREATE TABLE BazaarPlugins (Position INTEGER, PluginKey TEXT, File TEXT, Name TEXT, Version TEXT, Status TEXT, Problems TEXT, Failed INTEGER, Skipped INTEGER, ConflictsWith TEXT, UseBothWith TEXT)")
			|| !DB.Execute(insert, "INSERT INTO BazaarPlugins (Position, PluginKey, File, Name, Version, Status, Problems, Failed, Skipped, ConflictsWith, UseBothWith) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"))
			return false;
		for (size_t i = 0; i < rows.size(); ++i)
		{
			insert.Bind(1, (int)i + 1);
			insert.Bind(2, rows[i].key.c_str());
			insert.Bind(3, rows[i].file.c_str());
			insert.Bind(4, rows[i].name.c_str());
			insert.Bind(5, rows[i].version.c_str());
			insert.Bind(6, rows[i].status.c_str());
			insert.Bind(7, rows[i].problems.c_str());
			insert.Bind(8, rows[i].failed ? 1 : 0);
			insert.Bind(9, rows[i].skipped ? 1 : 0);
			insert.Bind(10, Lines(rows[i].conflictsWith).c_str());
			insert.Bind(11, Lines(rows[i].useBothWith).c_str());
			insert.Execute();
			insert.Reset();
		}
		Database::Results count;
		return DB.Execute(count, "SELECT COUNT(*) FROM BazaarPlugins") && count.Step() && count.GetInt(0) == (int)rows.size();
	}

	// Value is the player's choice even when Bazaar switched the setting off, so that the screen sends back the choice and
	// not the switch.
	bool InsertSettingRows(const std::vector<CivPluginReportRow>& rows)
	{
		Database::Results setting;
		Database::Results choice;
		if (!DB.Execute("DROP TABLE IF EXISTS BazaarPluginSettings") || !DB.Execute("DROP TABLE IF EXISTS BazaarPluginChoices")
			|| !DB.Execute("CREATE TABLE BazaarPluginSettings (PluginKey TEXT, Position INTEGER, Name TEXT, Kind TEXT, Label TEXT, Help TEXT, Value TEXT, Start TEXT, Lowest INTEGER, Highest INTEGER, SwitchedOff TEXT)")
			|| !DB.Execute("CREATE TABLE BazaarPluginChoices (PluginKey TEXT, Setting TEXT, Position INTEGER, Name TEXT, Label TEXT)")
			|| !DB.Execute(setting, "INSERT INTO BazaarPluginSettings (PluginKey, Position, Name, Kind, Label, Help, Value, Start, Lowest, Highest, SwitchedOff) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
			|| !DB.Execute(choice, "INSERT INTO BazaarPluginChoices (PluginKey, Setting, Position, Name, Label) VALUES (?, ?, ?, ?, ?)"))
			return false;
		for (size_t i = 0; i < rows.size(); ++i)
		{
			for (size_t j = 0; j < rows[i].settings.size(); ++j)
			{
				const CivPluginSetting& s = rows[i].settings[j];
				const std::string value = CivSettingText(s.info, s.chosen);
				const std::string start = CivSettingText(s.info, s.info.defaultValue);
				setting.Bind(1, rows[i].key.c_str());
				setting.Bind(2, (int)j + 1);
				setting.Bind(3, s.info.name.c_str());
				setting.Bind(4, CivSettingKindName(s.info.kind));
				setting.Bind(5, s.info.label.c_str());
				setting.Bind(6, s.info.help.c_str());
				setting.Bind(7, value.c_str());
				setting.Bind(8, start.c_str());
				setting.Bind(9, s.info.minValue);
				setting.Bind(10, s.info.maxValue);
				setting.Bind(11, s.switchedOff.c_str());
				if (!setting.Execute())
					return false;
				setting.Reset();
				for (size_t k = 0; k < s.info.choices.size(); ++k)
				{
					choice.Bind(1, rows[i].key.c_str());
					choice.Bind(2, s.info.name.c_str());
					choice.Bind(3, (int)k + 1);
					choice.Bind(4, s.info.choices[k].name.c_str());
					choice.Bind(5, s.info.choices[k].label.c_str());
					if (!choice.Execute())
						return false;
					choice.Reset();
				}
			}
		}
		return true;
	}

	// Read by the Plugins screen (frontend/AdvancedSetup.lua). Rebuilt on every call, because the game may have rebuilt its database.
	void WritePluginReport(const std::vector<CivPluginReportRow>& rows)
	{
		DB.BeginTransaction();
		const bool written = InsertPluginRows(rows) && InsertSettingRows(rows);
		if (!written)
		{
			DB.Execute("DROP TABLE IF EXISTS BazaarPlugins");
			DB.Execute("DROP TABLE IF EXISTS BazaarPluginSettings");
			DB.Execute("DROP TABLE IF EXISTS BazaarPluginChoices");
		}
		DB.EndTransaction();
		if (!written)
			LogLine("Could not write the tables that the Plugins screen reads, so the Plugins screen cannot list the plugins.");
	}

	// Named for its format, not for this version of Bazaar, so a later version that keys plugins the same way keeps the
	// player's order.
	std::string OrderFile()
	{
		return UserFolder() + "\\ModUserData\\bazaar-plugin-order-by-id.txt";
	}

	std::vector<CivOrderEntry> SavedOrder()
	{
		if (UserFolder().empty())
			return std::vector<CivOrderEntry>();
		std::string text;
		if (!CivReadFile(OrderFile(), &text))
		{
			if (CivExists(OrderFile()))
				LogLine(("Could not read " + OrderFile() + ", so the plugins load in the order the mods list them.").c_str());
			return std::vector<CivOrderEntry>();
		}
		return CivParseOrder(text);
	}

	// Written beside the old file and then moved over it, so a failed write never leaves half an order.
	bool SaveOrder(const std::vector<CivOrderEntry>& order)
	{
		if (UserFolder().empty())
			return false;
		CreateDirectoryW(CivWide(UserFolder() + "\\ModUserData").c_str(), NULL);
		const std::string path = OrderFile();
		const std::wstring temp = CivWide(path + ".new");
		const std::string text = CivFormatOrder(order);
		FILE* f = 0;
		bool saved = _wfopen_s(&f, temp.c_str(), L"wb") == 0 && f;
		if (saved)
		{
			saved = fwrite(text.data(), 1, text.size(), f) == text.size();
			saved = fclose(f) == 0 && saved;
		}
		saved = saved && MoveFileExW(temp.c_str(), CivWide(path).c_str(), MOVEFILE_REPLACE_EXISTING);
		if (!saved)
			LogLine(("Could not save the plugin order to " + path + ".").c_str());
		return saved;
	}

	void NotifyNotLoaded(const std::vector<CivPlacedPlugin>& placed)
	{
		const std::vector<std::string> lines = CivNotLoadedLines(placed);
		if (CivReplaceNoticesOnce(kPluginNotLoaded, lines))
			for (size_t i = 0; i < lines.size(); ++i)
				LogLine(lines[i].c_str());
	}

	std::string Text(Database::Results& rows, int column)
	{
		const char* text = rows.GetText(column);
		return text ? text : "";
	}

	// Only the game's mod database knows which of a mod's installed versions is switched on.
	bool ActiveMods(std::vector<CivActiveMod>* mods)
	{
		Database::Connection* modding = gDLL->GetModsDatabase();
		Database::Results rows;
		if (!modding || !modding->Execute(rows,
			"SELECT m.ModID, m.Version, (SELECT p.Value FROM ModProperties p WHERE p.ModID = m.ModID AND p.Version = m.Version "
			"AND p.Name = 'AffectsSavedGames'), f.EvaluatedPath, f.Import FROM Mods m JOIN ModFiles f ON f.ModID = m.ModID "
			"AND f.Version = m.Version WHERE m.Activated = 1 ORDER BY m.RowID, f.rowid"))
			return false;
		while (rows.Step())
			CivAddModRow(mods, Text(rows, 0), rows.GetInt(1), Text(rows, 2), CivUtf8(CivWide(Text(rows, 3))), rows.GetInt(4) != 0);
		return true;
	}

	// No C++ objects may live in this frame: luaL_error, and any Lua error the plugin raises, jump out of it.
	int CallPluginLuaFunction(lua_State* L)
	{
		char why[256] = "";
		int results = 0;
		const unsigned int serial = (unsigned int)lua_tointeger(L, lua_upvalueindex(1));
		CivLuaFunction fn = (CivLuaFunction)lua_touserdata(L, lua_upvalueindex(2));
		if (!CivHostCallLuaFunction(serial, fn, L, &results, why, sizeof(why)))
			return luaL_error(L, "%s", why);
		// Lua takes any negative count for a yield.
		if (results < 0 && lua_status(L) != LUA_YIELD)
			return luaL_error(L, "A plugin's Lua function returned %d, which only lua_yield may return.", results);
		return results;
	}

	void PushPluginLuaFunction(lua_State* L, unsigned int serial, CivLuaFunction fn)
	{
		lua_pushinteger(L, (lua_Integer)serial);
		lua_pushlightuserdata(L, (void*)fn);
		lua_pushcclosure(L, &CallPluginLuaFunction, 2);
	}

	// A kind added to CivObjectKind without a case in these two fails the build.
#pragma warning(push)
#pragma warning(error : 4062)
	bool ObjectKey(int kind, const void* object, __int64* key)
	{
		switch (static_cast<CivObjectKind>(kind))
		{
		case CIV_ON_PLAYER:
			*key = CivObjectKey(static_cast<const CvPlayer*>(object)->GetID(), 0);
			return true;
		case CIV_ON_CITY:
			*key = CivObjectKey(static_cast<const CvCity*>(object)->getOwner(), static_cast<const CvCity*>(object)->GetID());
			return true;
		case CIV_ON_UNIT:
			*key = CivObjectKey(static_cast<const CvUnit*>(object)->getOwner(), static_cast<const CvUnit*>(object)->GetID());
			return true;
		case CIV_ON_PLOT:
			*key = CivObjectKey(static_cast<const CvPlot*>(object)->getX(), static_cast<const CvPlot*>(object)->getY());
			return true;
		}
		return false;
	}

	// The game's lists give back whatever is in a slot for a number without its ID part, such as 0, and its map wraps
	// plot coordinates, so what they find is checked against the numbers asked for.
	bool ObjectAlive(int kind, int first, int second)
	{
		const bool owned = first >= 0 && first < MAX_PLAYERS;
		switch (static_cast<CivObjectKind>(kind))
		{
		case CIV_ON_PLAYER:
			return owned && second == 0;
		case CIV_ON_CITY:
		{
			const CvCity* city = owned ? GET_PLAYER((PlayerTypes)first).getCity(second) : NULL;
			return city && city->GetID() == second;
		}
		case CIV_ON_UNIT:
		{
			const CvUnit* unit = owned ? GET_PLAYER((PlayerTypes)first).getUnit(second) : NULL;
			return unit && unit->GetID() == second;
		}
		case CIV_ON_PLOT:
			return first >= 0 && first < GC.getMap().getGridWidth() && second >= 0 && second < GC.getMap().getGridHeight();
		}
		return false;
	}
#pragma warning(pop)

	void NotifyPluginProblems()
	{
		std::vector<std::string> lines;
		const std::vector<CivPluginRecord>& plugins = CivHostPlugins();
		for (size_t i = 0; i < plugins.size(); ++i)
			for (size_t j = 0; j < plugins[i].problems.size(); ++j)
				lines.push_back(plugins[i].name + ": " + plugins[i].problems[j]);
		CivReplaceNotices(kPluginProblem, lines);
	}

	void InstallSinks()
	{
		CivHostSetLogSink(&LogLine);
		CivHostSetFaultSink(&OnFault);
		CivHostSetLuaPusher(&PushPluginLuaFunction);
		CivHostSetObjectKeySink(&ObjectKey);
		CivHostSetObjectAliveSink(&ObjectAlive);
	}

	// False, with the Plugins screen's report saying why, when Bazaar cannot read the game's list of mods.
	bool PlaceListedPlugins(const std::vector<CivOrderEntry>& wanted, const char* warning, std::vector<CivPlacedPlugin>* placed)
	{
		InstallSinks();
		std::vector<CivActiveMod> mods;
		if (!ActiveMods(&mods))
		{
			LogLine("Could not read the game's list of mods, so the plugins were left as they were.");
			WritePluginReport(CivWithNote(kModsUnreadable, CivWithNote(warning, CivHostReportRows())));
			return false;
		}
		*placed = CivSortByDependencies(CivPlacePlugins(CivFindPlugins(mods), wanted));
		return true;
	}

	// False when the plugins were left as they were; the Plugins screen's report says why. A warning, if any, heads the
	// report.
	bool UsePlacedPlugins(const std::vector<CivPlacedPlugin>& placed, const char* warning)
	{
		InstallSinks();
		const CivPluginListResult result = CivHostSetPlugins(CivPluginsToLoad(placed), CivUseBothPairs(placed), CivChosenFrom(placed));
		if (result == CIV_PLUGINS_BUSY)
		{
			CivQueueNotice("Plugins not changed", kBusy);
			WritePluginReport(CivWithNote(kBusy, CivWithNote(warning, CivHostReportRows())));
			return false;
		}
		NotifyNotLoaded(placed);
		WritePluginReport(CivWithNote(warning, CivOrderReportRows(placed, CivHostReportRows())));
		if (result == CIV_PLUGINS_CHANGED)
			NotifyPluginProblems();
		return true;
	}

	bool UseListedPlugins(const std::vector<CivOrderEntry>& wanted, const char* warning)
	{
		std::vector<CivPlacedPlugin> placed;
		return PlaceListedPlugins(wanted, warning, &placed) && UsePlacedPlugins(placed, warning);
	}

	bool s_gameLacksPlugins = false;

	std::vector<std::string> RunningNames()
	{
		std::vector<std::string> names;
		const std::vector<CivPluginRecord>& plugins = CivHostPlugins();
		for (size_t i = 0; i < plugins.size(); ++i)
			if (CivHostRunning(plugins[i]))
				names.push_back(plugins[i].name);
		return names;
	}

	std::string GamePluginsText()
	{
		return CivFormatOrder(CivGameOrder(CivHostPlugins(), CivConflictsUseBoth()));
	}

	// The save's plugins run with its settings, whatever the player skipped or chose since, and every other plugin is
	// skipped. The player's list then matches the save, so that a new game uses it too.
	void UseGamePlugins(const std::vector<CivOrderEntry>& game)
	{
		LogLine("Using the plugins that the saved game lists.");
		const std::vector<CivOrderEntry> saved = SavedOrder();
		const std::string before = GamePluginsText();
		const std::vector<std::string> ranBefore = RunningNames();
		std::vector<CivPlacedPlugin> placed;
		bool switched = PlaceListedPlugins(CivKeepUnlisted(game, saved), NULL, &placed);
		if (switched)
		{
			placed = CivSkipOutsideGame(placed, game);
			switched = UsePlacedPlugins(placed, NULL);
		}
		const std::vector<std::string> missing = CivNotRunningInGame(game, CivHostPlugins(), placed);
		if (!missing.empty())
		{
			s_gameLacksPlugins = true;
			LogLine(("This saved game uses " + CivNameList(missing) + ", which did not load, so Bazaar's pop-up sends the player back to the main menu, and the game is not saved.").c_str());
			QueueMissingPopup(missing);
			return;
		}
		if (!switched)
			return;
		if (!SaveOrder(CivOrderAfterLoad(placed, saved, CivHostPlugins())))
		{
			CivQueueNotice(kPluginProblem, kNotSaved);
			return;
		}
		if (GamePluginsText() != before)
			CivQueueNotice("Plugin list changed", CivPluginsChangedText(ranBefore, RunningNames()));
	}

	// Raw access only, so no metamethod runs: a Lua error would jump past the destructors of this file's locals.
	std::string LuaText(lua_State* L, int table, const char* key)
	{
		lua_pushstring(L, key);
		lua_rawget(L, table);
		const std::string text = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
		lua_pop(L, 1);
		return text;
	}

	bool LuaFlag(lua_State* L, int table, const char* key)
	{
		lua_pushstring(L, key);
		lua_rawget(L, table);
		const bool flag = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
		return flag;
	}

	std::vector<std::string> LuaTexts(lua_State* L, int table, const char* key)
	{
		std::vector<std::string> texts;
		lua_pushstring(L, key);
		lua_rawget(L, table);
		const int list = lua_gettop(L);
		const int count = lua_type(L, list) == LUA_TTABLE ? (int)lua_objlen(L, list) : 0;
		for (int i = 1; i <= count; ++i)
		{
			lua_rawgeti(L, list, i);
			if (lua_type(L, -1) == LUA_TSTRING)
				texts.push_back(lua_tostring(L, -1));
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
		return texts;
	}

	std::vector<CivOrderSetting> LuaSettings(lua_State* L, int table, const char* key)
	{
		std::vector<CivOrderSetting> settings;
		lua_pushstring(L, key);
		lua_rawget(L, table);
		const int list = lua_gettop(L);
		const int count = lua_type(L, list) == LUA_TTABLE ? (int)lua_objlen(L, list) : 0;
		for (int i = 1; i <= count; ++i)
		{
			lua_rawgeti(L, list, i);
			const int item = lua_gettop(L);
			if (lua_type(L, item) == LUA_TTABLE)
			{
				const CivOrderSetting setting = {LuaText(L, item, "Name"), LuaText(L, item, "Value")};
				if (!setting.name.empty())
					settings.push_back(setting);
			}
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
		return settings;
	}

	// The screen sends { { Key = ..., Skip = ..., UseBothWith = { key, ... }, Settings = { { Name = ..., Value = ... }, ... } }, ... },
	// top first.
	std::vector<CivOrderEntry> RequestedOrder(lua_State* L, int arg)
	{
		std::vector<CivOrderEntry> order;
		const int count = (int)lua_objlen(L, arg);
		for (int i = 1; i <= count; ++i)
		{
			lua_rawgeti(L, arg, i);
			const int row = lua_gettop(L);
			if (lua_type(L, row) == LUA_TTABLE)
			{
				CivOrderEntry entry;
				entry.key = LuaText(L, row, "Key");
				entry.skip = LuaFlag(L, row, "Skip");
				entry.useBothWith = LuaTexts(L, row, "UseBothWith");
				entry.settings = LuaSettings(L, row, "Settings");
				if (!entry.key.empty())
					order.push_back(entry);
			}
			lua_pop(L, 1);
		}
		return order;
	}

	// Saved before reloading so a failed save shows on the screen: when a game starts, the plugins reload from the saved order.
	bool SaveAndReloadFromScreen(lua_State* L)
	{
		const std::vector<CivOrderEntry> order = CivKeepUnlisted(RequestedOrder(L, 2), SavedOrder());
		const bool saved = SaveOrder(CivWithoutStartingValues(order, CivHostPlugins()));
		return UseListedPlugins(order, saved ? NULL : kNotSaved);
	}

	std::string FolderOf(const std::string& path)
	{
		return path.empty() ? path : path.substr(0, path.find_last_of("\\/"));
	}

	// The DLL sits in the host mod's own folder.
	std::string OwnFolder()
	{
		MEMORY_BASIC_INFORMATION info;
		if (!VirtualQuery((const void*)&CivHostOnFrontEndCall, &info, sizeof(info)))
			return std::string();
		return FolderOf(CivModuleFile(info.AllocationBase));
	}

	std::string GameFolder()
	{
		return FolderOf(CivModuleFile(NULL));
	}

	// Pushes the copied screen's path, without extension, for LoadNewContext; nil when it could not be copied.
	void PushReplacedSetup(lua_State* L)
	{
		const std::string own = OwnFolder();
		const std::string game = GameFolder();
		std::vector<CivActiveMod> mods;
		if (!ActiveMods(&mods))
			LogLine("Could not read the game's list of mods, so Continue passes over other mods' Advanced Setup screens.");
		CivReplacedSetup setup;
		setup.problem = "Bazaar could not find its own folder or the game's.";
		if (!own.empty() && !game.empty())
			setup = CivCopyReplacedSetup(game, own, mods);
		for (size_t i = 0; i < setup.unreadablePacks.size(); ++i)
			LogLine(("Could not read the DLC pack file " + setup.unreadablePacks[i]
				+ ", so Continue passes over any Advanced Setup screen that pack has.").c_str());
		if (setup.copy.empty())
		{
			LogLine(("Could not open the Advanced Setup screen that Bazaar replaced: " + setup.problem).c_str());
			lua_pushnil(L);
			return;
		}
		LogLine(("Continue opened Advanced Setup from " + setup.xmlSource + " and " + setup.luaSource + ".").c_str());
		lua_pushstring(L, setup.copy.c_str());
	}

	// Set from the move until Bazaar's DLL loads again: switching the mods off unloads it, so only the process keeps this.
	const char* const kReloading = "BAZAAR_SETUP_RELOADING";
	bool s_reloaded = false;
	bool s_waitingForNext = false;

	bool InstalledMods(std::vector<CivInstalledMod>* mods)
	{
		Database::Connection* modding = gDLL->GetModsDatabase();
		Database::Results rows;
		if (!modding || !modding->Execute(rows,
			"SELECT m.RowID, m.ModID, (SELECT p.Value FROM ModProperties p WHERE p.ModID = m.ModID AND p.Version = m.Version "
			"AND p.Name = 'Name'), m.Activated, f.EvaluatedPath FROM Mods m LEFT JOIN ModFiles f ON f.ModID = m.ModID "
			"AND f.Version = m.Version AND f.Import = 1 ORDER BY m.RowID, f.rowid"))
			return false;
		while (rows.Step())
			CivAddInstalledModRow(mods, rows.GetInt(0), Text(rows, 1), Text(rows, 2), rows.GetInt(3) != 0, CivUtf8(CivWide(Text(rows, 4))));
		return true;
	}

	bool CheckSetupOrder(CivSetupOrder* order, std::string* ownId)
	{
		std::vector<CivActiveMod> active;
		std::vector<CivInstalledMod> installed;
		if (!ActiveMods(&active) || !InstalledMods(&installed))
		{
			LogLine("Could not read the game's list of installed mods, so Bazaar could not check that its Plugins screen comes first.");
			return false;
		}
		*ownId = CivOwnModId(active, OwnFolder());
		*order = CivCheckSetupOrder(installed, *ownId);
		return true;
	}

	bool MoveLast(const std::string& ownId)
	{
		Database::Connection* modding = gDLL->GetModsDatabase();
		Database::Results move;
		if (!modding || !modding->Execute(move, "UPDATE Mods SET RowID = (SELECT MAX(RowID) FROM Mods) + 1 WHERE ModID = ? AND Activated = 1"))
			return false;
		move.Bind(1, ownId.c_str());
		return move.Execute();
	}

	// Runs once Next has switched the mods on, when the game has already chosen whose Advanced Setup shows. It reaches
	// Bazaar only through UI.GetMapPreview, which goes to whichever DLL is loaded, never by a pointer into this one.
	const char* const kAfterNext =
		"local handler\n"
		"local fired = false\n"
		"handler = function(kind, tag)\n"
		"\tif fired or kind ~= SystemUpdateUIType.RestoreUI or tag ~= 'ModsMenu' then return end\n"
		"\tfired = true\n"
		"\tpcall(Events.SystemUpdateUI.Remove, handler)\n"
		"\tlocal asked, reload = pcall(UI.GetMapPreview, 'bazaar:movelast')\n"
		"\treload = asked and reload == true\n"
		"\tif reload then\n"
		"\t\tpcall(Modding.DeactivateMods)\n"
		"\t\tpcall(Modding.ActivateEnabledMods)\n"
		"\tend\n"
		"\tlocal found, problem = pcall(UI.GetMapPreview, 'bazaar:setupwinner')\n"
		// Switching the mods rebuilds the front end, and MainMenu.lua reopens the Mods menu on this event, as after Next.
		"\tif reload then Events.SystemUpdateUI(SystemUpdateUIType.RestoreUI, 'ModsMenu') end\n"
		"\tif found and type(problem) == 'string' then Events.FrontEndPopup.CallImmediate(problem) end\n"
		"end\n"
		"Events.SystemUpdateUI.Add(handler)\n";

	void WaitForNext()
	{
		if (s_waitingForNext)
			return;
		ICvEngineScriptSystem1* scripts = gDLL->GetScriptSystem();
		lua_State* L = scripts ? scripts->CreateLuaThread("Bazaar after Next") : NULL;
		if (!L)
			return;
		if (luaL_loadstring(L, kAfterNext) == 0 && lua_pcall(L, 0, 0, 0) == 0)
		{
			// Kept: the in-game checks ran with it kept, and freeing it was never tried.
			s_waitingForNext = true;
			lua_settop(L, 0);
			return;
		}
		const char* why = lua_tostring(L, -1);
		LogLine((std::string("Bazaar could not set up its check that the Plugins screen comes first: ") + (why ? why : "")).c_str());
		scripts->FreeLuaThread(L);
	}

	// True when the mods must be switched off and on again for the Plugins screen to come first.
	bool MoveLastAfterNext()
	{
		s_waitingForNext = false;
		CivSetupOrder order;
		std::string ownId;
		if (s_reloaded || !CheckSetupOrder(&order, &ownId) || !order.newer)
			return false;
		const CivSetupMove move = CivSetupMoveOutcome(order, MoveLast(ownId));
		if (!move.logLine.empty())
			LogLine(move.logLine.c_str());
		if (move.reload)
			SetEnvironmentVariableA(kReloading, "1");
		return move.reload;
	}

	std::string SetupWinnerPopup()
	{
		CivSetupOrder order;
		std::string ownId;
		if (!CheckSetupOrder(&order, &ownId))
			return std::string();
		const CivSetupWinner winner = CivSetupWinnerOutcome(order, s_reloaded);
		if (!winner.logLine.empty())
			LogLine(winner.logLine.c_str());
		return winner.popup;
	}
}

std::vector<int> CivHostTeamPlayers(int team)
{
	std::vector<int> players;
	for (int i = 0; i < MAX_CIV_PLAYERS; ++i)
		if (GET_PLAYER((PlayerTypes)i).isAlive() && GET_PLAYER((PlayerTypes)i).getTeam() == (TeamTypes)team)
			players.push_back(i);
	return players;
}

namespace
{
	// Set at the first try in a run of the game, whether the fix goes in or not, since a fixed loop no longer matches the
	// search when the game loads this DLL again. Every version of Bazaar must use this name, as two can load in one run.
	const char* const kModSwitchTried = "BAZAAR_MOD_SWITCH_TRIED";

	void FixModSwitch()
	{
		if (GetEnvironmentVariableA(kModSwitchTried, NULL, 0) != 0)
			return;
		SetEnvironmentVariableA(kModSwitchTried, "1");
		const unsigned int exe = reinterpret_cast<unsigned int>(GetModuleHandleA(NULL));
		std::vector<CivModSwitchLoop> loops;
		unsigned int reset = 0;
		std::string problem = CivFindModSwitch(reinterpret_cast<const void*>(exe), &loops, &reset);
		if (problem.empty())
			problem = CivPatchModSwitch(loops, reset);
		if (!problem.empty())
		{
			LogLine(("Bazaar could not fix the game's bug in switching mods when a save loads or a replay is viewed, because " + problem
				+ ". Loading a save with other mods switched on could crash the game or leave some of the save's mods out.").c_str());
			return;
		}
		std::string places;
		for (size_t i = 0; i < loops.size(); ++i)
		{
			char place[16];
			sprintf_s(place, "+0x%X", loops[i].address - exe);
			places += (i == 0 ? "" : i + 1 == loops.size() ? " and " : ", ") + std::string(place);
		}
		LogLine(("Bazaar fixed the game's bug in switching mods when a save loads or a replay is viewed, at " + places + ".").c_str());
	}
}

void CivHostOnDatabaseReady()
{
	FixModSwitch();
	UseListedPlugins(SavedOrder(), NULL);
	if (GetEnvironmentVariableA(kReloading, NULL, 0) != 0)
	{
		s_reloaded = true;
		SetEnvironmentVariableA(kReloading, NULL);
	}
	CivSetupOrder order;
	std::string ownId;
	if (!s_reloaded && CheckSetupOrder(&order, &ownId) && order.newer)
		WaitForNext();
}

// A type added to CivValueType, or a kind added to CivSettingKind, without a case here fails the build.
#pragma warning(push)
#pragma warning(error : 4062)
int CivHostLuaGetPluginValue(lua_State* L)
{
	const char* modId = luaL_checkstring(L, 1);
	const char* pluginId = luaL_checkstring(L, 2);
	const char* name = luaL_checkstring(L, 3);
	const int first = luaL_checkint(L, 4);
	const int second = luaL_optint(L, 5, 0);
	// After the checks: a Lua error jumps out of this frame without running the destructor of its text.
	CivPublishedValue value;
	if (!CivValuesGetPublished(modId, pluginId, name, first, second, &value))
	{
		lua_pushnil(L);
		return 1;
	}
	switch (static_cast<CivValueType>(value.valueType))
	{
	case CIV_VALUE_INT:
	case CIV_VALUE_INT64:
		lua_pushnumber(L, (lua_Number)value.whole);
		break;
	case CIV_VALUE_DOUBLE:
		lua_pushnumber(L, value.decimal);
		break;
	case CIV_VALUE_TEXT:
		lua_pushlstring(L, value.text.data(), value.text.size());
		break;
	}
	return 1;
}

int CivHostLuaGetPluginSetting(lua_State* L)
{
	const char* modId = luaL_checkstring(L, 1);
	const char* pluginId = luaL_checkstring(L, 2);
	const char* name = luaL_checkstring(L, 3);
	const CivPluginRecord* plugin = CivSettingsRunningPlugin(modId, pluginId);
	const CivPluginSetting* setting = plugin ? CivSettingNamed(*plugin, name) : 0;
	if (!setting)
	{
		lua_pushnil(L);
		return 1;
	}
	switch (setting->info.kind)
	{
	case CIV_SETTING_KIND_ON_OFF:
		lua_pushboolean(L, setting->value != 0);
		break;
	case CIV_SETTING_KIND_NUMBER:
		lua_pushinteger(L, setting->value);
		break;
	case CIV_SETTING_KIND_CHOICE:
		lua_pushstring(L, setting->info.choices[setting->value].name.c_str());
		break;
	}
	return 1;
}
#pragma warning(pop)

int CivHostLuaIsPluginRunning(lua_State* L)
{
	const char* modId = luaL_checkstring(L, 1);
	const char* pluginId = luaL_checkstring(L, 2);
	lua_pushboolean(L, CivSettingsRunningPlugin(modId, pluginId) != 0);
	return 1;
}

bool CivHostOnFrontEndCall(lua_State* L, int* results)
{
	if (lua_type(L, 1) != LUA_TSTRING || strncmp(lua_tostring(L, 1), "bazaar:", 7) != 0)
		return false;
	const std::string request = lua_tostring(L, 1);
	*results = 1;
	// Any Lua can make this call, and reloading the plugins in the middle of a game would reset them.
	if (GC.getGame().isFinalInitialized())
	{
		LogLine(("Ignored a Plugins screen request during a game: " + request).c_str());
		lua_pushnil(L);
		return true;
	}
	if (request == "bazaar:apply" && lua_type(L, 2) == LUA_TTABLE)
		lua_pushboolean(L, SaveAndReloadFromScreen(L));
	else if (request == "bazaar:nextsetup")
		PushReplacedSetup(L);
	else if (request == "bazaar:movelast")
		lua_pushboolean(L, MoveLastAfterNext());
	else if (request == "bazaar:setupwinner")
	{
		const std::string popup = SetupWinnerPopup();
		if (popup.empty())
			lua_pushnil(L);
		else
			lua_pushstring(L, popup.c_str());
	}
	else
	{
		LogLine(("The Plugins screen sent a request Bazaar could not use: " + request).c_str());
		lua_pushnil(L);
	}
	return true;
}

void CivHostOnGameUpdate()
{
	if (!CivNoticesWaiting())
		return;
	const PlayerTypes active = GC.getGame().getActivePlayer();
	if (active == NO_PLAYER)
		return;
	CvNotifications* notifications = GET_PLAYER(active).GetNotifications();
	if (!notifications)
		return;
	// A plugin's notification hook can crash here, and the crash's own notice must not move the strings being sent.
	const std::vector<CivNotice> sending = CivTakeNotices();
	bool popupShown = false;
	for (size_t i = 0; i < sending.size(); ++i)
	{
		if (!sending[i].fallback.empty())
		{
			if (!popupShown)
				ShowReturnPopup(sending[i]);
			popupShown = true;
		}
		else
			notifications->Add(NOTIFICATION_GENERIC, sending[i].message.c_str(), sending[i].summary.c_str(), -1, -1, -1);
	}
}

void CivHostOnWriteGamePlugins(FDataStream& stream)
{
	WriteSavePart(stream, GamePluginsText());
}

void CivHostOnReadGamePlugins(FDataStream& stream, unsigned int version)
{
	s_gameLacksPlugins = false;
	if (version < CIV_HOST_GAME_PLUGINS_VERSION)
		return;
	std::string part;
	std::vector<CivOrderEntry> game;
	if (ReadSavePart(stream, &part) && CivParseGameOrder(part, &game))
		UseGamePlugins(game);
	else
	{
		LogLine("Could not read the saved game's list of plugins, so the plugins were left as they were.");
		CivQueueNotice(kPluginProblem,
			"Bazaar could not read which plugins this saved game uses, so the plugins that were already loaded keep running. Details are in Logs\\Bazaar.log.");
	}
}

void CivHostOnWriteSave(FDataStream& stream)
{
	WriteSavePart(stream, CivHostSavePart());
}

void CivHostOnReadSave(FDataStream& stream, unsigned int version)
{
	if (version < CIV_HOST_SAVE_VERSION)
	{
		CivHostLoadPart(NULL);
		return;
	}
	// A part not read in full comes back empty, which counts as damaged; it is the last thing in a save, so nothing after
	// it goes unread.
	std::string part;
	ReadSavePart(stream, &part);
	bool savedAfterCrash = false;
	const std::string problem = CivHostLoadPart(&part, &savedAfterCrash);
	if (savedAfterCrash)
		CivQueueNotice(kPluginProblem, kSavedAfterCrash);
	if (problem.empty())
		return;
	LogLine(problem.c_str());
	CivQueueNotice(kPluginDataNotLoaded, problem + kSaveOverWarning);
}

bool CivHostSavingAllowed()
{
	return !CivHostGameMayBeDamaged() && !s_gameLacksPlugins;
}

void CivHostOnNewGame()
{
	CivHostLoadPart(NULL);
}

bool CivHostOptionNameFits(const char* kind, const char* name)
{
	// CustomOption's name field in CvPreGame.h holds 64 bytes, the last for the end of the name.
	const size_t longest = 63;
	const size_t length = strlen(name);
	if (length <= longest)
		return true;
	CivHostLog("Bazaar left the %s %s unset, because its name has %u characters and the game keeps option names of at most %u "
		"characters.", kind, name, (unsigned)length, (unsigned)longest);
	return false;
}

void CivHostOnPlayerReset(int player)
{
	CivValuesDropPlayer(player);
}

// Plugins link against this DLL, so Windows cannot unload it while any plugin stays loaded.
void CivHostOnEngineShutdown()
{
	if (!CivHostUnloadPlugins())
		LogLine("Plugins were not unloaded because one of them was still running.");
	CivHostForgetGameDamage();
	s_gameLacksPlugins = false;
	CivDropReturnPopups();
	CivForgetNamedNotices();
}
