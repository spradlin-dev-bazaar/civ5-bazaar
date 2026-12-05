#include "CivHostConflicts.h"
#include "CivHostHookList.h"
#include "CivHostHooks.h"
#include "CivHostPath.h"
#include "CivHostRuntime.h"
#include "CivHostValues.h"

#include <algorithm>

// Generated from the game's, VMC's and Bazaar's source with the hook table.
extern const char* const g_CivReservedEventNames[];
extern const int g_CivReservedEventNameCount;

namespace
{
	// Which of the two plugins replaces the function, and whether the other one has a hand-placed hook there or only
	// values that Bazaar carries over there.
	enum ConflictKind
	{
		THIS_REPLACES_THEIR_HOOK,
		THEY_REPLACE_THIS_HOOK,
		THIS_REPLACES_THEIR_VALUES,
		THEY_REPLACE_THESE_VALUES,
	};

	struct PossibleConflict
	{
		int other;
		int hookPoint;
		int handHook;
		ConflictKind kind;
	};

	std::vector<PossibleConflict> s_possibleConflicts;
	std::vector<int> s_loadingHandHooks;
	CivKeyPairs s_useBoth;
	bool s_replaceTaken = false;

	bool HasText(const std::vector<std::string>& texts, const std::string& text)
	{
		for (size_t i = 0; i < texts.size(); ++i)
			if (texts[i] == text)
				return true;
		return false;
	}

	bool UseBoth(const std::string& a, const std::string& b)
	{
		for (size_t i = 0; i < s_useBoth.size(); ++i)
		{
			const CivKeyPair& pair = s_useBoth[i];
			if ((CivSameText(pair.first, a) && CivSameText(pair.second, b)) || (CivSameText(pair.first, b) && CivSameText(pair.second, a)))
				return true;
		}
		return false;
	}

	void Note(int other, int hookPoint, int handHook, ConflictKind kind)
	{
		const PossibleConflict conflict = {other, hookPoint, handHook, kind};
		s_possibleConflicts.push_back(conflict);
	}

	void NoteThisReplacesTheirHook(int other, int hookPoint, int handHook)
	{
		Note(other, hookPoint, handHook, THIS_REPLACES_THEIR_HOOK);
	}

	void NoteTheyReplaceThisHook(int other, int hookPoint, int handHook)
	{
		Note(other, hookPoint, handHook, THEY_REPLACE_THIS_HOOK);
	}

	void NoteThisReplacesTheirValues(int other, int hookPoint, int handHook)
	{
		Note(other, hookPoint, handHook, THIS_REPLACES_THEIR_VALUES);
	}

	void NoteTheyReplaceTheseValues(int other, int hookPoint, int handHook)
	{
		Note(other, hookPoint, handHook, THEY_REPLACE_THESE_VALUES);
	}

	void AddOnce(std::vector<std::string>& texts, const std::string& text)
	{
		if (!HasText(texts, text))
			texts.push_back(text);
	}

	void AddAndLog(int plugin, std::vector<std::string>& texts, const std::string& text)
	{
		if (HasText(texts, text))
			return;
		texts.push_back(text);
		CivHostLog("Plugin %s: %s", CivHostRecord(plugin).name.c_str(), text.c_str());
	}

	// A replacement that never calls the original skips the hand-placed hooks inside it, so the plugin lower in the list
	// is held back unless the player chose to use both.
	bool HeldBack(const CivPluginRecord& rec)
	{
		for (size_t i = 0; i < s_possibleConflicts.size(); ++i)
			if (!UseBoth(rec.key, CivHostRecord(s_possibleConflicts[i].other).key))
				return true;
		return false;
	}

	// A kind added to ConflictKind without a case in these two fails the build.
#pragma warning(push)
#pragma warning(error : 4062)
	std::string ChosenNote(const PossibleConflict& c, const char* otherName, const std::string& function)
	{
		switch (c.kind)
		{
		case THIS_REPLACES_THEIR_VALUES:
		case THEY_REPLACE_THESE_VALUES:
			return CivHostFormat("You chose to use this plugin with %s anyway, although one of them replaces %s, where Bazaar carries the other's values over to a new unit or city.",
				otherName, function.c_str());
		case THIS_REPLACES_THEIR_HOOK:
		case THEY_REPLACE_THIS_HOOK:
			return CivHostFormat("You chose to use this plugin with %s anyway, although one of them replaces %s, which runs the %s hook the other uses.",
				otherName, function.c_str(), CivHandHookName(c.handHook));
		}
		return std::string();
	}

	std::string HeldBackProblem(const PossibleConflict& c, const char* otherName, const std::string& function)
	{
		const char* hook = CivHandHookName(c.handHook);
		switch (c.kind)
		{
		case THIS_REPLACES_THEIR_VALUES:
			return CivHostFormat("This plugin replaces %s, where Bazaar carries the values of %s, higher in the list, over to a new unit or city. If the version in this plugin does not run the game's own, those values are not carried over, so this plugin was held back. If you know the two work together, check Use both anyway.",
				function.c_str(), otherName);
		case THEY_REPLACE_THESE_VALUES:
			return CivHostFormat("%s, higher in the list, replaces %s, where Bazaar carries this plugin's values over to a new unit or city. If the version in %s does not run the game's own, those values are not carried over, so this plugin was held back. If you know the two work together, check Use both anyway.",
				otherName, function.c_str(), otherName);
		case THIS_REPLACES_THEIR_HOOK:
			return CivHostFormat("This plugin replaces %s, which runs the %s hook that %s, higher in the list, uses. If the version in this plugin does not run the game's own, %s never gets that hook, so this plugin was held back. If you know the two work together, check Use both anyway.",
				function.c_str(), hook, otherName, otherName);
		case THEY_REPLACE_THIS_HOOK:
			return CivHostFormat("%s, higher in the list, replaces %s, which runs the %s hook this plugin uses. If the version in %s does not run the game's own, this plugin never gets that hook, so it was held back. If you know the two work together, check Use both anyway.",
				otherName, function.c_str(), hook, otherName);
		}
		return std::string();
	}
#pragma warning(pop)

	void RecordPossibleConflicts(int plugin)
	{
		CivPluginRecord& rec = CivHostRecord(plugin);
		for (size_t i = 0; i < s_possibleConflicts.size(); ++i)
		{
			const PossibleConflict& c = s_possibleConflicts[i];
			const CivPluginRecord& other = CivHostRecord(c.other);
			const std::string function = CivHookShortName(c.hookPoint);
			AddOnce(rec.conflictsWith, other.key);
			if (UseBoth(rec.key, other.key))
				AddAndLog(plugin, rec.notes, ChosenNote(c, other.name.c_str(), function));
			else
				AddAndLog(plugin, rec.problems, HeldBackProblem(c, other.name.c_str(), function));
		}
	}

	bool Reserved(const std::string& event)
	{
		for (int i = 0; i < g_CivReservedEventNameCount; ++i)
			if (event == g_CivReservedEventNames[i])
				return true;
		return false;
	}

	bool Names(const std::vector<CivPluginRef>& refs, const CivPluginRecord& plugin)
	{
		for (size_t i = 0; i < refs.size(); ++i)
			if (CivSameSaveKey(plugin, refs[i].modId, refs[i].pluginId))
				return true;
		return false;
	}

	// The kind of object whose values Bazaar carries over where this hand-placed hook runs, or -1.
	int CarriedKind(int handHook)
	{
		if (handHook == CIV_HAND_UNIT_REPLACED)
			return CIV_ON_UNIT;
		if (handHook == CIV_HAND_CITY_REPLACED)
			return CIV_ON_CITY;
		return -1;
	}

	bool RegisteredHandHook(int plugin, int handHook)
	{
		const std::vector<int> plugins = CivHandHookPlugins(handHook);
		return std::find(plugins.begin(), plugins.end(), plugin) != plugins.end();
	}

	bool LoadingPluginUses(int handHook)
	{
		for (size_t i = 0; i < s_loadingHandHooks.size(); ++i)
			if (s_loadingHandHooks[i] == handHook)
				return true;
		return false;
	}

	void NoteReplacements(int handHook, void (*note)(int other, int hookPoint, int handHook))
	{
		for (int i = 0; i < g_CivHandHookSiteCount; ++i)
		{
			const CivHandHookSite& site = g_CivHandHookSites[i];
			const int replacer = CivHookReplacer(site.hookPoint);
			if (site.handHook == handHook && replacer >= 0)
				note(replacer, site.hookPoint, handHook);
		}
	}

	// Run once the entry function has returned, when the plugin's values and hand-placed hooks are all known.
	void NoteCarriedValues(int plugin)
	{
		for (int handHook = 0; handHook < g_CivHandHookCount; ++handHook)
		{
			const int kind = CarriedKind(handHook);
			if (kind >= 0 && CivValuesCarryOver(plugin, kind) && !LoadingPluginUses(handHook))
				NoteReplacements(handHook, &NoteTheyReplaceTheseValues);
		}
	}
}

std::string CivConflictsTurnAwayIfReplaced(int hookId)
{
	const int taken = CivHookReplacer(hookId);
	if (taken < 0)
		return std::string();
	// Its other hooks may rely on the replacement it lost, so the whole plugin stays off.
	s_replaceTaken = true;
	const char* owner = CivHostRecord(taken).name.c_str();
	return CivHostFormat("%s, higher in the list, already replaces %s, and only one plugin can replace a function. To use this one instead, move it above %s.",
		owner, CivHookShortName(hookId).c_str(), owner);
}

void CivConflictsOnReplace(int plugin, int hookId)
{
	for (int i = 0; i < g_CivHandHookSiteCount; ++i)
	{
		const CivHandHookSite& site = g_CivHandHookSites[i];
		if (site.hookPoint != hookId)
			continue;
		const std::vector<int> users = CivHandHookPlugins(site.handHook);
		for (size_t u = 0; u < users.size(); ++u)
			NoteThisReplacesTheirHook(users[u], hookId, site.handHook);
		const int kind = CarriedKind(site.handHook);
		for (int other = 0; kind >= 0 && other < plugin; ++other)
			if (CivValuesCarryOver(other, kind) && !RegisteredHandHook(other, site.handHook))
				NoteThisReplacesTheirValues(other, hookId, site.handHook);
	}
}

void CivConflictsOnHandHook(int handHook)
{
	NoteReplacements(handHook, &NoteTheyReplaceThisHook);
	s_loadingHandHooks.push_back(handHook);
}

CivPluginStatus CivConflictsVerdict(int plugin)
{
	NoteCarriedValues(plugin);
	CivPluginStatus verdict = CIV_PLUGIN_REPLACE_CONFLICT;
	if (!s_replaceTaken)
	{
		RecordPossibleConflicts(plugin);
		verdict = HeldBack(CivHostRecord(plugin)) ? CIV_PLUGIN_POSSIBLE_CONFLICT : CIV_PLUGIN_LOADED;
	}
	CivConflictsForget();
	return verdict;
}

std::string CivConflictsDeclared(int plugin, CivPluginStatus* status)
{
	const CivPluginRecord& rec = CivHostRecord(plugin);
	for (size_t e = 0; e < rec.events.size(); ++e)
	{
		if (!Reserved(rec.events[e]))
			continue;
		*status = CIV_PLUGIN_EVENT_RESERVED;
		return CivHostFormat("It fires %s, an event that the game, VMC, or Bazaar already fires, so this plugin was not loaded.", rec.events[e].c_str());
	}
	for (int i = 0; i < plugin; ++i)
	{
		const CivPluginRecord& other = CivHostRecord(i);
		if (other.status != CIV_PLUGIN_LOADED || other.quarantined)
			continue;
		const bool thisNames = Names(rec.declaredConflicts, other);
		if (thisNames || Names(other.declaredConflicts, rec))
		{
			*status = CIV_PLUGIN_DECLARED_CONFLICT;
			return CivHostFormat("%s, higher in the list, conflicts with this plugin. %s named the conflict, so this plugin was not loaded.",
				other.name.c_str(), thisNames ? "This plugin" : other.name.c_str());
		}
		for (size_t e = 0; e < rec.events.size(); ++e)
		{
			if (!HasText(other.events, rec.events[e]))
				continue;
			*status = CIV_PLUGIN_EVENT_TAKEN;
			return CivHostFormat("%s, higher in the list, fires the event %s too, and only one plugin may fire each event, so this plugin was not loaded.",
				other.name.c_str(), rec.events[e].c_str());
		}
	}
	return std::string();
}

void CivConflictsForget()
{
	s_possibleConflicts.clear();
	s_loadingHandHooks.clear();
	s_replaceTaken = false;
}

const CivKeyPairs& CivConflictsUseBoth()
{
	return s_useBoth;
}

void CivConflictsSetUseBoth(const CivKeyPairs& useBoth)
{
	s_useBoth = useBoth;
}
