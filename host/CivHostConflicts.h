#pragma once

#include "CivHostRuntime.h"

// When a plugin higher in the list already replaces hookId, marks the loading plugin to be turned away and gives back
// the problem; otherwise gives back nothing.
std::string CivConflictsTurnAwayIfReplaced(int hookId);
// Called while plugin, the loading plugin, registers a replacement or a hand-placed hook.
void CivConflictsOnReplace(int plugin, int hookId);
void CivConflictsOnHandHook(int handHook);
// Whether the loading plugin can load. Unless it is turned away for a replacement already taken, its possible conflicts
// are recorded on its record and in the log.
CivPluginStatus CivConflictsVerdict(int plugin);
// Before the plugin runs: why it can't load, with status set, when it fires a reserved event name, or when it and a running
// plugin above it conflict by either one's declaration that names no setting, or by an event name both fire; empty when it
// can.
std::string CivConflictsDeclared(int plugin, CivPluginStatus* status);
void CivConflictsForget();
const CivKeyPairs& CivConflictsUseBoth();
void CivConflictsSetUseBoth(const CivKeyPairs& useBoth);
