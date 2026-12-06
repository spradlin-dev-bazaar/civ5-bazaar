#pragma once

#include "CivHostRuntime.h"

// The value text gives the setting: on or off, digits within its range, or one of its choices' names. False when it
// gives none the setting can take.
bool CivSettingValueOf(const CivSettingInfo& setting, const std::string& text, int* value);
// The text CivSettingValueOf reads back as value.
std::string CivSettingText(const CivSettingInfo& setting, int value);
// The text chosen gives for the setting of the plugin with that key, or null.
const std::string* CivChosenText(const CivChosenSettings& chosen, const std::string& key, const std::string& name);
// The value chosen gives that plugin's setting, or the setting's default when chosen gives it none or one it cannot take.
int CivChosenValue(const CivChosenSettings& chosen, const std::string& key, const CivSettingInfo& setting);

// The place of the plugin's on-or-off setting of that name among its settings, or -1.
int CivSettingsOnOffIndex(int plugin, const char* name);
// Switches the setting off for this game, saying why on the Plugins screen and in the log. A setting that Bazaar switched
// off already takes the new reason; one chosen off is left as it is.
void CivSettingsSwitchOff(int plugin, int setting, const std::string& reason);
// The value of every setting of every running plugin, in load order, as a save keeps them.
CivChosenSettings CivHostGameSettings();
const CivPluginRecord* CivSettingsRunningPlugin(const std::string& modId, const std::string& pluginId);
const CivPluginSetting* CivSettingNamed(const CivPluginRecord& plugin, const std::string& name);
// GetSetting and IsRunning in CivHostInfo.
bool CivSettingsGet(int plugin, const char* name, int* value);
bool CivSettingsIsRunning(int plugin, const char* modId, const char* pluginId);
