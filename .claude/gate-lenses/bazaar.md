# Bazaar lens

Applies to every run in this repository.

Bazaar is a replacement game core for Civilization V, Firaxis's engine with whoward69's VMC, that loads plugin DLLs which other people build against a released SDK. Most of the rules below exist because a plugin built months ago must keep working with today's Bazaar. Pitfalls in writing a plugin belong to the bazaar-plugin lens.

## Binary compatibility with built plugins

A plugin compiled against the SDK's headers and linked to Bazaar's exports breaks, usually by crashing, when any of these changes under it:
- the members, base classes or virtual functions of an engine class, or the values of an enum: inserting one moves everything after it;
- a structure in `host/CivPluginApi.h`, other than by adding at its end; `CivApiVersion` and its export name never change;
- the function or signature behind a hook number in `tools/generator/hook-ids.txt`;
- the name of anything Bazaar exported in a release.

Additions are fine. New state Bazaar keeps on an engine object goes in a side table keyed by the object, never in the class, and a structure a plugin creates and hands to Bazaar starts with its own size, so a newer Bazaar can tell an older, shorter one apart. Such a change is allowed in a version of Bazaar that has no release yet, when there is no other way, and the reviewer's finding says that every plugin built for that version must then be rebuilt. A version of Bazaar has no release yet while the version in `host/CivPluginApi.h` comes after the version of the last release tag in the branch's history, such as 0.6 on the `0.6.x` branch before 0.6.0 is tagged. Once a version of Bazaar has a release, such a change belongs in the next version of Bazaar, on its own branch, before that version's first release.

## Build settings shared with plugins

Plugins build with the SDK's `CivPlugin.vsprops`, written by `sdk/build_sdk.py`, and the test plugins with the flags in `tests/ingame/package.py`; both take their defines from `tools/generator/common.py`, whose `ENGINE_DEFINES` is a hand copy of the engine project's. Flag a change to Bazaar's compiler settings, defines or libraries that doesn't reach all of them. The dangerous ones change memory layout on one side only:
- `_SECURE_SCL` and `_HAS_ITERATOR_DEBUGGING`, which change the size of `std::string` and `std::vector`; a file built without the precompiled header must repeat them;
- the character set: multi-byte, never Unicode;
- struct packing;
- the C runtime: both sides use the DLL runtime (`/MD`), or memory freed on the other side corrupts the heap.

## Calls into plugin code

Every call from Bazaar into a plugin goes through `GuardedCall` in `host/CivHostCalls.cpp`, so a crash turns the plugin off and ends the game cleanly instead of crashing it. Flag:
- a new call into plugin code that bypasses it: a hook, an entry or shutdown function, anything a plugin registered;
- Bazaar state set before a guarded call and restored after it, which a crash leaves half-updated;
- any way a quarantined plugin's hooks run again before it is unloaded;
- a new way for the game to save (`gDLL->AutoSave`, `SaveGame`, `QuickSave`) that does not check `CivHostSavingAllowed()`, since a crash may have damaged the game.

## Engine source

`CvGameCoreSource/` is Firaxis's code with VMC's changes. An edit there is a call into Bazaar's own code (such as Bazaar's part of a save, with the save version that tells a save with that part from one without that part); a hand-placed hook; a read-only accessor for state that a plugin cannot otherwise reach; or a fix for a bug that a GitHub issue decided to fix. Such a fix keeps the original line beside the new line, inside the same `#if defined(CIV_HOST_API)` / `#else` / `#endif` fence as Bazaar's other edits there, with the new line in the `#if` part and the original line in the `#else` part. Flag any other edit, such as a fix that no issue decided on, a clean-up, a reformat, or a fix without the original line in the `#else` part. Any edit there changes the game for every mod and shows the function as changed in the developer docs.
- A new hand-placed hook needs its declaration in `host/CivPluginApi.h`, its section in `sdk/hand-placed-hooks.md` and a test in `tests/runtime/test_hand_hooks.cpp`.
- Hook wrappers are generated: change `tools/generator/`, never the generated copy.
- `CvGameCoreSource/`, `mod/vmc/` and `frontend/` keep Windows line endings. A diff that rewrites every line of a file means its line endings changed.
- The DLL's GUID (`MOD_DLL_GUID` in `CustomMods.h`) is what saves record, so it changes only by decision.

## Civilization V mod rules

These fail without any error the player sees, so only reading catches them:
- A failing SQL statement skips the rest of its file but keeps the statements before it; the only trace is a line in `Database.log`.
- The game decides the order mods run their SQL: mods with no reference to an enabled mod first, by folder name, then the rest in reference order. A mod that changes a table another mod creates must reference or depend on that mod; `CustomModOptions` exists only after Bazaar's VMC Bootstrap has run.
- A table that any of several mods may create first is created with `CREATE TABLE IF NOT EXISTS` and the same columns everywhere.
- `AffectsSavedGames` must be 1 for a mod that changes the game's rules or database, or saves don't record it. The VMC Bootstrap keeps VMC's own values.

## Code that runs on other people's machines

Everything under `sdk/` and `claude-plugin/` ships to plugin authors. Flag:
- a path from this machine (`sdk/build_sdk.py` refuses one in the SDK; nothing checks `claude-plugin/`);
- an assumption that the game is in Steam's default folder, or that the Documents folder isn't redirected (OneDrive);
- a script that breaks in a folder whose path has spaces or parentheses (`Program Files (x86)`);
- a tool only this machine has.

## Copies that change together

Some facts live in more than one file, and only tests tie the copies together. Flag a change to one copy that the others don't get:
- Three readers read a plugin's description by the same rules: Bazaar's, in `host/CivHostDescription.cpp`; the in-game checker's, in `tools/bazaar_check/dlls.py`; and the template's build check, in `sdk/plugin-template/bazaar-build.ps1`.
- `tools/bazaar_check/files.py` writes the plugin order file, whose name is in `host/CivHostEngine.cpp` and whose format `host/CivHostOrder.cpp` reads, so the name and the format must match in both places.
- The status words that the Plugins screen shows are in `host/CivHostReport.h`, and the checker compares them from `STATUSES` in `tools/bazaar_check/runner.py`.
- The generator finds the events that a plugin may not fire with the two patterns `EVENT_DEFINE` and `EVENT_CALL` in `tools/generator/generate.py`, so a new way of firing a Lua event in the engine or in Bazaar must match one of the patterns.
- `tools/sync_checker.py` copies `tools/bazaar_check/` into both mod templates, and a change to the checker that is not followed by a run of that script leaves the templates with the old checker.

## Where tests go

What a plugin can observe of Bazaar (loading, refusals, hook order, vetoes, crashes) is tested in `tests/runtime` against a fake engine; a change to it needs a test there. What only the game shows (the Plugins screen, mod load order, SQL, notifications) is checked by the checks files in `tests/ingame/checks`, which `tests/ingame/run.py` plays: a change to it needs a step in one of them, and the finding names the step.
