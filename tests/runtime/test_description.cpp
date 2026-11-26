#include "harness.h"

#include "CivHostDescription.h"
#include "CivPluginApi.h"

namespace
{
	bool Reads(const std::string& text, CivPluginDescription* description)
	{
		std::string problem;
		return CivReadDescription(text, description, &problem);
	}

	std::string Problem(const std::string& text)
	{
		CivPluginDescription description;
		std::string problem;
		return CivReadDescription(text, &description, &problem) ? std::string("(read)") : problem;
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
}
