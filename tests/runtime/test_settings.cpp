// Plugin settings: the values a plugin reads, the hooks that name a setting, and the settings Bazaar switches off.
#include "harness.h"
#include "fake_engine.h"
#include "CivHostHookList.h"
#include "CivHostOrder.h"
#include "CivHostSettings.h"

#include <algorithm>

namespace
{
	bool Contains(const std::string& text, const char* part)
	{
		return text.find(part) != std::string::npos;
	}

	// Keyed by plugin ID, as Bazaar keys the plugins it finds among the mods' files.
	CivPluginFile Toy(const char* file, const char* id)
	{
		return CivPluginFile(OutFile(file), "", CivPluginKey("", id), id);
	}

	std::vector<CivPluginFile> Toys(const CivPluginFile& first)
	{
		return std::vector<CivPluginFile>(1, first);
	}

	std::vector<CivPluginFile> Toys(const CivPluginFile& first, const CivPluginFile& second)
	{
		std::vector<CivPluginFile> files(1, first);
		files.push_back(second);
		return files;
	}

	CivPluginFile Settings()
	{
		return Toy("toy_settings.dll", "Toy Settings");
	}

	CivChosenSetting Chosen(const char* name, const char* value, const char* plugin = "Toy Settings")
	{
		const CivChosenSetting chosen = {CivPluginKey("", plugin), name, value};
		return chosen;
	}

	const CivPluginSetting* Setting(const char* fileName, const char* name)
	{
		const CivPluginRecord* rec = Find(fileName);
		for (size_t i = 0; rec && i < rec->settings.size(); ++i)
			if (rec->settings[i].info.name == name)
				return &rec->settings[i];
		return 0;
	}

	int PluginIndex(const char* fileName)
	{
		const CivPluginRecord* rec = Find(fileName);
		return rec ? (int)(rec - &CivHostPlugins()[0]) : -1;
	}

	bool UsesHandHook(const char* fileName, int handHook)
	{
		const std::vector<int> plugins = CivHandHookPlugins(handHook);
		return std::find(plugins.begin(), plugins.end(), PluginIndex(fileName)) != plugins.end();
	}

	std::string GameSettingsText()
	{
		std::string text;
		const std::vector<CivOrderEntry> game = CivGameOrder(CivHostPlugins(), CivKeyPairs());
		for (size_t i = 0; i < game.size(); ++i)
			for (size_t j = 0; j < game[i].settings.size(); ++j)
				text += (text.empty() ? "" : " ") + game[i].settings[j].name + "=" + game[i].settings[j].value;
		return text;
	}
}

void TestSettingValues()
{
	StartWithNone();
	CivHostLoadPlugins(Toys(Settings()));
	Check(HasStatus("toy_settings.dll", CIV_PLUGIN_LOADED) && LogHas("[Toy Settings] entry: BIG=1 SMALL=0 STRENGTH=3 PACE=1 TAKER=1 TWIN_A=0 TWIN_B=0"),
		"with nothing chosen, the entry function reads each setting's default, and a choice as its place among the choices");
	Check(LogHas("[Toy Settings] registered: big=0 small=0 taker=0 twinA=0 twinB=0 number=5 unknown=5 handSmall=0 handUnknown=5"),
		"a hook naming an on-or-off setting registers whether the setting is on or off, and one naming another kind of setting or none is refused");
	FakeUnit unit;
	Check(unit.add(2, 3) == 1005, "a hook runs while its setting is on, and one whose setting is off does not");
	Check(!UsesHandHook("toy_settings.dll", CIV_HAND_KEEP_DEAD_SLOT_OPEN), "a hand-placed hook whose setting is off is not added");
	Check(LogHas("Plugin Toy Settings registered a hook for the setting STRENGTH, which is not an on-or-off setting in its description.")
			&& LogHas("Plugin Toy Settings registered a hook for the setting NOPE, which is not an on-or-off setting in its description."),
		"the log names a setting that a hook cannot name");
	Check(LogHas("[Toy Settings] unknown setting read: false, value -7") && LogHas("Plugin Toy Settings read the setting NOPE, which its description does not list."),
		"reading a setting that the description does not list fails, leaves the value as it was, and is logged");
	Check(LogHas("[Toy Settings] Toy Second running: no"), "IsRunning says no for a plugin that is not loaded");

	const CivPluginReportRow row = ReportRow("toy_settings.dll");
	Check(row.settings.size() == 7 && row.settings[0].info.help == "Adds 1000 to every sum." && row.settings[2].info.kind == CIV_SETTING_KIND_NUMBER
			&& row.settings[2].info.minValue == -2 && row.settings[2].info.maxValue == 10 && row.settings[3].info.choices.size() == 3
			&& row.settings[3].info.choices[0].name == "SLOW" && row.settings[3].info.choices[0].label == "Slow" && row.settings[3].value == 1,
		"the Plugins screen's row gives the plugin's settings in the order of its description, with their kinds, ranges, choices, help and values");
	Check(GameSettingsText() == "BIG=on SMALL=off STRENGTH=3 PACE=NORMAL TAKER=on TWIN_A=off TWIN_B=off",
		"a save keeps every setting of the running plugin, on or off, in digits, or by its choice's name");

	CivChosenSettings chosen;
	chosen.push_back(Chosen("BIG", "off"));
	chosen.push_back(Chosen("SMALL", "on"));
	chosen.push_back(Chosen("STRENGTH", "-2"));
	chosen.push_back(Chosen("PACE", "FAST"));
	ClearLog();
	Check(CivHostSetPlugins(Toys(Settings()), CivKeyPairs(), chosen) == CIV_PLUGINS_CHANGED
			&& LogHas("[Toy Settings] entry: BIG=0 SMALL=1 STRENGTH=-2 PACE=2 TAKER=1 TWIN_A=0 TWIN_B=0"),
		"choosing other values loads the plugins again, and the entry function reads the chosen values");
	Check(unit.add(2, 3) == 10005 && UsesHandHook("toy_settings.dll", CIV_HAND_KEEP_DEAD_SLOT_OPEN),
		"the hooks of a setting switched on run, a hand-placed one included, and those of a setting switched off do not");
	Check(CivHostSetPlugins(Toys(Settings()), CivKeyPairs(), chosen) == CIV_PLUGINS_UNCHANGED, "the same choices leave the plugins as they are");
	chosen.push_back(Chosen("TAKER", "on"));
	chosen.push_back(Chosen("BIG", "on", "Toy Second"));
	Check(CivHostSetPlugins(Toys(Settings()), CivKeyPairs(), chosen) == CIV_PLUGINS_UNCHANGED,
		"choosing a setting's default is the same as choosing nothing for it, and a choice for a plugin not in the list changes nothing");

	CivChosenSettings odd;
	odd.push_back(Chosen("BIG", "yes"));
	odd.push_back(Chosen("STRENGTH", "11"));
	odd.push_back(Chosen("PACE", "TURBO"));
	odd.push_back(Chosen("SMALL", "on", "Toy Second"));
	ClearLog();
	CivHostSetPlugins(Toys(Settings()), CivKeyPairs(), odd);
	Check(LogHas("[Toy Settings] entry: BIG=1 SMALL=0 STRENGTH=3 PACE=1 TAKER=1 TWIN_A=0 TWIN_B=0"),
		"a chosen value that the setting cannot take gives its default, and a choice for another plugin's setting of the same name is ignored");
	Check(LogHas("Plugin Toy Settings: \"11\", chosen for its setting STRENGTH, is not a value the setting can take, so it starts at 3.")
			&& LogHas("Plugin Toy Settings: \"TURBO\", chosen for its setting PACE, is not a value the setting can take, so it starts at NORMAL."),
		"the log names a chosen value that a setting cannot take");

	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_second.dll", "Toy Second"), Settings()));
	Check(LogHas("[Toy Settings] Toy Second running: yes"), "IsRunning says yes for a running plugin above, with an empty mod ID meaning its own mod");
	const int settings = PluginIndex("toy_settings.dll");
	Check(CivSettingsIsRunning(settings, "", "toy second") && !CivSettingsIsRunning(settings, "{ELSEWHERE}", "Toy Second"),
		"IsRunning matches a plugin ID ignoring case, and only in the mod it names");
	int value = -7;
	Check(!CivSettingsIsRunning(-1, "", "Toy Second") && !CivSettingsGet(99, "BIG", &value) && value == -7,
		"an index that is no plugin's finds no plugin and reads no setting");
}

void TestSettingsSwitchedOff()
{
	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_take_replace.dll", "Toy Take Replace"), Settings()));
	const CivPluginSetting* taker = Setting("toy_settings.dll", "TAKER");
	Check(HasStatus("toy_settings.dll", CIV_PLUGIN_LOADED) && taker && taker->value == 0 && taker->chosen == 1
			&& Contains(taker->switchedOff, "Toy Take Replace") && Contains(taker->switchedOff, "TakeCity")
			&& ReportRow("toy_settings.dll").problems.empty(),
		"a setting whose replacement a plugin above already replaces is switched off, saying why, and its plugin still loads without a problem");
	const int first = LogIndex("[Toy Settings] entry: BIG=1 SMALL=0 STRENGTH=3 PACE=1 TAKER=1");
	Check(first >= 0 && LogIndex("[Toy Settings] entry: BIG=1 SMALL=0 STRENGTH=3 PACE=1 TAKER=0", first) > first
			&& LogHas("Plugin Toy Settings loads again, with the settings Bazaar switched off."),
		"the plugin loads again, and its entry function then reads the setting as off");
	Check(Contains(GameSettingsText(), "TAKER=off"), "a save keeps a setting that Bazaar switched off as off");

	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_take_replace.dll", "Toy Take Replace"), Toy("toy_settings_taken.dll", "Toy Settings Taken")));
	const CivPluginReportRow taken = ReportRow("toy_settings_taken.dll");
	Check(HasStatus("toy_settings_taken.dll", CIV_PLUGIN_REPLACE_CONFLICT) && Contains(taken.problems, "TakeUnit") && !Contains(taken.problems, "\n"),
		"a plugin that declines once a setting is switched off loads again, and the run with the setting off decides: here it is refused for "
		"a replacement without a setting, and shows that problem once");

	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_take_replace.dll", "Toy Take Replace"), Toy("toy_settings_kept.dll", "Toy Settings Kept")));
	Check(HasStatus("toy_settings_kept.dll", CIV_PLUGIN_STILL_IN_MEMORY) && Contains(ReportRow("toy_settings_kept.dll").problems, "could not be shut down"),
		"a plugin that cannot be shut down to load again after a setting was switched off stays off until Civilization V restarts");

	CivChosenSettings twins;
	twins.push_back(Chosen("TWIN_A", "on"));
	twins.push_back(Chosen("TWIN_B", "on"));
	StartWithNone();
	CivHostLoadPlugins(Toys(Settings()), twins);
	const CivPluginSetting* twinA = Setting("toy_settings.dll", "TWIN_A");
	const CivPluginSetting* twinB = Setting("toy_settings.dll", "TWIN_B");
	FakeUnit unit;
	Check(twinA && twinA->value == 1 && twinB && twinB->value == 0 && Contains(twinB->switchedOff, "Another of this plugin's settings")
			&& unit.Range() == 71,
		"of two settings of one plugin that replace the same function, the one registered second is switched off");

	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_settings_own.dll", "Toy Settings Own")));
	const CivPluginSetting* subtract = Setting("toy_settings_own.dll", "SUBTRACT");
	const CivPluginSetting* countdown = Setting("toy_settings_own.dll", "COUNTDOWN");
	Check(HasStatus("toy_settings_own.dll", CIV_PLUGIN_LOADED) && subtract && subtract->value == 0 && Contains(subtract->switchedOff, "whatever its settings")
			&& countdown && countdown->value == 0 && Contains(countdown->switchedOff, "whatever its settings") && unit.Subtract(5, 1) == 2
			&& unit.Countdown(5) == 3,
		"a setting that replaces a function its plugin also replaces with no setting is switched off, whichever comes first, and the "
		"replacement with no setting is used");
	const CivPluginSetting* scaleA = Setting("toy_settings_own.dll", "SCALE_A");
	const CivPluginSetting* scaleB = Setting("toy_settings_own.dll", "SCALE_B");
	Check(scaleA && scaleA->value == 0 && Contains(scaleA->switchedOff, "whatever its settings") && scaleB && scaleB->value == 0
			&& Contains(scaleB->switchedOff, "whatever its settings") && unit.Scale(3, 2) == 6,
		"two settings that replace a function, and then a replacement of it with no setting: both settings are switched off for the "
		"replacement with no setting, including the one that first gave way to the other setting");
	const CivPluginSetting* half = Setting("toy_settings_own.dll", "HALF");
	const std::string ownProblems = ReportRow("toy_settings_own.dll").problems;
	Check(half && half->value == 1 && half->switchedOff.empty() && unit.Half(10) == 7 && Contains(ownProblems, "Half")
			&& !Contains(ownProblems, "Subtract") && !Contains(ownProblems, "Countdown") && !Contains(ownProblems, "Scale"),
		"a setting that replaces one function twice stays on: its second replacement is refused, as one with no setting would be");

	const CivPluginFile conflict = Toy("toy_settings_conflict.dll", "Toy Settings Conflict");
	StartWithNone();
	CivHostLoadPlugins(Toys(conflict, Toy("toy_second.dll", "Toy Second")));
	const CivPluginSetting* withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(HasStatus("toy_settings_conflict.dll", CIV_PLUGIN_LOADED) && HasStatus("toy_second.dll", CIV_PLUGIN_LOADED) && withSecond
			&& withSecond->value == 0 && Contains(withSecond->switchedOff, "conflicts with Toy Second") && unit.add(1, 1) == 4,
		"a conflict that names a setting switches that setting off when the named plugin is listed below, and neither plugin is refused");
	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_second.dll", "Toy Second"), conflict));
	withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(HasStatus("toy_settings_conflict.dll", CIV_PLUGIN_LOADED) && withSecond && withSecond->value == 0,
		"a conflict that names a setting switches that setting off when the named plugin is listed above");
	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_missing.dll", "Toy Second"), conflict));
	withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(HasStatus("toy_missing.dll", CIV_PLUGIN_FILE_NOT_LOADED) && withSecond && withSecond->value == 1 && withSecond->switchedOff.empty(),
		"a conflict that names a setting leaves the setting on when the named plugin is listed above but does not run");
	StartWithNone();
	CivHostLoadPlugins(Toys(Toy("toy_second.dll", "Toy Second")));
	CivHostLoadPlugins(Toys(conflict));
	withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(withSecond && withSecond->value == 0, "a conflict that names a setting switches that setting off when the named plugin runs from an earlier load");
	StartWithNone();
	CivHostLoadPlugins(Toys(conflict));
	withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(withSecond && withSecond->value == 1 && withSecond->switchedOff.empty() && unit.add(1, 1) == 7,
		"a conflict that names a setting leaves the setting on when the named plugin is not in the list");
	CivChosenSettings off(1, Chosen("WITH_SECOND", "off", "Toy Settings Conflict"));
	StartWithNone();
	CivHostLoadPlugins(Toys(conflict, Toy("toy_second.dll", "Toy Second")), off);
	withSecond = Setting("toy_settings_conflict.dll", "WITH_SECOND");
	Check(withSecond && withSecond->value == 0 && withSecond->switchedOff.empty(), "a setting chosen off is not said to be switched off by Bazaar");
}

void TestSettingText()
{
	CivSettingInfo onOff;
	CivSettingInfo number;
	number.kind = CIV_SETTING_KIND_NUMBER;
	number.minValue = -5;
	number.maxValue = 5;
	CivSettingInfo choice;
	choice.kind = CIV_SETTING_KIND_CHOICE;
	const CivSettingChoice slow = {"SLOW", "Slow"};
	const CivSettingChoice fast = {"FAST", "Fast"};
	choice.choices.push_back(slow);
	choice.choices.push_back(fast);
	int value = 9;
	Check(CivSettingValueOf(onOff, "on", &value) && value == 1 && CivSettingValueOf(onOff, "off", &value) && value == 0
			&& !CivSettingValueOf(onOff, "On", &value) && !CivSettingValueOf(onOff, "1", &value),
		"an on-or-off setting takes only on and off");
	Check(CivSettingValueOf(number, "-5", &value) && value == -5 && !CivSettingValueOf(number, "6", &value) && !CivSettingValueOf(number, "+1", &value)
			&& !CivSettingValueOf(number, "", &value) && !CivSettingValueOf(number, "1.5", &value) && !CivSettingValueOf(number, "99999999999", &value),
		"a number setting takes only digits, after an optional minus sign, within its range");
	Check(CivSettingValueOf(choice, "FAST", &value) && value == 1 && !CivSettingValueOf(choice, "fast", &value),
		"a choice setting takes one of its choices' names, as written");
	Check(CivSettingText(onOff, 1) == "on" && CivSettingText(number, -3) == "-3" && CivSettingText(choice, 0) == "SLOW",
		"a value's text is what the setting takes back");
	const CivChosenSetting chosen = {CivPluginKey("{MOD}", "plugin"), "SPEED", "3"};
	number.name = "SPEED";
	number.defaultValue = 2;
	Check(CivChosenValue(CivChosenSettings(1, chosen), CivPluginKey("{mod}", "PLUGIN"), number) == 3
			&& CivChosenValue(CivChosenSettings(1, chosen), CivPluginKey("{MOD}", "other"), number) == 2,
		"a chosen value is found by its plugin's key, ignoring case, and a setting with none chosen takes its default");
}
