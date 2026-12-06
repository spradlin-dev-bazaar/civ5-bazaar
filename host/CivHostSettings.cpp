#include "CivHostPath.h"
#include "CivHostSettings.h"
#include "CivHostText.h"

#include <stdio.h>

bool CivSettingValueOf(const CivSettingInfo& setting, const std::string& text, int* value)
{
	switch (setting.kind)
	{
	case CIV_SETTING_KIND_ON_OFF:
		if (text != "on" && text != "off")
			return false;
		*value = text == "on" ? 1 : 0;
		return true;
	case CIV_SETTING_KIND_NUMBER:
	{
		int n = 0;
		if (!CivParseInt(text, &n) || n < setting.minValue || n > setting.maxValue)
			return false;
		*value = n;
		return true;
	}
	case CIV_SETTING_KIND_CHOICE:
		for (size_t i = 0; i < setting.choices.size(); ++i)
		{
			if (setting.choices[i].name != text)
				continue;
			*value = (int)i;
			return true;
		}
		return false;
	}
	return false;
}

std::string CivSettingText(const CivSettingInfo& setting, int value)
{
	if (setting.kind == CIV_SETTING_KIND_ON_OFF)
		return value ? "on" : "off";
	if (setting.kind == CIV_SETTING_KIND_CHOICE)
		return value >= 0 && value < (int)setting.choices.size() ? setting.choices[value].name : std::string();
	char digits[16];
	sprintf_s(digits, "%d", value);
	return digits;
}

const std::string* CivChosenText(const CivChosenSettings& chosen, const std::string& key, const std::string& name)
{
	for (size_t i = 0; i < chosen.size(); ++i)
		if (CivSameText(chosen[i].key, key) && chosen[i].name == name)
			return &chosen[i].value;
	return 0;
}

int CivChosenValue(const CivChosenSettings& chosen, const std::string& key, const CivSettingInfo& setting)
{
	const std::string* text = CivChosenText(chosen, key, setting.name);
	int value = setting.defaultValue;
	if (text && CivSettingValueOf(setting, *text, &value))
		return value;
	return setting.defaultValue;
}

int CivSettingsOnOffIndex(int plugin, const char* name)
{
	const std::vector<CivPluginSetting>& settings = CivHostRecord(plugin).settings;
	for (size_t i = 0; name && i < settings.size(); ++i)
		if (settings[i].info.name == name && settings[i].info.kind == CIV_SETTING_KIND_ON_OFF)
			return (int)i;
	return -1;
}

void CivSettingsSwitchOff(int plugin, int setting, const std::string& reason)
{
	CivPluginSetting& s = CivHostRecord(plugin).settings[setting];
	if (!s.value && s.switchedOff.empty())
		return;
	s.value = 0;
	s.switchedOff = reason;
	CivHostLog("Plugin %s: its setting %s was switched off for this game. %s", CivHostPluginName(plugin), s.info.name.c_str(), reason.c_str());
}

bool CivSettingsGet(int plugin, const char* name, int* value)
{
	if (plugin < 0 || plugin >= (int)CivHostPlugins().size() || !value)
		return false;
	const CivPluginSetting* setting = name ? CivSettingNamed(CivHostRecord(plugin), name) : 0;
	if (setting)
	{
		*value = setting->value;
		return true;
	}
	CivHostLog("Plugin %s read the setting %s, which its description does not list.", CivHostPluginName(plugin), name ? name : "");
	return false;
}

const CivPluginRecord* CivSettingsRunningPlugin(const std::string& modId, const std::string& pluginId)
{
	const std::vector<CivPluginRecord>& plugins = CivHostPlugins();
	for (size_t i = 0; i < plugins.size(); ++i)
		if (CivSameSaveKey(plugins[i], modId, pluginId) && CivHostRunning(plugins[i]))
			return &plugins[i];
	return 0;
}

const CivPluginSetting* CivSettingNamed(const CivPluginRecord& plugin, const std::string& name)
{
	for (size_t i = 0; i < plugin.settings.size(); ++i)
		if (plugin.settings[i].info.name == name)
			return &plugin.settings[i];
	return 0;
}

bool CivSettingsIsRunning(int plugin, const char* modId, const char* pluginId)
{
	if (plugin < 0 || plugin >= (int)CivHostPlugins().size() || !pluginId)
		return false;
	return CivSettingsRunningPlugin(modId && *modId ? modId : CivHostRecord(plugin).modId, pluginId) != 0;
}

CivChosenSettings CivHostGameSettings()
{
	CivChosenSettings settings;
	const std::vector<CivPluginRecord>& plugins = CivHostPlugins();
	for (size_t i = 0; i < plugins.size(); ++i)
	{
		if (!CivHostRunning(plugins[i]))
			continue;
		for (size_t j = 0; j < plugins[i].settings.size(); ++j)
		{
			const CivPluginSetting& s = plugins[i].settings[j];
			const CivChosenSetting game = {CivPluginKey(plugins[i].modId, plugins[i].pluginId), s.info.name, CivSettingText(s.info, s.value)};
			settings.push_back(game);
		}
	}
	return settings;
}
