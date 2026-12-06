// Plugins that depend on, conflict with or fire the same events as others: the load order, refusals before any plugin code
// runs, and turning off a plugin's dependents when it stops working.
#include "harness.h"
#include "fake_engine.h"
#include "CivHooks.h"
#include "CivHostDepends.h"
#include "CivHostReport.h"

namespace
{
	CivFoundPlugin Plugin(const char* id)
	{
		CivFoundPlugin found(CivPluginFile(std::string("C:\\MODS\\Mod\\") + id + ".dll", "{MOD}", CivPluginKey("{MOD}", id)));
		found.file.name = std::string("Toy ") + id;
		return found;
	}

	void Needs(CivFoundPlugin* plugin, const char* id)
	{
		plugin->dependsOn.push_back(CivPluginKey("{MOD}", id));
	}

	std::string Order(const std::vector<CivPlacedPlugin>& sorted)
	{
		std::string order;
		for (size_t i = 0; i < sorted.size(); ++i)
			order += (i ? " " : "") + sorted[i].plugin.file.name.substr(4);
		return order;
	}

	std::vector<CivPlacedPlugin> Sorted(const std::vector<CivFoundPlugin>& found)
	{
		return CivSortByDependencies(CivPlacePlugins(found, std::vector<CivOrderEntry>()));
	}

	bool Contains(const std::string& text, const char* part)
	{
		return text.find(part) != std::string::npos;
	}
}

void TestDependencyOrder()
{
	std::vector<CivFoundPlugin> found;
	found.push_back(Plugin("ui"));
	found.push_back(Plugin("core"));
	found.push_back(Plugin("extra"));
	Needs(&found[0], "core");
	Check(Order(Sorted(found)) == "core ui extra", "a plugin loads after the plugin it depends on, and the rest keep their order");

	found.clear();
	found.push_back(Plugin("c"));
	found.push_back(Plugin("b"));
	found.push_back(Plugin("a"));
	Needs(&found[0], "b");
	Needs(&found[1], "a");
	Check(Order(Sorted(found)) == "a b c", "a chain of dependencies loads from its end");

	found.clear();
	found.push_back(Plugin("a"));
	found.push_back(Plugin("b"));
	found.push_back(Plugin("c"));
	found.push_back(Plugin("z"));
	Needs(&found[0], "b");
	Needs(&found[1], "a");
	Needs(&found[0], "z");
	const std::vector<CivPlacedPlugin> loop = Sorted(found);
	Check(Order(loop) == "z a b c", "plugins that depend on one another keep their order, after what the loop depends on");
	Check(loop.size() == 4 && Contains(loop[1].plugin.note, "Toy b") && Contains(loop[2].plugin.note, "Toy a")
			&& loop[0].plugin.note.empty() && loop[3].plugin.note.empty(),
		"each plugin in a loop gets a note naming the others, and no other plugin gets one");

	found.clear();
	found.push_back(Plugin("x"));
	found.push_back(Plugin("y"));
	found.push_back(Plugin("x"));
	Needs(&found[0], "x");
	Needs(&found[2], "x");
	Needs(&found[1], "ghost");
	const std::vector<CivPlacedPlugin> alone = Sorted(found);
	Check(Order(alone) == "x y x" && alone[0].plugin.note.empty() && alone[2].plugin.note.empty(),
		"a plugin that names itself, even with a second copy of it in the list, or a plugin that isn't there, keeps its place");

	found.clear();
	found.push_back(Plugin("top"));
	found.push_back(Plugin("left"));
	found.push_back(Plugin("right"));
	found.push_back(Plugin("base"));
	Needs(&found[0], "left");
	Needs(&found[0], "right");
	Needs(&found[1], "base");
	Needs(&found[2], "base");
	Check(Order(Sorted(found)) == "base left right top", "two plugins that depend on one plugin both load after it, and a plugin that depends on both after them");

	found.clear();
	found.push_back(Plugin("x"));
	found.push_back(Plugin("a"));
	found.push_back(Plugin("b"));
	Needs(&found[0], "a");
	Needs(&found[1], "b");
	Needs(&found[2], "a");
	const std::vector<CivPlacedPlugin> onLoop = Sorted(found);
	Check(Order(onLoop) == "a b x" && onLoop[2].plugin.note.empty(),
		"a plugin that depends on a loop loads after the whole loop, and gets no note of its own");
}

void TestDependencies()
{
	std::vector<CivPluginFile> both;
	both.push_back(CivPluginFile(OutFile("toy_second.dll"), "{MOD}"));
	both.push_back(CivPluginFile(OutFile("toy_depends.dll"), "{MOD}"));
	StartWithNone();
	CivHostLoadPlugins(both);
	Check(HasStatus("toy_depends.dll", CIV_PLUGIN_LOADED), "a plugin loads below the plugin of its own mod that it depends on");
	const CivPluginRecord* depends = Find("toy_depends.dll");
	Check(depends && depends->dependsOn.size() == 1 && depends->dependsOn[0].modId == "{MOD}" && depends->dependsOn[0].pluginId == "Toy Second",
		"a plugin's record holds what it depends on, with its own mod's ID in place of an empty one");

	const char* const alone[] = {"toy_depends.dll", "toy_depends_missing.dll"};
	StartWith(alone);
	Check(HasStatus("toy_depends.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED)
			&& Contains(ReportRow("toy_depends.dll").problems, "It depends on Toy Second, which is not loaded, so this plugin was not loaded."),
		"a plugin whose dependency is not loaded is refused, and the Plugins screen names the dependency");
	Check(HasStatus("toy_depends_missing.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED)
			&& Contains(ReportRow("toy_depends_missing.dll").problems, "Toy Ghost"),
		"a dependency that no mod holds is named by its plugin ID");

	const char* const conflictBelow[] = {"toy_second.dll", "toy_conflicts.dll"};
	StartWith(conflictBelow);
	Check(HasStatus("toy_second.dll", CIV_PLUGIN_LOADED) && HasStatus("toy_conflicts.dll", CIV_PLUGIN_DECLARED_CONFLICT)
			&& Contains(ReportRow("toy_conflicts.dll").problems, "This plugin named the conflict"),
		"a plugin that says it conflicts with a plugin above it is refused");
	const char* const conflictAbove[] = {"toy_conflicts.dll", "toy_second.dll"};
	StartWith(conflictAbove);
	Check(HasStatus("toy_conflicts.dll", CIV_PLUGIN_LOADED) && HasStatus("toy_second.dll", CIV_PLUGIN_DECLARED_CONFLICT)
			&& Contains(ReportRow("toy_second.dll").problems, "Toy Conflicts named the conflict"),
		"a plugin below one that says the two conflict is refused, and the Plugins screen says which one said so");

	const char* const events[] = {"toy_event.dll", "toy_event_twin.dll", "toy_event_reserved.dll", "toy_basic.dll"};
	StartWith(events);
	Check(HasStatus("toy_event.dll", CIV_PLUGIN_LOADED) && HasStatus("toy_event_twin.dll", CIV_PLUGIN_EVENT_TAKEN)
			&& Contains(ReportRow("toy_event_twin.dll").problems, "ToyEvent"),
		"a plugin that fires an event a plugin above it fires is refused, and the Plugins screen names the event");
	Check(HasStatus("toy_event_reserved.dll", CIV_PLUGIN_EVENT_RESERVED) && Contains(ReportRow("toy_event_reserved.dll").problems, "FakeUnitPromoted"),
		"a plugin that fires an event the game fires is refused");
	Check(LogHas("[Toy Event] a declaring toy ran") && !LogHas("[Toy Event Twin]") && !LogHas("[Toy Event Reserved]"),
		"a plugin refused for its events never runs, while the one that owns the event does");
	const CivPluginRecord* basic = Find("toy_basic.dll");
	Check(basic && basic->events == std::vector<std::string>(1, "ToyBasicFired") && HasStatus("toy_basic.dll", CIV_PLUGIN_LOADED),
		"a record written after CIV_PLUGIN_DESCRIPTION reaches the plugin's record");

	const char* const loop[] = {"toy_loop_a.dll", "toy_loop_b.dll"};
	StartWith(loop);
	Check(HasStatus("toy_loop_a.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED) && HasStatus("toy_loop_b.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED),
		"plugins that depend on one another in a loop are all refused, as the Plugins screen's note says");

	std::vector<CivPluginFile> crashing;
	crashing.push_back(CivPluginFile(OutFile("toy_values.dll"), "{VALUES}"));
	crashing.push_back(CivPluginFile(OutFile("toy_depends_calls_crash.dll"), "{VALUES}"));
	StartWithNone();
	CivHostLoadPlugins(crashing);
	const CivPluginRecord* values = Find("toy_values.dll");
	Check(values && values->quarantined && HasStatus("toy_depends_calls_crash.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED),
		"a plugin whose dependency stops working while the plugin's entry function runs is refused, not kept");
	StartWithNone();
}

void TestDependentsTurnedOff()
{
	const char* const names[] = {"toy_fault.dll", "toy_depends_on_fault.dll", "toy_depends_on_dependent.dll", "toy_second.dll"};
	StartWith(names);
	Check(HasStatus("toy_depends_on_dependent.dll", CIV_PLUGIN_LOADED), "a plugin loads below the plugin it depends on");
	FakeUnit unit;
	unit.add(2, 3);
	const CivPluginRecord* dependent = Find("toy_depends_on_fault.dll");
	Check(dependent && dependent->quarantined && ReportRow("toy_depends_on_fault.dll").status == CIV_REPORT_TURNED_OFF
			&& Contains(ReportRow("toy_depends_on_fault.dll").problems, "Toy Fault"),
		"when a plugin stops working, a plugin that depends on it is turned off too, and the Plugins screen names the one that stopped");
	const CivPluginRecord* further = Find("toy_depends_on_dependent.dll");
	Check(further && further->quarantined && Contains(ReportRow("toy_depends_on_dependent.dll").problems, "Toy Depends On Fault"),
		"a plugin that depends on the stopped plugin through another is turned off too");
	const CivPluginRecord* second = Find("toy_second.dll");
	Check(second && !second->quarantined, "a plugin that doesn't depend on it keeps running");
	StartWithNone();
}
