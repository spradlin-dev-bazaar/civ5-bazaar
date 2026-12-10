// Loading plugins, running their hooks, catching their crashes, and sharing memory with them.
#include "harness.h"
#include "fake_engine.h"
#include "CivHooks.h"
#include "CivHostCrash.h"
#include "CivHostHand.h"
#include "CivHostHookList.h"
#include "CivHostHooks.h"
#include "CivHostImage.h"
#include "CivHostPath.h"
#include "CivHostReport.h"
#include "CivHostSaves.h"

#include <dbghelp.h>
#include <malloc.h>
#include <stdio.h>

#include <exception>

namespace
{
	// Mirrors the host's "[plugin name] message" log lines and the toys' LogResult message.
	std::string ResultLine(const char* pluginName, const char* what, int result)
	{
		char line[128];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "[%s] %s %d", pluginName, what, result);
		return line;
	}

	// Mirrors the host's line for a plugin that loaded.
	std::string LoadedLine(const char* pluginName, int major, int minor, int release)
	{
		char line[128];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "Plugin %s 1.0 loaded (built for API %d.%d.%d).", pluginName, major, minor, release);
		return line;
	}

	CivApiNumbers Api(int major, int minor, int release)
	{
		const CivApiNumbers numbers = {major, minor, release};
		return numbers;
	}

	int AfterHookCount(int hookId)
	{
		int count = 0;
		for (const CivHookEntry* e = g_CivHookPoints[hookId].after; e; e = e->next)
			++count;
		return count;
	}

	bool Contains(const std::string& text, const char* part)
	{
		return text.find(part) != std::string::npos;
	}

	// The toy registers a hook and is then declined or refused; toy_second loads after it and doubles add's result.
	void CheckTurnedAwayAfterRegistering(const char* toy, CivPluginStatus status, const char* what)
	{
		const char* const names[] = {toy, "toy_second.dll"};
		StartWith(names);
		FakeUnit unit;
		Check(HasStatus(toy, status), what);
		const std::string name = toy;
		Check(unit.add(2, 3) == 10, (name + ": its hook never runs, and the next plugin's hooks do").c_str());
		Check(AfterHookCount(CivHooks::FakeUnit_add::ID) == 1, (name + ": only the next plugin's hook is registered").c_str());
		Check(!CivHandKeepDeadSlotOpen(1), (name + ": its hand-placed hook never runs").c_str());
	}

	int s_waiting = 0;
	int s_later = 0;

	int RecordTwice(const EXCEPTION_POINTERS* info)
	{
		CivCrashRecord(EXCEPTION_ACCESS_VIOLATION, info, &s_waiting);
		CivCrashRecord(EXCEPTION_ACCESS_VIOLATION, info, &s_later);
		return EXCEPTION_EXECUTE_HANDLER;
	}

	// No C++ objects may live in this frame, or __try is not allowed.
	void CrashRecordedTwice()
	{
		__try
		{
			int* volatile nowhere = 0;
			*nowhere = 1;
		}
		__except (RecordTwice(GetExceptionInformation()))
		{
		}
	}

	struct CrashLoop
	{
		int* target;
		int own;
		int unrecorded;
		int wrong;
	};

	int RecordFor(const EXCEPTION_POINTERS* info, const void* owner)
	{
		CivCrashRecord(EXCEPTION_ACCESS_VIOLATION, info, owner);
		return EXCEPTION_EXECUTE_HANDLER;
	}

	void CrashAt(int* volatile target, const void* owner)
	{
		__try
		{
			*target = 1;
		}
		__except (RecordFor(GetExceptionInformation(), owner))
		{
		}
	}

	HANDLE s_crashTogether = 0;
	volatile LONG s_readyToCrash = 0;

	DWORD WINAPI CrashAndReport(void* p)
	{
		CrashLoop* loop = static_cast<CrashLoop*>(p);
		char own[64];
		_snprintf_s(own, sizeof(own), _TRUNCATE, "  It wrote to address 0x%08X,", (unsigned)(DWORD_PTR)loop->target);
		WaitForSingleObject(s_crashTogether, 5000);
		for (int i = 0; i < 200; ++i)
		{
			CrashAt(loop->target, loop);
			const std::vector<std::string> lines = CivCrashReport(loop);
			if (!lines.empty() && lines[0].find(own) == 0)
				++loop->own;
			else if (lines.size() == 1 && lines[0] == "  The call stack was not recorded, because another crash was still being reported.")
				++loop->unrecorded;
			else
				++loop->wrong;
		}
		return 0;
	}

	bool CrashWithTheOtherThread()
	{
		InterlockedIncrement(&s_readyToCrash);
		WaitForSingleObject(s_crashTogether, 5000);
		int* volatile nowhere = 0;
		*nowhere = 1;
		return true;
	}

	DWORD WINAPI CallFakeUnitTwice(void*)
	{
		FakeUnit::Twice(1);
		return 0;
	}
}

void TestLoading()
{
	const char* const names[] = {"toy_basic.dll", "toy_second.dll", "toy_shapes.dll", "toy_conflict.dll", "toy_newer.dll",
		"toy_major.dll", "toy_no_version.dll", "toy_newer_imports.dll", "toy_older.dll", "toy_later_release.dll", "toy_ordinals.dll", "toy_no_entry.dll",
		"toy_missing.dll", "toy_entry_fault.dll", "toy_load_fails.dll", "toy_64bit.dll", "toy_no_description.dll", "toy_bad_description.dll",
		"toy_long_description.dll"};
	StartWith(names);

	Check(HasStatus("toy_basic.dll", CIV_PLUGIN_LOADED), "a current plugin loads");
	Check(HasStatus("toy_second.dll", CIV_PLUGIN_LOADED), "a second plugin loads beside it");
	Check(HasStatus("toy_newer.dll", CIV_PLUGIN_NEWER_API), "a plugin built for a newer host is refused");
	Check(ReportRow("toy_newer.dll").problems.find("newer Bazaar") != std::string::npos, "the Plugins screen says why a plugin built for a newer host was refused");
	Check(!LogHas("[Toy Newer]"), "a plugin built for a newer host never runs: its version is read from its file");
	Check(HasStatus("toy_major.dll", CIV_PLUGIN_NEWER_API), "a plugin built for a later major version is refused as built for a newer Bazaar");
	Check(!LogHas("[Toy Major]"), "a plugin built for another major version never runs");
	Check(HasStatus("toy_older.dll", CIV_PLUGIN_OLDER_API)
			&& ReportRow("toy_older.dll").problems.find("an older version") != std::string::npos
			&& ReportRow("toy_older.dll").problems.find("Rebuild it with Bazaar") != std::string::npos,
		"a plugin built for an older minor version is refused, and told to rebuild with this version's SDK");
	Check(!LogHas("[Toy Older]"), "a plugin built for an older minor version never runs");
	char needs[128];
	_snprintf_s(needs, sizeof(needs), _TRUNCATE, "it needs Bazaar %d.%d.%d or a later %d.%d release, and this Bazaar is an earlier one.",
		CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR, CIV_HOST_API_RELEASE + 1, CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR);
	Check(HasStatus("toy_later_release.dll", CIV_PLUGIN_NEWER_API), "a plugin built for a later release of this version is refused");
	Check(ReportRow("toy_later_release.dll").problems.find(needs) != std::string::npos,
		"the Plugins screen names the release that a plugin built for a later release needs, read from its file");
	Check(!LogHas("[Toy Later Release]"), "a plugin built for a later release of this version never runs");
	const CivApiNumbers host = Api(0, 6, 3);
	Check(CivApiFitOf(host, Api(0, 6, 3)) == CIV_API_RUNS, "a plugin built for this release runs");
	Check(CivApiFitOf(host, Api(0, 6, 0)) == CIV_API_RUNS, "a plugin built for an earlier release of this version runs");
	Check(CivApiFitOf(host, Api(0, 6, 4)) == CIV_API_LATER_RELEASE, "a plugin built for a later release of this version does not run");
	Check(CivApiFitOf(host, Api(0, 7, 0)) == CIV_API_NEWER_VERSION, "a plugin built for a later minor version does not run, whatever its release");
	Check(CivApiFitOf(Api(0, 9, 0), Api(1, 0, 0)) == CIV_API_NEWER_VERSION, "a plugin built for a later major version does not run");
	Check(CivApiFitOf(host, Api(0, 5, 9)) == CIV_API_OLDER_VERSION, "a plugin built for an earlier minor version does not run, whatever its release");
	Check(CivApiFitOf(Api(1, 1, 0), Api(1, 0, 5)) == CIV_API_OLDER_VERSION, "a plugin built for an earlier version of the same major version does not run");
	Check(CivApiFitOf(Api(1, 0, 0), Api(0, 9, 9)) == CIV_API_OLDER_VERSION, "a plugin built for an earlier major version does not run");
	Check(HasStatus("toy_no_version.dll", CIV_PLUGIN_NO_API_VERSION), "a DLL that does not export its API version is refused if it reaches loading, as when it changed after Bazaar found the plugins");
	Check(ReportRow("toy_no_version.dll").problems.find("which Bazaar") != std::string::npos, "the Plugins screen says the plugin does not say which Bazaar it was built for");
	Check(!LogHas("[Toy No Version]"), "a plugin that does not export its API version never runs");
	Check(HasStatus("toy_newer_imports.dll", CIV_PLUGIN_NEWER_API), "a plugin built for a newer host that uses a function this host lacks is refused by its version, not by a Windows load error");
	const HMODULE unloadable = LoadLibraryExW(CivWide(OutFile("toy_newer_imports.dll")).c_str(), 0, LOAD_WITH_ALTERED_SEARCH_PATH);
	Check(!unloadable, "Windows itself cannot load toy_newer_imports.dll, so only its version could have refused it");
	if (unloadable)
		FreeLibrary(unloadable);
	Check(LogHas(LoadedLine("Toy Basic", CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR, CIV_HOST_API_RELEASE).c_str()),
		"the host reads the version and the release a plugin exports");
	const int* exportedRelease = reinterpret_cast<const int*>(ToyExport("toy_basic.dll", CIV_PLUGIN_API_RELEASE_NAME));
	Check(exportedRelease && *exportedRelease == CIV_HOST_API_RELEASE,
		"CIV_PLUGIN_DESCRIPTION exports the header's release under the name the host reads");
	Check(HasStatus("toy_ordinals.dll", CIV_PLUGIN_LOADED), "a plugin whose exports are numbered out of name order loads: its version is found by name");
	Check(LogHas(LoadedLine("Toy Ordinals", CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR, 0).c_str()),
		"a plugin that exports no release counts as built for the version's first release");
	Check(HasStatus("toy_no_entry.dll", CIV_PLUGIN_NO_ENTRY), "a DLL without the entry point is refused");
	Check(HasStatus("toy_missing.dll", CIV_PLUGIN_FILE_NOT_LOADED), "a file that is gone by the time it loads is reported, not ignored");
	Check(HasStatus("toy_load_fails.dll", CIV_PLUGIN_FILE_NOT_LOADED)
			&& ReportRow("toy_load_fails.dll").problems.find("Windows could not load the file (error 126).") != std::string::npos,
		"a current plugin Windows cannot load, here for a DLL it imports from that is missing, is refused with Windows' error");
	Check(HasStatus("toy_64bit.dll", CIV_PLUGIN_FILE_NOT_LOADED)
			&& ReportRow("toy_64bit.dll").problems.find("It is a 64-bit DLL") != std::string::npos,
		"a 64-bit DLL that reaches loading is refused as one, not as a DLL built for another Bazaar");
	Check(HasStatus("toy_no_description.dll", CIV_PLUGIN_NO_DESCRIPTION)
			&& ReportRow("toy_no_description.dll").problems.find(CIV_PLUGIN_DESCRIPTION_NAME) != std::string::npos,
		"a DLL with no description is refused, and the Plugins screen says it has none");
	Check(HasStatus("toy_bad_description.dll", CIV_PLUGIN_BAD_DESCRIPTION)
			&& ReportRow("toy_bad_description.dll").problems.find("gives its name empty or with an extra tab") != std::string::npos,
		"a plugin whose description gives an empty name is refused, and the Plugins screen says which record is wrong");
	const HMODULE longToy = LoadLibraryExW(CivWide(OutFile("toy_long_description.dll")).c_str(), 0, DONT_RESOLVE_DLL_REFERENCES);
	const char* longText = longToy ? reinterpret_cast<const char*>(GetProcAddress(longToy, CIV_PLUGIN_DESCRIPTION_NAME)) : 0;
	Check(longText && strlen(longText) == CIV_IMAGE_TEXT_LIMIT + 1, "toy_long_description.dll's description is one byte longer than Bazaar reads");
	if (longToy)
		FreeLibrary(longToy);
	char tooLong[64];
	_snprintf_s(tooLong, sizeof(tooLong), _TRUNCATE, "longer than the %d bytes", CIV_IMAGE_TEXT_LIMIT);
	Check(HasStatus("toy_long_description.dll", CIV_PLUGIN_BAD_DESCRIPTION)
			&& ReportRow("toy_long_description.dll").problems.find(tooLong) != std::string::npos,
		"a plugin whose description is longer than Bazaar reads is refused, and the Plugins screen says so");
	Check(!LogHas("a refused description ran"), "a plugin refused for its description never runs");
	std::string longBytes;
	CivReadFile(OutFile("toy_long_description.dll"), &longBytes);
	const size_t longAt = longBytes.find(std::string(CIV_IMAGE_TEXT_LIMIT + 1, 'x') + '\0');
	std::string longest = CIV_PLUGIN_DESCRIPTION_TEXT("Toy Longest", "Toy Longest", "1");
	longest.resize(CIV_IMAGE_TEXT_LIMIT, '\n');
	const std::string longestPath = OutFile("toy_longest_description.dll");
	FILE* longestFile = 0;
	if (longAt != std::string::npos && _wfopen_s(&longestFile, CivWide(longestPath).c_str(), L"wb") == 0 && longestFile)
	{
		longBytes.replace(longAt, CIV_IMAGE_TEXT_LIMIT + 2, longest + std::string(2, '\0'));
		fwrite(longBytes.data(), 1, longBytes.size(), longestFile);
		fclose(longestFile);
	}
	const CivPluginImage longestImage = CivImageReadPlugin(longestPath);
	Check(longestImage.descriptionRead == CIV_EXPORT_FOUND && longestImage.description == longest,
		"a description exactly as long as Bazaar reads is read whole");
	DeleteFileW(CivWide(longestPath).c_str());
	Check(Find("toy_basic.dll") && Find("toy_basic.dll")->name == "Toy Basic" && Find("toy_basic.dll")->version == "1.0"
			&& Find("toy_basic.dll")->pluginId == "Toy Basic",
		"a plugin's name, version and plugin ID come from the description that CIV_PLUGIN_DESCRIPTION writes");
	Check(HasStatus("toy_entry_fault.dll", CIV_PLUGIN_FAULTED_AT_LOAD), "a plugin that faults while loading is refused");
	Check(IsQuarantined("toy_entry_fault.dll"), "a plugin that faults while loading is quarantined");
	Check(LogHas("    #00 toy_entry_fault.dll+0x"), "a plugin that faults while loading has its call stack logged");
	Check(LogHas("  It stopped at toy_entry_fault.dll+0x"), "a fault that touched no memory says only where it stopped");
	Check(HasStatus("toy_conflict.dll", CIV_PLUGIN_REPLACE_CONFLICT), "a plugin replacing a function another plugin already replaces is turned off");
	Check(!IsInMemory("toy_conflict.dll"), "a plugin turned off for replacing a taken function is unloaded");
	Check(LogHas(ResultLine("Toy Conflict", "replace result", CIV_HOOK_REPLACE_TAKEN).c_str()), "the refused plugin is told why");
	Check(LogHas("Toy Basic, higher in the list, already replaces"), "the refusal names the plugin that holds the replacement");
	Check(LogHas("Plugin Toy Conflict: Toy Basic"), "the refusal names the refused plugin, though it is still loading");
	Check(LogHas("[Toy Basic] starting"), "a plugin logging from its entry point is named in the log");
	Check(Call(TOY_FUNCTION("toy_basic.dll", ToyRegisterLate), -1) == CIV_HOOK_NOT_ALLOWED, "registering after loading is refused");
	Check(Call(TOY_FUNCTION("toy_basic.dll", ToyRegisterHandLate), -1) == CIV_HOOK_NOT_ALLOWED, "registering a hand-placed hook after loading is refused");

	const CivPluginReportRow basic = ReportRow("toy_basic.dll");
	Check(!basic.failed && basic.status == "Loaded", "the Plugins screen lists a loaded plugin as Loaded");
	Check(basic.name == "Toy Basic", "the Plugins screen names a loaded plugin by the name it gives");
	Check(basic.problems.empty(), "the Plugins screen shows no problems for a plugin that loaded cleanly");
	const CivPluginReportRow newer = ReportRow("toy_newer.dll");
	Check(newer.failed && newer.status == "Not loaded", "the Plugins screen lists a refused plugin as Not loaded");
	const CivPluginReportRow conflict = ReportRow("toy_conflict.dll");
	Check(conflict.failed && conflict.status == "Not loaded", "the Plugins screen lists a turned-off plugin as Not loaded");
	Check(conflict.problems.find("move it above Toy Basic") != std::string::npos, "a turned-off plugin's row says how to use it instead");
	Check(conflict.problems.find("already replaces FakeUnit::notify(...),") != std::string::npos,
		"a function no other shares its name with is named without its parameters");
	Check(conflict.problems.find("already replaces FakeUnit::Grow(int) const,") != std::string::npos,
		"an overloaded function is named with its parameters, which tell it apart");
	const CivPluginReportRow entryFault = ReportRow("toy_entry_fault.dll");
	Check(entryFault.failed && entryFault.status == "Turned off after a crash", "the Plugins screen lists a plugin that crashed while loading as turned off");
	Check(ReportRow("toy_missing.dll").name == "toy_missing.dll", "the Plugins screen names a plugin by its file until the plugin gives its own name");
}

void TestHooks()
{
	const char* const names[] = {"toy_basic.dll", "toy_second.dll", "toy_conflict.dll", "toy_newer.dll", "toy_major.dll"};
	StartWith(names);
	FakeUnit unit;
	ClearLog();
	Check(unit.add(2, 3) == 210, "after-hooks run in load order ((5 + 100) * 2 = 210)");
	const int basicBefore = LogIndex("[Toy Basic] before add");
	Check(basicBefore >= 0 && basicBefore < LogIndex("[Toy Second] before add"), "before-hooks run in load order");
	const int secondBefore = Call(TOY_FUNCTION("toy_second.dll", ToyBeforeCalls), -1);
	Check(unit.add(13, 1) == 198, "a veto skips the function; its result still passes through the after-hooks");
	Check(Call(TOY_FUNCTION("toy_second.dll", ToyBeforeCalls), -2) == secondBefore, "a veto skips the remaining before-hooks");
	unit.notify(5);
	Check(unit.m_notified == 10, "a replacement runs instead of the original, and can call the original itself");
	Check(unit.Subtract(7, 2) == 50, "the original gets the replacement's arguments in order and returns its result");
	Check(unit.name() == "Hooked Warrior", "an after-hook can change a function's returned reference");
	Check(unit.add(1, 1) == 204, "hooks from refused plugins never run, including the other hooks of a turned-off plugin");
	Check(unit.Grow(1) == 102, "a replacement runs on the overload it was registered for");
	Check(unit.Grow(1, 2) == 3, "a replacement leaves the other overload of the function alone");

	Load("toy_basic.dll");
	Check(HasStatus("toy_basic.dll", CIV_PLUGIN_DUPLICATE), "a plugin listed twice is loaded once");
	Check(unit.add(2, 3) == 210, "the hooks of a plugin listed twice still run once per call");
}

void TestChangedValues()
{
	FakeUnit unit;
	const char* const changeLast[] = {"toy_basic.dll", "toy_change.dll"};
	StartWith(changeLast);
	ClearLog();
	Check(unit.add(2, 3) == 112, "a before-hook's change reaches the function (2 + 10, then Toy Basic's 100)");
	Check(LogIndex("[Toy Change] after add sees a 2 b 10") >= 0, "the after-hooks see the changed value");
	Check(unit.Half(10) == 20, "a before-hook can change a value that the function's definition marks const (40 / 2)");
	Check(unit.Greet("you") == "Hello changed", "a before-hook can change an object passed by value, such as a string");
	const char* const changeFirst[] = {"toy_change.dll", "toy_basic.dll"};
	StartWith(changeFirst);
	ClearLog();
	Check(unit.add(12, 1) == 99, "a before-hook lower in the list sees the change of one above it (Toy Basic vetoes 13)");
	Check(LogIndex("[Toy Change] after add sees a 13 b 1") >= 0, "the after-hooks see the changed value after another plugin's veto");
	const char* const withReplacement[] = {"toy_change.dll", "toy_second.dll"};
	StartWith(withReplacement);
	Check(unit.Subtract(7, 2) == 70, "a replacement gets the values the before-hooks changed ((9 - 2) * 10)");
}

void TestCallRecords()
{
	FakeUnit unit;
	const char* const recordOnly[] = {"toy_record.dll"};
	StartWith(recordOnly);
	Check(unit.add(2, 3) == 5 && LogIndex("[Toy Record] add note 1002 vetoed 0") >= 0,
		"an after-hook gets the note that its plugin's before-hook left on the call, and no veto");
	Check(unit.add(99, 1) == 0 && LogIndex("[Toy Record] add note 1099 vetoed 1") >= 0,
		"a plugin's own after-hook sees its before-hook's veto, and the note that before-hook left");
	Check(unit.Subtract(7, 2) == 5 && LogIndex("[Toy Record] subtract note 3") >= 0,
		"a plugin's two before-hooks on one function share its record, which starts blank");
	Check(unit.Countdown(2) == 2 && LogIndex("[Toy Record] countdown 2 note 3") >= 0,
		"a function that calls itself: the outermost call keeps its own record");
	Check(LogIndex("[Toy Record] countdown 1 note 2") >= 0, "a function that calls itself: the middle call keeps its own record");
	Check(LogIndex("[Toy Record] countdown 0 note 1") >= 0, "a function that calls itself: the innermost call keeps its own record");
	Check(unit.Half(10) == 5 && LogIndex("[Toy Record] half note 0 vetoed 0") >= 0,
		"an after-hook whose plugin has no before-hook on the function gets a blank record, though earlier calls used that stack");
	const char* const basicFirst[] = {"toy_basic.dll", "toy_record.dll"};
	StartWith(basicFirst);
	Check(unit.add(13, 1) == 99 && LogIndex("[Toy Record] add note 0 vetoed 1") >= 0,
		"after another plugin's veto, an after-hook sees the veto and a blank note, since its before-hook never ran");
	const char* const recordFirst[] = {"toy_record.dll", "toy_change.dll"};
	StartWith(recordFirst);
	Check(unit.add(2, 3) == 12 && LogIndex("[Toy Record] add note 1002 vetoed 0") >= 0,
		"a plugin's note is its own: the before-hook of a plugin lower in the list does not overwrite it");
	Check(LogIndex("[Toy Change] after add sees a 2 b 10 note 7") >= 0, "the plugin lower in the list gets its own note too");
	const char* const vetoFirst[] = {"toy_veto.dll", "toy_record.dll"};
	StartWith(vetoFirst);
	const char* const ignored = "Plugin Toy Veto: its before-hook on FakeUnit::name() const returned true to veto the call but left result null.";
	Check(unit.name() == "Warrior" && LogIndex("[Toy Record] name note 5 vetoed 0") >= 0,
		"a veto that leaves a reference result unset does not count: the before-hooks after it run, and the after-hooks see no veto");
	Check(LogIndex("[Toy Record] replacement of name runs") >= 0, "a veto that leaves a reference result unset does not skip the replacement");
	unit.name();
	Check(LogCount(ignored) == 1, "Bazaar logs once, naming the plugin and the function, that it ignored such a veto");
	ClearLog();
	ToyVetoNameWithResultFn* const withResult = TOY_FUNCTION("toy_veto.dll", ToyVetoNameWithResult);
	if (withResult)
		withResult();
	Check(withResult && unit.name() == "Vetoed Warrior" && LogIndex("[Toy Record] name note 0 vetoed 1") >= 0,
		"a veto that sets a reference result counts: the caller gets that object, and the after-hooks see the veto");
	Check(LogIndex("[Toy Record] replacement of name runs") < 0, "a veto that sets a reference result skips the replacement");
	const char* const faultFirst[] = {"toy_fault_before.dll", "toy_record.dll"};
	StartWith(faultFirst);
	Check(unit.add(2, 3) == 5 && LogIndex("[Toy Record] add note 1002 vetoed 0") >= 0,
		"a plugin that crashes in its before-hook leaves the next plugin's record right");
}

void TestShapes()
{
	const char* const names[] = {"toy_shapes.dll"};
	StartWith(names);
	FakeUnit unit;
	Check(FakeUnit::Twice(2) == 1004, "a static member function");
	Check(unit.Scale(5) == 1010, "a declared default argument still applies");
	Check(unit.Level() == 1007, "a const return value");
	Check(unit.Greet("Bob") == "Hello Bob!", "a class passed and returned by value");
	Check(!(unit == unit), "an operator");
	unit.Ignore(1);
	Check(Call(TOY_FUNCTION("toy_shapes.dll", ToyBeforeCalls), 0) == 1, "an unnamed parameter");
	Check(unit.Heal(5) == 1005, "a signature written in two versions, the first one active");
	Check(unit.Range() == 1004, "a signature whose #if closes after another function's signature");
	Check(FakeRules::Bonus(1) == 1002, "a namespace function defined with a qualified name");
	Check(FakeRules::Penalty(1) == 1000, "a qualified signature written in two versions, the second one active");
	Check(UsesHelper(1) == 1011, "a file-local static function");
	Check(CallsUnannounced(1) == 1004, "a function with no earlier declaration and a default argument");
}

void TestQuarantine()
{
	const char* const names[] = {"toy_basic.dll", "toy_second.dll", "toy_fault.dll", "toy_fault_before.dll", "toy_fault_replace.dll"};
	StartWith(names);
	FakeUnit unit;
	const int before = FaultCount();
	// Without the flags a report adds, so a report that leaves them set is caught whatever ran before.
	const DWORD options = SymGetOptions() & ~(SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS);
	SymSetOptions(options);
	const int result = unit.add(2, 3);
	Check(FaultCount() == before + 2 && !LastFaultWhileShuttingDown(),
		"faulting before- and after-hooks are both caught and reported as crashes, not as ones while shutting down");
	Check(CivHostGameMayBeDamaged(), "after a crash in a hook, the game may be damaged");
	Check(SymGetOptions() == options, "a crash report puts back dbghelp's settings, which the game's own crash handling shares");
	Check(result == 210, "the other plugins' hooks still run on the same call");
	Check(IsQuarantined("toy_fault.dll"), "a faulting plugin is quarantined");
	Check(ReportRow("toy_fault.dll").problems.find("Faulted") != std::string::npos, "a quarantined plugin's row gives the fault");
	Check(LogHas("  It read address 0x00000000, at toy_fault.dll+0x"), "the log says what memory the crash touched, and where in the plugin");
	const int top = LogIndex("    #00 toy_fault.dll+0x");
	Check(top >= 0 && LogLine(top).find(" (Explode, toy_plugins.cpp line ") != std::string::npos, "a frame in a plugin built with its .pdb names the function and the source line");
	char caller[64];
	_snprintf_s(caller, sizeof(caller), _TRUNCATE, " (AfterAdd, toy_plugins.cpp line %d)", Call(TOY_FUNCTION("toy_fault.dll", ToyExplodeLine), -1));
	Check(LogLine(top + 1).find("    #01 toy_fault.dll+0x") == 0 && LogLine(top + 1).find(caller) != std::string::npos, "a caller's frame names the line of its call, not the line after it");
	Check(LogLine(top + 2).find("    #02 harness.exe+0x") == 0, "the call stack goes on from the plugin into the code that called it");
	const int unnamed = LogIndex("    #00 toy_fault_before.dll+0x");
	Check(unnamed >= 0 && LogLine(unnamed).find('(') == std::string::npos, "a frame in a plugin without its .pdb names no function, rather than a wrong exported one");
	ClearLog();
	Check(unit.add(2, 3) == 210, "the other plugins' hooks still run once the faulting ones are quarantined");
	Check(!LogHas("Plugin Toy Fault: Faulted") && !LogHas("Plugin Toy Fault Before: Faulted"), "a quarantined plugin's hooks never run again");
	const CivPluginReportRow faulted = ReportRow("toy_fault.dll");
	Check(faulted.failed && faulted.status == "Turned off after a crash", "the Plugins screen lists a quarantined plugin as turned off");

	const int calls = g_levelCalls;
	const int level = unit.Level();
	Check(FaultCount() == before + 3 && !LastFaultWhileShuttingDown(), "a faulting replacement is caught and reported as a crash");
	Check(level == 7 && g_levelCalls == calls + 1, "when a replacement faults, the original runs instead, once");
	Check(unit.Level() == 7 && g_levelCalls == calls + 2, "the original keeps running once the replacement is quarantined");
	Check(FaultCount() == before + 3, "a quarantined replacement does not fault again");
	Check(LogHas("  It ran code at address 0x00000000."), "a call through a null function pointer is logged as running code there");
	const int nowhere = LogIndex("    #00 0x00000000");
	Check(nowhere >= 0 && LogLine(nowhere + 1).find("    #01 toy_fault_replace.dll+0x") == 0, "the call stack of a call through a null pointer starts again at its caller");

	const char* const first[] = {"toy_fault.dll"};
	StartWith(first);
	const HMODULE freed = (HMODULE)Find("toy_fault.dll")->module;
	unit.add(2, 3);
	const char* const second[] = {"toy_overflow.dll"};
	StartWith(second);
	Check(Find("toy_overflow.dll")->module == freed, "the second toy loads where the first one was, so the next check means something");
	unit.Range();
	const int reused = LogIndex("    #00 toy_overflow.dll+0x");
	Check(reused >= 0 && LogLine(reused).find(" (Deeper, toy_plugins.cpp line ") != std::string::npos,
		"a plugin loaded where another was freed is named from its own .pdb, not the freed plugin's");

	// toy_fault_before's crash makes the crash log record the DLL loaded behind Bazaar's back, before it is freed.
	StartWithNone();
	const HMODULE behind = LoadLibraryExW(CivWide(OutFile("toy_fault.dll")).c_str(), 0, LOAD_WITH_ALTERED_SEARCH_PATH);
	const char* const recorder[] = {"toy_fault_before.dll"};
	StartWith(recorder);
	unit.add(2, 3);
	StartWithNone();
	FreeLibrary(behind);
	StartWith(second);
	Check(behind && Find("toy_overflow.dll")->module == behind, "the plugin loads where the DLL freed behind Bazaar's back was");
	unit.Range();
	const int unrecorded = LogIndex("    #00 toy_overflow.dll+0x");
	Check(unrecorded >= 0 && LogLine(unrecorded).find('(') == std::string::npos,
		"a plugin loaded where a DLL was freed behind Bazaar's back names no function, rather than that DLL's");
}

void TestCrashAboveTwoGigabytes()
{
	const char* const names[] = {"toy_fault_high.dll"};
	StartWith(names);
	const HMODULE high = (HMODULE)Find("toy_fault_high.dll")->module;
	Check((DWORD_PTR)high >= 0x80000000, "the toy built to load above 2 GB loads there, so the next checks mean something");
	FakeUnit unit;
	unit.add(2, 3);
	const int top = LogIndex("    #00 toy_fault_high.dll+0x");
	Check(top >= 0 && LogLine(top).find(" (Explode, toy_plugins.cpp line ") != std::string::npos,
		"a frame in a plugin loaded above 2 GB, where the game loads its DLL, names the function and the source line");

	const char* const second[] = {"toy_overflow_high.dll"};
	StartWith(second);
	Check(Find("toy_overflow_high.dll")->module == high, "the second toy loads where the first one was, so the next check means something");
	unit.Range();
	const int reused = LogIndex("    #00 toy_overflow_high.dll+0x");
	Check(reused >= 0 && LogLine(reused).find(" (Deeper, toy_plugins.cpp line ") != std::string::npos,
		"a plugin loaded above 2 GB where another was freed is named from its own .pdb, not the freed plugin's");
}

void TestSamePluginCrashingOnTwoThreads()
{
	const char* const names[] = {"toy_reentrant.dll"};
	StartWith(names);
	ToySetHostCallFn* setHostCall = TOY_FUNCTION("toy_reentrant.dll", ToySetHostCall);
	Check(setHostCall != 0, "the reentrant test plugin can be made to call back into the test");
	if (!setHostCall)
		return;
	s_crashTogether = CreateEvent(0, TRUE, FALSE, 0);
	s_readyToCrash = 0;
	setHostCall(&CrashWithTheOtherThread);
	const int before = FaultCount();
	HANDLE threads[2] = {CreateThread(0, 0, &CallFakeUnitTwice, 0, 0, 0), CreateThread(0, 0, &CallFakeUnitTwice, 0, 0, 0)};
	for (int i = 0; i < 5000 && s_readyToCrash < 2; ++i)
		Sleep(1);
	const bool bothReady = s_readyToCrash == 2;
	SetEvent(s_crashTogether);
	const bool finished = WaitForMultipleObjects(2, threads, TRUE, 10000) == WAIT_OBJECT_0;
	CloseHandle(threads[0]);
	CloseHandle(threads[1]);
	CloseHandle(s_crashTogether);
	setHostCall(0);
	Check(bothReady && finished && LogCount("Plugin Toy Reentrant: Faulted (code 0xC0000005)") == 2,
		"when the same plugin's hooks crash on two threads at the same time, both crashes are logged");
	const CivPluginRecord* record = Find("toy_reentrant.dll");
	Check(FaultCount() == before + 1 && record && record->quarantined && record->problems.size() == 1,
		"the plugin is shut off once, with the crash in its list of problems once");
}

void TestStrings()
{
	const char* const names[] = {"toy_basic.dll"};
	StartWith(names);
	ToyFillStringsFn* fill = TOY_FUNCTION("toy_basic.dll", ToyFillStrings);
	ToyReleaseStringsFn* release = TOY_FUNCTION("toy_basic.dll", ToyReleaseStrings);
	Check(fill && release, "the test plugin's string helpers are present");
	if (!fill || !release)
		return;
	std::string s;
	std::vector<std::string> v;
	fill(s, v);
	Check(s.size() > 40 && v.size() == 2 && v[1].size() == 300, "a plugin fills a string and vector the host owns");
	s += " The host grows it afterwards.";
	v.push_back(std::string(500, 'y'));
	std::string s2(400, 'z');
	std::vector<std::string> v2(3, std::string(100, 'w'));
	release(s2, v2);
	Check(s2.empty() && v2.empty(), "a plugin frees memory the host allocated");
	Check(_heapchk() == _HEAPOK, "the shared heap is intact afterwards");
}

void TestRegistration()
{
	const char* const names[] = {"toy_bad_hooks.dll"};
	StartWith(names);
	Check(LogHas(ResultLine("Toy Bad Hooks", "unknown id", CIV_HOOK_BAD_ID).c_str()), "registering a hook with an unknown id is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "negative id", CIV_HOOK_BAD_ID).c_str()), "registering a hook with a negative id is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "kind past the last", CIV_HOOK_BAD_KIND).c_str()), "registering a hook of a kind past the last is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "negative kind", CIV_HOOK_BAD_KIND).c_str()), "registering a hook of a negative kind is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "no function", CIV_HOOK_BAD_ID).c_str()), "registering a hook with no function is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "hook point that is gone", CIV_HOOK_BAD_ID).c_str()),
		"registering a hook point whose function is gone is refused");
	Check(LogHas("Plugin Toy Bad Hooks asked for hook ") && LogHas("which this Bazaar no longer has"),
		"the log says a plugin asked for a hook point that is gone and needs rebuilding");
	Check(LogHas(ResultLine("Toy Bad Hooks", "an index not its own", CIV_HOOK_NOT_ALLOWED).c_str()),
		"registering a hook under an index not the plugin's own is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "hand-placed hook for an index not its own", CIV_HOOK_NOT_ALLOWED).c_str()),
		"registering a hand-placed hook under an index not the plugin's own is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "second replace", CIV_HOOK_REPLACE_TAKEN).c_str()),
		"a plugin replacing the same function twice has the second replacement refused");
	Check(HasStatus("toy_bad_hooks.dll", CIV_PLUGIN_LOADED), "a plugin whose bad registrations were refused still loads");
	Check(ReportRow("toy_bad_hooks.dll").problems.find("this plugin already replaces it") != std::string::npos,
		"the Plugins screen shows that a plugin's second replacement of one function was refused");
	FakeUnit unit;
	Check(unit.Range() == 500, "a plugin's first replacement of a function still runs after its second was refused");
	Check(unit.add(2, 3) == 5, "refused registrations add no hooks");
	Check(LogHas(ResultLine("Toy Bad Hooks", "hand-placed hook past the last", CIV_HOOK_BAD_ID).c_str()), "registering a hand-placed hook past the last is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "negative hand-placed hook", CIV_HOOK_BAD_ID).c_str()), "registering a negative hand-placed hook is refused");
	Check(LogHas(ResultLine("Toy Bad Hooks", "hand-placed hook with no function", CIV_HOOK_BAD_ID).c_str()), "registering a hand-placed hook with no function is refused");
	Check(!CivHandKeepDeadSlotOpen(1), "refused hand-placed hook registrations add nothing");
}

void TestSameFileNames()
{
	const std::string folder = OutFile("same name");
	const std::string twin = folder + "\\toy_basic.dll";
	CreateDirectoryW(CivWide(folder).c_str(), 0);
	CopyFileW(CivWide(OutFile("toy_second.dll")).c_str(), CivWide(twin).c_str(), FALSE);
	std::vector<CivPluginFile> files;
	files.push_back(CivPluginFile(OutFile("toy_basic.dll"), "{FIRST}"));
	files.push_back(CivPluginFile(twin, "{SECOND}"));
	StartWithNone();
	CivHostLoadPlugins(files);
	const std::vector<CivPluginRecord>& plugins = CivHostPlugins();
	Check(plugins.size() == 2 && plugins[0].status == CIV_PLUGIN_LOADED && plugins[1].status == CIV_PLUGIN_LOADED
			&& plugins[0].name == "Toy Basic" && plugins[1].name == "Toy Second" && plugins[0].module != plugins[1].module,
		"two DLLs with the same file name in two mods both load, each from its own file");
	StartWithNone();
	DeleteFileW(CivWide(twin).c_str());
	RemoveDirectoryW(CivWide(folder).c_str());
}

void TestTurnedAwayAfterRegistering()
{
	CheckTurnedAwayAfterRegistering("toy_decline.dll", CIV_PLUGIN_ENTRY_DECLINED, "a plugin whose entry function declines is not loaded");
	Check(Contains(ReportRow("toy_decline.dll").problems, "Declined"), "the Plugins screen says the plugin declined");
	Check(LogHas("[Toy Decline] shutting down"), "a plugin that declined is shut down");
	Check(!IsInMemory("toy_decline.dll"), "a plugin that declined is released");
	const char* const declined[] = {"toy_decline.dll", "toy_decline_twin.dll"};
	StartWith(declined);
	Check(HasStatus("toy_decline_twin.dll", CIV_PLUGIN_LOADED),
		"a plugin loads below one of the same mod with the same plugin ID that declined, as only a loaded plugin holds its ID");
	CheckTurnedAwayAfterRegistering("toy_late_fault.dll", CIV_PLUGIN_FAULTED_AT_LOAD, "a plugin that faults after registering a hook is refused");
}

void TestTurnedAwayOnceAllLoaded()
{
	const char* const decliner = "toy_decline_all_loaded.dll";
	CheckTurnedAwayAfterRegistering(decliner, CIV_PLUGIN_ENTRY_DECLINED, "a plugin whose CivPluginAllLoaded declines is not loaded");
	Check(ReportRow(decliner).status == CIV_REPORT_NOT_LOADED && Contains(ReportRow(decliner).problems, "once every plugin had loaded"),
		"the Plugins screen says the plugin declined once every plugin had loaded");
	Check(LogHas("[Toy Decline All Loaded] shutting down") && !IsInMemory(decliner), "a plugin that declined then is shut down and released");
	Check(LogHas("[Toy Decline All Loaded] replace result 0") && CivHookReplacer(CivHooks::FakeUnit_notify::ID) == -1,
		"its replacement is removed");
	const int faults = FaultCount();
	CivHostSavePart();
	Check(FaultCount() == faults, "a save does not call the save function of a plugin that declined then");

	const char* const declined[] = {decliner, "toy_depends_on_decliner.dll", "toy_depends_through_decliner.dll", "toy_second.dll"};
	StartWith(declined);
	Check(HasStatus("toy_depends_on_decliner.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED)
			&& Contains(ReportRow("toy_depends_on_decliner.dll").problems, "Toy Decline All Loaded")
			&& !IsInMemory("toy_depends_on_decliner.dll"),
		"a plugin that depends on one that declined then is turned away and released too, and the Plugins screen names the other");
	Check(HasStatus("toy_depends_through_decliner.dll", CIV_PLUGIN_DEPENDENCY_NOT_LOADED)
			&& Contains(ReportRow("toy_depends_through_decliner.dll").problems, "Toy Depends On Decliner")
			&& !IsInMemory("toy_depends_through_decliner.dll"),
		"a plugin that depends on it through another plugin is turned away and released too");
	const int dependentDown = LogIndex("[Toy Depends On Decliner] shutting down");
	const int throughDown = LogIndex("[Toy Depends Through Decliner] shutting down");
	Check(throughDown >= 0 && throughDown < dependentDown && LogIndex("[Toy Decline All Loaded] shutting down", dependentDown) >= 0,
		"the plugins that depend on it shut down before it, the lowest first");
	Check(LogHas("[Toy Depends On Decliner] the decliner's Doubled ran while shutting down"),
		"the shutdown function of a plugin that depends on it can still call a function of it found earlier");
	Check(HasStatus("toy_second.dll", CIV_PLUGIN_LOADED), "a plugin that doesn't depend on it stays loaded");

	const char* const faulted[] = {"toy_fault_all_loaded.dll", "toy_depends_on_faulter.dll", "toy_second.dll"};
	StartWith(faulted);
	FakeUnit unit;
	Check(IsQuarantined("toy_fault_all_loaded.dll") && HasStatus("toy_fault_all_loaded.dll", CIV_PLUGIN_FAULTED_AT_LOAD)
			&& ReportRow("toy_fault_all_loaded.dll").status == CIV_REPORT_TURNED_OFF
			&& Contains(ReportRow("toy_fault_all_loaded.dll").problems, "stopped working while loading"),
		"a plugin that faults in CivPluginAllLoaded is turned off with the words of a crash while loading");
	Check(unit.add(2, 3) == 10 && !CivHandKeepDeadSlotOpen(1), "its hooks never run");
	Check(IsQuarantined("toy_depends_on_faulter.dll") && Contains(ReportRow("toy_depends_on_faulter.dll").problems, "Toy Fault All Loaded"),
		"a plugin that depends on it is turned off too");
	StartWithNone();
}

void TestVetoAndReplace()
{
	const char* const names[] = {"toy_second.dll", "toy_veto.dll"};
	StartWith(names);
	FakeUnit unit;
	Check(unit.Subtract(7, 2) == 50, "a replacement runs when no before-hook vetoes");
	Check(unit.Subtract(99, 1) == 77, "a veto skips the replacement as well as the original, and the call returns the veto's result");
	Check(unit.Scale(99, 3) == 0 && unit.Scale(4, 3) == 12, "a veto that sets no result returns the type's default");
	Check(unit.name() == "Warrior", "a veto that sets no reference result does not count, since a reference can't be empty");
	Check(unit.Greet("veto") == "Vetoed" && unit.Greet("quiet").empty() && unit.Greet("Bob") == "Hello Bob",
		"a function returning a class returns the veto's result, or an empty one when the veto sets none");
}

void TestExceptions()
{
	StartWithNone();
	FakeUnit unit;
	const int original = unit.Range();
	// toy_throw loads first, so its after-hook runs first and toy_shapes' runs after it.
	const char* const names[] = {"toy_throw.dll", "toy_shapes.dll"};
	StartWith(names);
	const int before = FaultCount();
	const int range = unit.Range();
	Check(FaultCount() == before + 1, "a C++ exception thrown out of a plugin hook is caught and reported");
	Check(!std::uncaught_exception(), "no C++ exception is left in flight after the host catches one");
	Check(range == original + 1000, "the hooks after the one that threw still run, on the original's result");
	Check(IsQuarantined("toy_throw.dll"), "the plugin that threw is quarantined");
	Check(ReportRow("toy_throw.dll").problems.find("0xE06D7363") != std::string::npos, "the Plugins screen gives the C++ exception's code");
	const int threw = LogIndex("Plugin Toy Throw: Faulted");
	const int thrower = LogIndex("toy_throw.dll+0x", threw);
	Check(threw >= 0 && thrower > threw && LogLine(thrower).find("    #") == 0, "the call stack of a C++ exception reaches the plugin function that threw it");
	ClearLog();
	Check(unit.Range() == original + 1000, "the other plugin's hook keeps running after the quarantine");
	Check(!LogHas("Plugin Toy Throw: Faulted"), "the hook that threw never runs again");

	const char* const overflowing[] = {"toy_overflow.dll"};
	StartWith(overflowing);
	const int beforeOverflow = FaultCount();
	unit.Range();
	Check(FaultCount() == beforeOverflow + 1 && IsQuarantined("toy_overflow.dll"), "a plugin that runs out of stack is caught and quarantined");
	Check(LogHas("Plugin Toy Overflow: Faulted (code 0xC00000FD)"), "the log gives the stack overflow's code");
	Check(LogHas("    #00 toy_overflow.dll+0x") && LogHas("    #63 toy_overflow.dll+0x"), "a stack overflow's call stack is walked, as far as the frames shown go");
	Check(LogHas("    (more frames not shown)"), "a call stack cut short says so");
	Check(unit.Range() == original, "the game's function keeps working after a plugin's stack overflow");

	CrashRecordedTwice();
	const std::vector<std::string> laterLines = CivCrashReport(&s_later);
	const std::vector<std::string> waitingLines = CivCrashReport(&s_waiting);
	Check(laterLines.size() == 1 && laterLines[0] == "  The call stack was not recorded, because another crash was still being reported.", "a crash during another crash's report says its stack was not recorded");
	Check(waitingLines.size() > 2 && waitingLines[1] == "  Call stack, innermost first, as file+offset:", "the first crash keeps its own record and call stack");
}

void TestCrashesOnTwoThreads()
{
	StartWithNone();
	CrashLoop first = {reinterpret_cast<int*>(0x10), 0, 0, 0};
	CrashLoop second = {reinterpret_cast<int*>(0x20), 0, 0, 0};
	s_crashTogether = CreateEvent(0, TRUE, FALSE, 0);
	HANDLE threads[2] = {CreateThread(0, 0, &CrashAndReport, &first, 0, 0), CreateThread(0, 0, &CrashAndReport, &second, 0, 0)};
	SetEvent(s_crashTogether);
	const bool finished = WaitForMultipleObjects(2, threads, TRUE, 60000) == WAIT_OBJECT_0;
	CloseHandle(threads[0]);
	CloseHandle(threads[1]);
	CloseHandle(s_crashTogether);
	printf("      reports with their own crash %d and %d, not recorded %d and %d, wrong %d and %d\n", first.own, second.own,
		first.unrecorded, second.unrecorded, first.wrong, second.wrong);
	Check(finished && first.wrong == 0 && second.wrong == 0,
		"when two threads, started together, record and report crashes at the same time, each report describes its own thread's crash or says that the crash was not recorded");
	Check(first.own + second.own > 0, "while both threads crash, crashes are still reported with their own call stack");
}
