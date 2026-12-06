#pragma once

#include "CivHostHand.h"

#include <vector>

struct lua_State;
class FDataStream;

// The places the engine calls into the host.
void CivHostOnDatabaseReady();
void CivHostOnGameUpdate();
void CivHostOnEngineShutdown();
void CivHostOnNewGame();
// The version of CvGame's supporting data from which Bazaar's part follows it, last in a save, so every player, city,
// unit and plot exists when it is read.
#define CIV_HOST_SAVE_VERSION 2
void CivHostOnWriteSave(FDataStream& stream);
void CivHostOnReadSave(FDataStream& stream, unsigned int version);
// The version of CvPreGame's archive from which Bazaar's list of the game's plugins follows the save's setup part, which
// the game reads before the game's data, so that the save's plugins run before any of that is read.
#define CIV_HOST_GAME_PLUGINS_VERSION 7
void CivHostOnWriteGamePlugins(FDataStream& stream);
void CivHostOnReadGamePlugins(FDataStream& stream, unsigned int version);
// False from a plugin's crash, or from loading a save that uses a plugin that did not load, until the player is back at
// the main menu, so the game saves neither a game that may be damaged nor one without a plugin's data.
bool CivHostSavingAllowed();
void CivHostOnPlayerReset(int player);
// False, with a line in Bazaar's log, for a game or map option's name too long for CvPreGame's option records, which
// would keep the option under an empty name.
bool CivHostOptionNameFits(const char* kind, const char* name);
// Front-end Lua has no other way into the DLL, so the Plugins screen, and the handler Bazaar sets up to run after Next, call
// UI.GetMapPreview("bazaar:<request>", ...), which the engine passes here first. True, with the number of results pushed, when the
// call was for the host.
bool CivHostOnFrontEndCall(lua_State* L, int* results);
// Game.GetPluginValue(modId, pluginId, name, first, second): a value a plugin published, or nil when no loaded plugin
// publishes one of that name or the object does not exist. first and second name the object: a player's ID and 0, a
// city's or unit's owner and ID, or a plot's x and y. Whole numbers and true or false come back as Lua numbers, exact
// up to 2 to the power 53.
int CivHostLuaGetPluginValue(lua_State* L);
// Game.IsPluginRunning(modId, pluginId): whether that plugin runs in this game.
int CivHostLuaIsPluginRunning(lua_State* L);
// Game.GetPluginSetting(modId, pluginId, name): a running plugin's setting in this game. An on-or-off setting gives true
// or false, and false when Bazaar switched it off; a number setting gives its number; a choice setting gives its choice's
// name. nil when that plugin does not run or has no setting of that name.
int CivHostLuaGetPluginSetting(lua_State* L);
// The living players on a team, for the hand-placed hooks the engine calls for a team.
std::vector<int> CivHostTeamPlayers(int team);
