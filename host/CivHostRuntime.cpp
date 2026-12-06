#include "CivHostCalls.h"
#include "CivHostConflicts.h"
#include "CivHostCrash.h"
#include "CivHostDescription.h"
#include "CivHostFunctions.h"
#include "CivHostHookList.h"
#include "CivHostImage.h"
#include "CivHostPath.h"
#include "CivHostRegister.h"
#include "CivHostReport.h"
#include "CivHostRuntime.h"
#include "CivHostSettings.h"
#include "CivHostValues.h"

#include <windows.h>
#include <algorithm>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace
{
	struct KeptPlugin
	{
		std::string path;
		std::string name;
	};

	std::vector<CivPluginRecord> s_plugins;
	std::vector<KeptPlugin> s_kept;
	CivHostLogSink s_logSink = 0;
	unsigned int s_lastSerial = 0;
	// While CivHostLoadPlugins runs: the plugins it was given and the values chosen for their settings.
	const std::vector<CivPluginFile>* s_loadingFiles = 0;
	size_t s_firstBelow = 0;
	const CivChosenSettings* s_chosen = 0;

	// A plugin whose shutdown faulted, or that still has a thread inside its DLL, may still have code
	// referenced elsewhere, so the DLL stays loaded and the plugin stays refused until Civilization V restarts.
	void Unload(int plugin)
	{
		const bool clean = CivCallsShutDown(plugin);
		CivPluginRecord& rec = s_plugins[plugin];
		const bool threadLeft = clean && CivImageThreadInside((HMODULE)rec.module);
		if (clean && !threadLeft)
		{
			CivCrashForgetModule((HMODULE)rec.module);
			FreeLibrary((HMODULE)rec.module);
			CivRegisterFreeHostInfo(rec.host);
			CivHostLog("Plugin %s unloaded.", rec.name.c_str());
		}
		else
		{
			rec.host->pluginIndex = -1;
			KeptPlugin kept = { rec.path, rec.name };
			s_kept.push_back(kept);
			if (threadLeft)
				CivHostLog("Plugin %s stays in memory because one of its threads is still running.", rec.name.c_str());
			else
				CivHostLog("Plugin %s stays in memory because its shutdown function faulted.", rec.name.c_str());
		}
		rec.module = 0;
		rec.host = 0;
	}

	void Refuse(CivPluginRecord& rec, CivPluginStatus status, const std::string& problem)
	{
		rec.status = status;
		CivHostAddAndLog(rec, rec.problems, problem);
	}

	bool ListedAbove(int plugin)
	{
		for (int i = 0; i < plugin; ++i)
			if (CivSameText(s_plugins[i].path, s_plugins[plugin].path))
				return true;
		return false;
	}

	const KeptPlugin* KeptInMemory(const std::string& path)
	{
		for (size_t i = 0; i < s_kept.size(); ++i)
			if (CivSameText(s_kept[i].path, path))
				return &s_kept[i];
		return 0;
	}

	bool RefusedForApiVersion(CivPluginRecord& rec, const CivPluginImage& image)
	{
		if (image.versionRead == CIV_EXPORT_NOT_OPENED)
		{
			Refuse(rec, CIV_PLUGIN_FILE_NOT_LOADED, CivHostFormat("Windows could not open the file (error %lu).", image.openError));
			return true;
		}
		if (image.versionRead == CIV_EXPORT_64_BIT)
		{
			Refuse(rec, CIV_PLUGIN_FILE_NOT_LOADED, "It is a 64-bit DLL, and Civilization V can only load 32-bit ones.");
			return true;
		}
		if (image.versionRead == CIV_EXPORT_MISSING)
		{
			Refuse(rec, CIV_PLUGIN_NO_API_VERSION, "The file does not say which Bazaar it was built for (it has no "
				CIV_PLUGIN_API_VERSION_NAME "), so it was built for an older Bazaar or is not a plugin.");
			return true;
		}
		const CivApiVersion& built = image.built;
		const int builtRelease = image.builtRelease;
		rec.builtApiMajor = built.major;
		rec.builtApiMinor = built.minor;
		rec.builtApiRelease = builtRelease;
		const CivApiNumbers hostApi = {CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR, CIV_HOST_API_RELEASE};
		const CivApiNumbers builtApi = {built.major, built.minor, builtRelease};
		switch (CivApiFitOf(hostApi, builtApi))
		{
		case CIV_API_RUNS:
			return false;
		case CIV_API_NEWER_VERSION:
			Refuse(rec, CIV_PLUGIN_NEWER_API, CivHostFormat("Built for a newer Bazaar (API %d.%d); this Bazaar is API %d.%d.",
				built.major, built.minor, CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR));
			break;
		case CIV_API_LATER_RELEASE:
			Refuse(rec, CIV_PLUGIN_NEWER_API, CivHostFormat("Built for a newer Bazaar: it needs Bazaar %d.%d.%d or a later %d.%d release, "
				"and this Bazaar is an earlier one.", built.major, built.minor, builtRelease, built.major, built.minor));
			break;
		case CIV_API_OLDER_VERSION:
		default:
			Refuse(rec, CIV_PLUGIN_OLDER_API, CivHostFormat("Built for Bazaar API %d.%d, an older version, which this Bazaar (API %d.%d) "
				"cannot run. Rebuild it with Bazaar %d.%d's SDK.", built.major, built.minor, CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR,
				CIV_HOST_API_MAJOR, CIV_HOST_API_MINOR));
		}
		return true;
	}

	bool RefusedForDescription(CivPluginRecord& rec, const CivPluginImage& image, CivPluginDescription* description)
	{
		if (image.descriptionRead == CIV_EXPORT_TOO_LONG)
		{
			Refuse(rec, CIV_PLUGIN_BAD_DESCRIPTION, CivHostFormat("Its description is longer than the %d bytes that Bazaar reads.",
				CIV_IMAGE_TEXT_LIMIT));
			return true;
		}
		if (image.descriptionRead != CIV_EXPORT_FOUND)
		{
			Refuse(rec, CIV_PLUGIN_NO_DESCRIPTION, "The file has no description, because it exports no " CIV_PLUGIN_DESCRIPTION_NAME
				". It was probably built for an older Bazaar, or it is not a plugin.");
			return true;
		}
		std::string problem;
		if (!CivReadDescription(image.description, rec.modId, description, &problem))
		{
			Refuse(rec, CIV_PLUGIN_BAD_DESCRIPTION, "Bazaar could not read its description, which " + problem + ".");
			return true;
		}
		return false;
	}

	void ChooseSettings(CivPluginRecord& rec, const std::vector<CivSettingInfo>& infos)
	{
		const std::string key = CivPluginKey(rec.modId, rec.pluginId);
		for (size_t i = 0; i < infos.size(); ++i)
		{
			CivPluginSetting setting;
			setting.info = infos[i];
			setting.chosen = CivChosenValue(*s_chosen, key, infos[i]);
			setting.value = setting.chosen;
			rec.settings.push_back(setting);
			const std::string* text = CivChosenText(*s_chosen, key, infos[i].name);
			int value = 0;
			if (text && !CivSettingValueOf(infos[i], *text, &value))
				CivHostLog("Plugin %s: \"%s\", chosen for its setting %s, is not a value the setting can take, so it starts at %s.", rec.name.c_str(),
					text->c_str(), infos[i].name.c_str(), CivSettingText(infos[i], setting.chosen).c_str());
		}
	}

	void Describe(CivPluginRecord& rec, const CivPluginDescription& description)
	{
		rec.name = description.name;
		rec.version = description.version;
		rec.pluginId = description.id;
		rec.dependsOn = description.dependsOn;
		rec.declaredConflicts = description.conflictsWith;
		rec.events = description.events;
		ChooseSettings(rec, description.settings);
	}

	// A plugin above counts only if it runs; one below has not loaded yet, so it counts if it is listed.
	std::string ConflictingPlugin(const CivPluginRef& ref)
	{
		for (size_t i = 0; i < s_plugins.size(); ++i)
			if (CivHostRunning(s_plugins[i]) && CivSameSaveKey(s_plugins[i], ref.modId, ref.pluginId))
				return s_plugins[i].name;
		const std::string key = CivPluginKey(ref.modId, ref.pluginId);
		for (size_t f = s_firstBelow; f < s_loadingFiles->size(); ++f)
			if (CivSameText((*s_loadingFiles)[f].key, key))
				return (*s_loadingFiles)[f].name;
		return std::string();
	}

	void SwitchOffConflictingSettings(int plugin)
	{
		const CivPluginRecord& rec = s_plugins[plugin];
		for (size_t c = 0; c < rec.declaredConflicts.size(); ++c)
		{
			const CivPluginRef& ref = rec.declaredConflicts[c];
			if (ref.setting.empty() || CivSameSaveKey(rec, ref.modId, ref.pluginId))
				continue;
			const std::string named = ConflictingPlugin(ref);
			if (!named.empty())
				CivSettingsSwitchOff(plugin, CivSettingsOnOffIndex(plugin, ref.setting.c_str()),
					CivHostFormat("This plugin says that this setting conflicts with %s, which is in this game.", named.c_str()));
		}
	}

	bool RefusedForTakenId(int plugin)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		for (int i = 0; i < plugin; ++i)
		{
			const CivPluginRecord& other = s_plugins[i];
			if (other.status != CIV_PLUGIN_LOADED || !CivSameSaveKey(other, rec.modId, rec.pluginId))
				continue;
			Refuse(rec, CIV_PLUGIN_ID_TAKEN, CivHostFormat("%s, higher in the list, comes from the same mod and has the plugin ID \"%s\" "
				"too, so this plugin was not loaded. Each plugin of a mod needs a plugin ID of its own. Ask the mod's author to give the "
				"two plugins different plugin IDs.", other.name.c_str(), rec.pluginId.c_str()));
			return true;
		}
		return false;
	}

	bool DependsOn(const CivPluginRecord& rec, const CivPluginRecord& other)
	{
		for (size_t d = 0; d < rec.dependsOn.size(); ++d)
			if (CivSameSaveKey(other, rec.dependsOn[d].modId, rec.dependsOn[d].pluginId))
				return true;
		return false;
	}

	std::string NotLoadedDependencyText(const std::string& name)
	{
		return CivHostFormat("It depends on %s, which is not loaded, so this plugin was not loaded.", name.c_str());
	}

	// Authors' copies of the in-game checker find load crashes by these words; see Quarantine in CivHostCalls.cpp.
	std::string LoadCrashText(unsigned int code)
	{
		return CivHostFormat("It stopped working while loading (code 0x%08X) and was turned off until you return to the main menu.", code);
	}

	// Plugins load after the plugins they depend on, so a dependency that is not running above this plugin will not run.
	bool RefusedForMissingDependency(int plugin)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		for (size_t d = 0; d < rec.dependsOn.size(); ++d)
		{
			const CivPluginRef& needed = rec.dependsOn[d];
			if (CivSameSaveKey(rec, needed.modId, needed.pluginId))
				continue;
			std::string name = needed.pluginId;
			bool running = false;
			for (int i = 0; i < plugin && !running; ++i)
			{
				if (!CivSameSaveKey(s_plugins[i], needed.modId, needed.pluginId))
					continue;
				name = s_plugins[i].name;
				running = CivHostRunning(s_plugins[i]);
			}
			if (running)
				continue;
			Refuse(rec, CIV_PLUGIN_DEPENDENCY_NOT_LOADED, NotLoadedDependencyText(name));
			return true;
		}
		return false;
	}

	bool RefusedForDeclaredConflict(int plugin)
	{
		CivPluginStatus status = CIV_PLUGIN_LOADED;
		const std::string problem = CivConflictsDeclared(plugin, &status);
		if (problem.empty())
			return false;
		Refuse(s_plugins[plugin], status, problem);
		return true;
	}

	int AddRecord(const CivPluginFile& file)
	{
		CivPluginRecord rec;
		rec.path = CivFullPath(file.path);
		rec.modId = file.modId;
		rec.key = file.key;
		rec.name = CivFileName(rec.path);
		rec.serial = ++s_lastSerial;
		s_plugins.push_back(rec);
		return (int)s_plugins.size() - 1;
	}

	// Nothing here may run the plugin's code: a refused plugin must never run.
	bool RefusedBeforeLoading(int plugin)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		if (ListedAbove(plugin))
		{
			Refuse(rec, CIV_PLUGIN_DUPLICATE, "It is listed more than once, so this listing was skipped.");
			return true;
		}
		if (const KeptPlugin* kept = KeptInMemory(rec.path))
		{
			rec.name = kept->name;
			Refuse(rec, CIV_PLUGIN_STILL_IN_MEMORY, "It could not be shut down safely earlier, so it stays off until you restart Civilization V.");
			return true;
		}
		const CivPluginImage image = CivImageReadPlugin(rec.path);
		CivPluginDescription description;
		if (RefusedForApiVersion(rec, image) || RefusedForDescription(rec, image, &description))
			return true;
		Describe(rec, description);
		if (RefusedForTakenId(plugin) || RefusedForMissingDependency(plugin) || RefusedForDeclaredConflict(plugin))
			return true;
		SwitchOffConflictingSettings(plugin);
		return false;
	}

	enum EntryOutcome
	{
		ENTRY_REFUSED,
		ENTRY_ACCEPTED,
		// It had a setting switched off while its entry function ran, so it was unloaded to run that function again.
		ENTRY_AGAIN,
	};

	// Unless the plugin is accepted, what it registered was discarded.
	EntryOutcome RunEntry(int plugin)
	{
		// Held across the entry function: nothing a plugin can call while it loads adds or removes a record.
		CivPluginRecord& rec = s_plugins[plugin];
		// Lets a plugin's own helper DLLs load from its folder rather than the game's.
		HMODULE module = LoadLibraryExW(CivWide(rec.path).c_str(), 0, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!module)
		{
			Refuse(rec, CIV_PLUGIN_FILE_NOT_LOADED, CivHostFormat("Windows could not load the file (error %lu).", GetLastError()));
			return ENTRY_REFUSED;
		}
		CivPluginEntryFn entry = (CivPluginEntryFn)GetProcAddress(module, CIV_PLUGIN_ENTRY_NAME);
		if (!entry)
		{
			Refuse(rec, CIV_PLUGIN_NO_ENTRY, "The file has no " CIV_PLUGIN_ENTRY_NAME " function, so it is not a plugin.");
			CivCrashForgetModule(module);
			FreeLibrary(module);
			return ENTRY_REFUSED;
		}

		rec.module = module;
		rec.host = CivRegisterNewHostInfo(plugin);
		CivEntryCall call = { entry, rec.host, false };
		CivRegisterDiscard();
		unsigned int code = 0;
		const bool ran = CivCallsEntry(&call, &code);
		if (!ran)
		{
			CivRegisterDiscard();
			rec.quarantined = true;
			Refuse(rec, CIV_PLUGIN_FAULTED_AT_LOAD, LoadCrashText(code));
			CivCallsLogCrash(&code);
			return ENTRY_REFUSED;
		}
		// A plugin told that a replacement was taken may decline; the run with the setting off decides instead.
		if (CivRegisterSwitchedOffSetting())
		{
			CivRegisterDiscard();
			Unload(plugin);
			return ENTRY_AGAIN;
		}
		if (!call.accepted)
		{
			CivRegisterDiscard();
			Refuse(rec, CIV_PLUGIN_ENTRY_DECLINED, "Declined to load.");
			Unload(plugin);
			return ENTRY_REFUSED;
		}
		return ENTRY_ACCEPTED;
	}

	// Each run switches at least one more setting off, so the runs end.
	bool EntryAccepted(int plugin)
	{
		for (;;)
		{
			const EntryOutcome outcome = RunEntry(plugin);
			if (outcome != ENTRY_AGAIN)
				return outcome == ENTRY_ACCEPTED;
			CivPluginRecord& rec = s_plugins[plugin];
			if (KeptInMemory(rec.path))
			{
				Refuse(rec, CIV_PLUGIN_STILL_IN_MEMORY, "Bazaar switched one of its settings off while it loaded, and it could not be shut down "
					"safely to load again, so it stays off until you restart Civilization V.");
				return false;
			}
			// Every problem so far came from the discarded run.
			rec.problems.clear();
			rec.serial = ++s_lastSerial;
			CivHostLog("Plugin %s loads again, with the settings Bazaar switched off.", rec.name.c_str());
		}
	}

	void KeepOrTurnAway(int plugin)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		const CivPluginStatus verdict = CivConflictsVerdict(plugin);
		if (verdict != CIV_PLUGIN_LOADED)
		{
			CivRegisterDiscard();
			rec.status = verdict;
			Unload(plugin);
			return;
		}
		// A dependency can stop working while this plugin's entry function runs, in a call to one of its functions.
		if (RefusedForMissingDependency(plugin))
		{
			CivRegisterDiscard();
			Unload(plugin);
			return;
		}
		CivRegisterCommit(plugin);
		rec.status = CIV_PLUGIN_LOADED;
		CivHostLog("Plugin %s %s loaded (built for API %d.%d.%d).", rec.name.c_str(), rec.version.c_str(), rec.builtApiMajor, rec.builtApiMinor,
			rec.builtApiRelease);
	}

	void LoadOne(const CivPluginFile& file)
	{
		const int plugin = AddRecord(file);
		if (!RefusedBeforeLoading(plugin) && EntryAccepted(plugin))
			KeepOrTurnAway(plugin);
	}

	void TurnAwayLoaded(int plugin, CivPluginStatus status, const std::string& problem)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		Refuse(rec, status, problem);
		// The dependents go first, as in CivHostUnloadPlugins, so their shutdown functions can still call this plugin.
		for (size_t i = s_plugins.size(); i-- > 0;)
			if (CivHostRunning(s_plugins[i]) && DependsOn(s_plugins[i], rec))
				TurnAwayLoaded((int)i, CIV_PLUGIN_DEPENDENCY_NOT_LOADED, NotLoadedDependencyText(rec.name));
		CivHookRemovePlugin(plugin);
		Unload(plugin);
	}

	void CallAllLoaded(int plugin)
	{
		CivPluginRecord& rec = s_plugins[plugin];
		if (!CivHostRunning(rec))
			return;
		CivPluginAllLoadedFn allLoaded = (CivPluginAllLoadedFn)GetProcAddress((HMODULE)rec.module, CIV_PLUGIN_ALL_LOADED_NAME);
		if (!allLoaded)
			return;
		CivEntryCall call = { allLoaded, rec.host, false };
		unsigned int code = 0;
		if (!CivCallsAllLoaded(&call, &code))
		{
			rec.quarantined = true;
			Refuse(rec, CIV_PLUGIN_FAULTED_AT_LOAD, LoadCrashText(code));
			CivCallsLogCrash(&code);
			CivHostTurnOffDependents(plugin);
			return;
		}
		if (!call.accepted)
			TurnAwayLoaded(plugin, CIV_PLUGIN_ENTRY_DECLINED, "Declined to load once every plugin had loaded.");
	}

	bool SameChoices(const CivChosenSettings& chosen)
	{
		for (size_t i = 0; i < s_plugins.size(); ++i)
		{
			const CivPluginRecord& rec = s_plugins[i];
			for (size_t j = 0; j < rec.settings.size(); ++j)
				if (CivChosenValue(chosen, CivPluginKey(rec.modId, rec.pluginId), rec.settings[j].info) != rec.settings[j].chosen)
					return false;
		}
		return true;
	}

	bool SameAsListed(const std::vector<CivPluginFile>& files)
	{
		if (files.size() != s_plugins.size())
			return false;
		for (size_t i = 0; i < files.size(); ++i)
			if (!CivSameText(CivFullPath(files[i].path), s_plugins[i].path) || !CivSameText(files[i].modId, s_plugins[i].modId)
				|| !CivSameText(files[i].key, s_plugins[i].key))
				return false;
		return true;
	}
}

void CivHostLog(const char* format, ...)
{
	char line[1024];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(line, sizeof(line), _TRUNCATE, format, args);
	va_end(args);
	if (s_logSink)
		s_logSink(line);
	OutputDebugStringA(line);
	OutputDebugStringA("\n");
}

std::string CivHostFormat(const char* format, ...)
{
	char text[1024];
	va_list args;
	va_start(args, format);
	_vsnprintf_s(text, sizeof(text), _TRUNCATE, format, args);
	va_end(args);
	return text;
}

bool CivHostAlive(int plugin)
{
	return plugin >= 0 && plugin < (int)s_plugins.size() && !s_plugins[plugin].quarantined && s_plugins[plugin].module;
}

bool CivHostRunning(const CivPluginRecord& rec)
{
	return rec.status == CIV_PLUGIN_LOADED && !rec.quarantined;
}

bool CivHostLoaded(int plugin)
{
	return plugin >= 0 && plugin < (int)s_plugins.size() && s_plugins[plugin].status == CIV_PLUGIN_LOADED;
}

void CivHostAddAndLog(CivPluginRecord& rec, std::vector<std::string>& texts, const std::string& text)
{
	if (std::find(texts.begin(), texts.end(), text) != texts.end())
		return;
	texts.push_back(text);
	CivHostLog("Plugin %s: %s", rec.name.c_str(), text.c_str());
}

CivPluginRecord& CivHostRecord(int plugin)
{
	return s_plugins[plugin];
}

void CivHostSetLogSink(CivHostLogSink sink)
{
	s_logSink = sink;
}

const std::vector<CivPluginRecord>& CivHostPlugins()
{
	return s_plugins;
}

void CivHostLogLine(const char* line)
{
	CivHostLog("%s", line);
}

CivApiFit CivApiFitOf(const CivApiNumbers& host, const CivApiNumbers& built)
{
	if (built.major > host.major || (built.major == host.major && built.minor > host.minor))
		return CIV_API_NEWER_VERSION;
	if (built.major != host.major || built.minor != host.minor)
		return CIV_API_OLDER_VERSION;
	return built.release > host.release ? CIV_API_LATER_RELEASE : CIV_API_RUNS;
}

const char* CivHostPluginName(int plugin)
{
	if (plugin < 0 || plugin >= (int)s_plugins.size())
		return "?";
	return s_plugins[plugin].name.c_str();
}

std::string CivPluginKey(const std::string& modId, const std::string& plugin)
{
	return modId + "\t" + plugin;
}

CivPluginFile::CivPluginFile(const std::string& path, const std::string& modId, const std::string& key, const std::string& name)
	: path(path), modId(modId), key(key.empty() ? CivPluginKey(modId, CivFileName(path)) : key), name(name.empty() ? CivFileName(path) : name)
{
}

bool CivSameSaveKey(const std::string& modIdA, const std::string& pluginIdA, const std::string& modIdB, const std::string& pluginIdB)
{
	return CivSameText(modIdA, modIdB) && CivSameText(pluginIdA, pluginIdB);
}

bool CivSameSaveKey(const CivPluginRecord& plugin, const std::string& modId, const std::string& pluginId)
{
	return CivSameSaveKey(plugin.modId, plugin.pluginId, modId, pluginId);
}

void CivHostTurnOffDependents(int plugin)
{
	const CivPluginRecord& stopped = s_plugins[plugin];
	for (size_t i = 0; i < s_plugins.size(); ++i)
	{
		CivPluginRecord& rec = s_plugins[i];
		if (!CivHostRunning(rec) || !DependsOn(rec, stopped))
			continue;
		rec.quarantined = true;
		CivHostAddAndLog(rec, rec.problems, CivHostFormat("Turned off because %s, which it depends on, stopped working.", stopped.name.c_str()));
		CivHostTurnOffDependents((int)i);
	}
}

std::vector<CivPluginReportRow> CivHostReportRows()
{
	std::vector<CivPluginReportRow> rows;
	for (size_t i = 0; i < s_plugins.size(); ++i)
	{
		const CivPluginRecord& p = s_plugins[i];
		CivPluginReportRow row;
		row.key = p.key;
		row.file = CivFileName(p.path);
		row.name = p.name;
		row.version = p.version;
		row.failed = !CivHostRunning(p);
		if (p.quarantined)
			row.status = CIV_REPORT_TURNED_OFF;
		else if (row.failed)
			row.status = CIV_REPORT_NOT_LOADED;
		else
			row.status = CIV_REPORT_LOADED;
		for (size_t j = 0; j < p.problems.size(); ++j)
			row.problems += (j ? "\n" : "") + p.problems[j];
		for (size_t j = 0; j < p.notes.size(); ++j)
			row.problems += (row.problems.empty() ? "" : "\n") + p.notes[j];
		row.conflictsWith = p.conflictsWith;
		row.settings = p.settings;
		rows.push_back(row);
	}
	return rows;
}

void CivHostLoadPlugins(const std::vector<CivPluginFile>& files, const CivChosenSettings& chosen)
{
	const size_t first = s_plugins.size();
	s_loadingFiles = &files;
	s_chosen = &chosen;
	for (size_t i = 0; i < files.size(); ++i)
	{
		s_firstBelow = i + 1;
		LoadOne(files[i]);
	}
	s_loadingFiles = 0;
	s_chosen = 0;
	for (size_t i = first; i < s_plugins.size(); ++i)
		CallAllLoaded((int)i);
}

CivPluginListResult CivHostSetPlugins(const std::vector<CivPluginFile>& files, const CivKeyPairs& useBoth, const CivChosenSettings& chosen)
{
	if (SameAsListed(files) && useBoth == CivConflictsUseBoth() && SameChoices(chosen))
		return CIV_PLUGINS_UNCHANGED;
	if (!CivHostUnloadPlugins())
		return CIV_PLUGINS_BUSY;
	CivConflictsSetUseBoth(useBoth);
	if (!files.empty())
		CivHostLog("---- Loading plugins");
	CivHostLoadPlugins(files, chosen);
	return CIV_PLUGINS_CHANGED;
}

bool CivHostUnloadPlugins()
{
	// A plugin call on the stack means its code, and the hook list that called it, are still in use.
	if (CivCallsRunning())
		return false;
	CivHookRemoveAll();
	for (size_t i = s_plugins.size(); i-- > 0;)
		if (s_plugins[i].module)
			Unload((int)i);
	s_plugins.clear();
	CivConflictsSetUseBoth(CivKeyPairs());
	CivRegisterForgetStrayWrites();
	CivValuesForgetAll();
	CivFunctionsForgetAll();
	return true;
}
