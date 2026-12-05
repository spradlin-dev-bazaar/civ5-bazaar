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
