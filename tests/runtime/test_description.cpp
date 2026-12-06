#include "harness.h"

#include "CivHostDescription.h"
#include "CivPluginApi.h"

namespace
{
	bool Reads(const std::string& text, CivPluginDescription* description)
	{
		std::string problem;
		return CivReadDescription(text, "{MINE}", description, &problem);
	}

	std::string Problem(const std::string& text)
	{
		CivPluginDescription description;
		std::string problem;
		return CivReadDescription(text, "{MINE}", &description, &problem) ? std::string("(read)") : problem;
	}
}

void TestDescriptions()
{
	CivPluginDescription d;
	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("core", "My Port: Core", "1.2"), &d) && d.id == "core" && d.name == "My Port: Core"
			&& d.version == "1.2",
		"the description that CIV_PLUGIN_DESCRIPTION writes reads back as its ID, name and version");
	Check(Reads("id\tcore\nname\tCore\nversion\t\n", &d) && d.version.empty(), "a description may give an empty version");
	Check(Reads("id\tcore\nlater\tsomething\tnew\nname\tCore\nversion\t1\n", &d) && d.name == "Core",
		"a record of a kind Bazaar does not know is skipped");
	Check(Reads("id\tcore\n\nname\tCore\nversion\t1\n\n", &d) && d.name == "Core", "an empty line is skipped");
	Check(Problem("id\tcore\nname\tMy Port\nCore\nversion\t1\n") == "has a line with text but no tab",
		"a name that holds a line break is refused, not cut short");
	Check(Problem("name\tCore\nversion\t1\n") == "gives no id", "a description without an ID is refused, naming the missing record");
	Check(Problem("id\tcore\nname\tCore\nname\tOther\nversion\t1\n") == "gives its name twice",
		"a description that gives its name twice is refused");
	Check(Problem("id\t\nname\tCore\nversion\t1\n") == "gives its id empty or with an extra tab", "a description with an empty ID is refused");
	Check(Problem("id\tcore\nname\tMy\tCore\nversion\t1\n") == "gives its name empty or with an extra tab", "a name that holds a tab is refused");

	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1") CIV_DEPENDS_ON("", "core") CIV_DEPENDS_ON("{OTHER}", "base")
				  CIV_CONFLICTS_WITH("{OTHER}", "stacking") CIV_FIRES_EVENT("UnitsPromoted"), &d)
			&& d.dependsOn.size() == 2 && d.dependsOn[0].pluginId == "core" && d.dependsOn[1].modId == "{OTHER}"
			&& d.conflictsWith.size() == 1 && d.conflictsWith[0].pluginId == "stacking" && d.events == std::vector<std::string>(1, "UnitsPromoted"),
		"the records that CIV_DEPENDS_ON, CIV_CONFLICTS_WITH and CIV_FIRES_EVENT write read back, each as often as it is given");
	Check(d.dependsOn.size() == 2 && d.conflictsWith.size() == 1 && d.dependsOn[0].modId == "{MINE}" && d.dependsOn[1].modId == "{OTHER}"
			&& d.conflictsWith[0].modId == "{OTHER}",
		"an empty mod ID in a record names the describing plugin's own mod, and any other stays as it is");
	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1") CIV_CONFLICTS_WITH("", "stacking"), &d) && d.conflictsWith.size() == 1
			&& d.conflictsWith[0].modId == "{MINE}",
		"a conflict record with an empty mod ID names the describing plugin's own mod");
	Check(Reads("id\tcore\nname\tCore\nversion\t1\n", &d) && d.dependsOn.empty() && d.events.empty(),
		"a description read into a description that held records leaves none of them");
	const char* const head = "id\tunits\nname\tUnits\nversion\t1\n";
	Check(Problem(std::string(head) + "depends\t{OTHER}\t\n") == "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
		"a dependency without a plugin ID is refused");
	Check(Problem(std::string(head) + "depends\t\tcore\textra\n") == "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
		"a dependency with an extra field is refused");
	Check(Problem("id\tcore\nname\tCore\nversion\t1\tx\n") == "gives its version empty or with an extra tab",
		"a version that holds a tab is refused");
	Check(Problem(std::string(head) + "conflicts\tstacking\n") == "gives a conflicts record that has no plugin ID, or that is missing a field or has an extra field",
		"a conflict with a field missing is refused");
	Check(Problem(std::string(head) + "event\tA\tB\n") == "gives an event record that has no name, or that holds an extra tab",
		"an event record with an extra tab is refused");
	Check(Problem(std::string(head) + "event\t\n") == "gives an event record that has no name, or that holds an extra tab",
		"an event record with no name is refused");
}

#define TOY_STRENGTH 4
#define TOY_ON true

void TestSettingDescriptions()
{
	CivPluginDescription d;
	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1") CIV_SETTING_ON_OFF("BIG", "Big units", TOY_ON, "Units grow.")
				  CIV_SETTING_NUMBER("STRENGTH", "Strength", TOY_STRENGTH, -3, 10, "") CIV_SETTING_CHOICE("PACE", "Pace", "FAST", "How fast.")
					  CIV_CHOICE("PACE", "SLOW", "Slow") CIV_CHOICE("PACE", "FAST", "Fast") CIV_CONFLICTS_WITH_SETTING("{OTHER}", "giants", "BIG"),
			  &d)
			&& d.settings.size() == 3,
		"the records that the setting macros write read back, one setting for each");
	Check(d.settings.size() == 3 && d.settings[0].name == "BIG" && d.settings[0].kind == CIV_SETTING_KIND_ON_OFF && d.settings[0].label == "Big units"
			&& d.settings[0].help == "Units grow." && d.settings[0].defaultValue == 1,
		"an on-or-off setting reads back with its name, label, help and starting value, from a constant too");
	Check(d.settings.size() == 3 && d.settings[1].kind == CIV_SETTING_KIND_NUMBER && d.settings[1].defaultValue == 4 && d.settings[1].minValue == -3
			&& d.settings[1].maxValue == 10 && d.settings[1].help.empty(),
		"a number setting reads back with its starting value, from a constant too, its lowest, which may be negative, its highest, and empty help");
	Check(d.settings.size() == 3 && d.settings[2].kind == CIV_SETTING_KIND_CHOICE && d.settings[2].choices.size() == 2
			&& d.settings[2].choices[1].name == "FAST" && d.settings[2].choices[1].label == "Fast" && d.settings[2].defaultValue == 1
			&& d.settings[2].minValue == 0 && d.settings[2].maxValue == 1,
		"a choice setting reads back with its choices in the order given, and its starting choice as its place among them");
	Check(d.conflictsWith.size() == 1 && d.conflictsWith[0].pluginId == "giants" && d.conflictsWith[0].setting == "BIG",
		"a conflict that names a setting keeps the setting's name");
	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1") CIV_CHOICE("PACE", "SLOW", "Slow") CIV_SETTING_CHOICE("PACE", "Pace", "SLOW", ""), &d)
			&& d.settings.size() == 1 && d.settings[0].choices.size() == 1,
		"a choice may come before its setting");
	Check(Reads(CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1") CIV_CONFLICTS_WITH("", "giants"), &d) && d.conflictsWith.size() == 1
			&& d.conflictsWith[0].setting.empty(),
		"a conflict that names no setting is for the whole plugin");

	const std::string head = CIV_PLUGIN_DESCRIPTION_TEXT("units", "Units", "1");
	const std::string onOff = CIV_SETTING_ON_OFF("BIG", "Big", true, "");
	Check(Problem(head + CIV_SETTING_ON_OFF("BIG UNITS", "Big", true, "")) == "gives a setting whose name is empty or holds a character other than a letter, a digit or an underscore",
		"a setting whose name holds a space is refused");
	Check(Problem(head + "setting\tBIG\tslider\tBig\t\t1\n") == "gives the setting BIG a kind other than on-off, number or choice",
		"a setting of an unknown kind is refused");
	Check(Problem(head + CIV_SETTING_ON_OFF("BIG", "", true, "")) == "gives the setting BIG with no label, or with a field missing or an extra field",
		"a setting with no label is refused");
	Check(Problem(head + "setting\tBIG\tnumber\tBig\t\t1\t0\n") == "gives the setting BIG with no label, or with a field missing or an extra field",
		"a number setting without its highest is refused");
	Check(Problem(head + CIV_SETTING_ON_OFF("BIG", "Big", 1, "")) == "gives the on-or-off setting BIG a starting value other than true or false",
		"an on-or-off setting that starts at 1 rather than true is refused");
	Check(Problem(head + CIV_SETTING_NUMBER("STRENGTH", "Strength", 2 * 3, 0, 10, "")) == "gives the number setting STRENGTH a value, lowest or highest that is not a whole number written in digits",
		"a number setting whose value is a sum rather than digits is refused");
	Check(Problem(head + CIV_SETTING_NUMBER("STRENGTH", "Strength", 11, 0, 10, "")) == "gives the number setting STRENGTH a starting value outside its lowest and highest",
		"a number setting that starts above its highest is refused");
	Check(Problem(head + CIV_SETTING_NUMBER("STRENGTH", "Strength", 5, 10, 0, "")) == "gives the number setting STRENGTH a starting value outside its lowest and highest",
		"a number setting whose lowest is above its highest is refused");
	Check(Problem(head + onOff + CIV_SETTING_NUMBER("BIG", "Big", 1, 0, 2, "")) == "gives the setting BIG twice", "two settings with one name are refused");
	Check(Problem(head + CIV_CHOICE("PACE", "SLOW", "Slow")) == "gives the choice SLOW to PACE, which is not a choice setting it gives",
		"a choice for a setting the description does not give is refused");
	Check(Problem(head + onOff + CIV_CHOICE("BIG", "SLOW", "Slow")) == "gives the choice SLOW to BIG, which is not a choice setting it gives",
		"a choice for an on-or-off setting is refused");
	Check(Problem(head + CIV_SETTING_CHOICE("PACE", "Pace", "SLOW", "") CIV_CHOICE("PACE", "SLOW", "Slow") CIV_CHOICE("PACE", "SLOW", "Slower")) == "gives the setting PACE the choice SLOW twice",
		"a setting with two choices of one name is refused");
	Check(Problem(head + CIV_SETTING_CHOICE("PACE", "Pace", "SLOW", "")) == "gives the choice setting PACE a starting choice that is not one of its choices",
		"a choice setting with no choices is refused");
	Check(Problem(head + CIV_SETTING_CHOICE("PACE", "Pace", "TURBO", "") CIV_CHOICE("PACE", "SLOW", "Slow")) == "gives the choice setting PACE a starting choice that is not one of its choices",
		"a choice setting whose starting choice is not one of its choices is refused");
	Check(Problem(head + CIV_CHOICE("PACE", "", "Slow")) == "gives a choice record whose name is empty or holds a character other than a letter, a digit or an underscore, or that has no label, or a field missing or an extra field",
		"a choice with no name is refused");
	Check(Problem(head + CIV_CONFLICTS_WITH_SETTING("", "giants", "SMALL")) == "names SMALL in a conflict, which is not an on-or-off setting it gives",
		"a conflict that names a setting the description does not give is refused");
	Check(Problem(head + CIV_SETTING_NUMBER("SIZE", "Size", 1, 0, 2, "") CIV_CONFLICTS_WITH_SETTING("", "giants", "SIZE")) == "names SIZE in a conflict, which is not an on-or-off setting it gives",
		"a conflict that names a number setting is refused");
	Check(Problem(head + "conflicts\t\tgiants\t\n") == "gives a conflicts record that has no plugin ID, or that is missing a field or has an extra field",
		"a conflict with an empty setting field is refused");
	Check(Problem(head + "depends\t\tcore\tBIG\n") == "gives a depends record that has no plugin ID, or that is missing a field or has an extra field",
		"a dependency cannot name a setting");
}
