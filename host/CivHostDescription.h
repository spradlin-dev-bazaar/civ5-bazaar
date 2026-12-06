#pragma once

#include <string>
#include <vector>

// Another plugin that a description names, by its mod's ID and its plugin ID.
struct CivPluginRef
{
	std::string modId;
	std::string pluginId;
	// For a conflict: the describing plugin's own on-or-off setting that the conflict belongs to, or empty for the whole plugin.
	std::string setting;
};

enum CivSettingKind
{
	CIV_SETTING_KIND_ON_OFF,
	CIV_SETTING_KIND_NUMBER,
	CIV_SETTING_KIND_CHOICE,
};

struct CivSettingChoice
{
	std::string name;
	std::string label;
};

struct CivSettingInfo
{
	CivSettingInfo() : kind(CIV_SETTING_KIND_ON_OFF), defaultValue(0), minValue(0), maxValue(1) {}

	std::string name;
	CivSettingKind kind;
	std::string label;
	std::string help;
	// For a choice, the place of the starting choice among the choices.
	int defaultValue;
	int minValue;
	int maxValue;
	std::vector<CivSettingChoice> choices;
};

// What a plugin says about itself in its description, which Bazaar reads from its file before running any of its code.
struct CivPluginDescription
{
	std::string id;
	std::string name;
	std::string version;
	std::vector<CivPluginRef> dependsOn;
	std::vector<CivPluginRef> conflictsWith;
	std::vector<std::string> events;
	std::vector<CivSettingInfo> settings;
};

// False, with problem saying why, when the text has a line without a tab, lacks a record a description needs, holds one
// twice, or holds one with the wrong number of fields or an empty ID, name, plugin ID or event name, or when a setting,
// a choice or a conflict naming a setting does not fit the rules in CivPluginApi.h. A record that names another plugin
// with an empty mod ID names a plugin of ownModId, the describing plugin's mod.
bool CivReadDescription(const std::string& text, const std::string& ownModId, CivPluginDescription* description, std::string* problem);

const CivSettingInfo* CivFindSetting(const std::vector<CivSettingInfo>& settings, const std::string& name);
// The kind as a description names it. The Plugins screen tells the kinds apart by these names.
const char* CivSettingKindName(CivSettingKind kind);
