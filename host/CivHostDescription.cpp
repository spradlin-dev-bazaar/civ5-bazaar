#include "CivHostDescription.h"
#include "CivHostText.h"

namespace
{
	struct Field
	{
		const char* kind;
		std::string* value;
		bool mayBeEmpty;
		bool seen;
	};

	struct PendingChoice
	{
		std::string setting;
		CivSettingChoice choice;
	};

	bool IsName(const std::string& name)
	{
		if (name.empty())
			return false;
		for (size_t i = 0; i < name.size(); ++i)
		{
			const char c = name[i];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
				return false;
		}
		return true;
	}

	bool ReadRef(const std::vector<std::string>& parts, const std::string& ownModId, bool maySetting, CivPluginRef* ref, std::string* problem)
	{
		const size_t most = maySetting ? 4 : 3;
		if (parts.size() < 3 || parts.size() > most || parts[2].empty() || (parts.size() == 4 && parts[3].empty()))
		{
			*problem = "gives a " + parts[0] + " record that has no plugin ID, or that is missing a field or has an extra field";
			return false;
		}
		ref->modId = parts[1].empty() ? ownModId : parts[1];
		ref->pluginId = parts[2];
		ref->setting = parts.size() == 4 ? parts[3] : std::string();
		return true;
	}

	bool ReadSetting(const std::vector<std::string>& parts, CivSettingInfo* setting, std::string* defaultChoice, std::string* problem)
	{
		const std::string name = parts.size() > 1 ? parts[1] : std::string();
		const std::string kind = parts.size() > 2 ? parts[2] : std::string();
		const size_t fields = kind == "number" ? 8 : 6;
		if (!IsName(name))
		{
			*problem = "gives a setting whose name is empty or holds a character other than a letter, a digit or an underscore";
			return false;
		}
		if (kind != "on-off" && kind != "number" && kind != "choice")
		{
			*problem = "gives the setting " + name + " a kind other than on-off, number or choice";
			return false;
		}
		if (parts.size() != fields || parts[3].empty())
		{
			*problem = "gives the setting " + name + " with no label, or with a field missing or an extra field";
			return false;
		}
		setting->name = name;
		setting->label = parts[3];
		setting->help = parts[4];
		if (kind == "on-off")
		{
			setting->kind = CIV_SETTING_KIND_ON_OFF;
			if (parts[5] != "true" && parts[5] != "false")
			{
				*problem = "gives the on-or-off setting " + name + " a starting value other than true or false";
				return false;
			}
			setting->defaultValue = parts[5] == "true" ? 1 : 0;
			return true;
		}
		if (kind == "choice")
		{
			setting->kind = CIV_SETTING_KIND_CHOICE;
			*defaultChoice = parts[5];
			return true;
		}
		setting->kind = CIV_SETTING_KIND_NUMBER;
		if (!CivParseInt(parts[5], &setting->defaultValue) || !CivParseInt(parts[6], &setting->minValue) || !CivParseInt(parts[7], &setting->maxValue))
		{
			*problem = "gives the number setting " + name + " a value, lowest or highest that is not a whole number written in digits";
			return false;
		}
		if (setting->minValue > setting->maxValue || setting->defaultValue < setting->minValue || setting->defaultValue > setting->maxValue)
		{
			*problem = "gives the number setting " + name + " a starting value outside its lowest and highest";
			return false;
		}
		return true;
	}

	int SettingIndex(const std::vector<CivSettingInfo>& settings, const std::string& name)
	{
		for (size_t i = 0; i < settings.size(); ++i)
			if (settings[i].name == name)
				return (int)i;
		return -1;
	}

	int ChoiceIndex(const CivSettingInfo& setting, const std::string& name)
	{
		for (size_t i = 0; i < setting.choices.size(); ++i)
			if (setting.choices[i].name == name)
				return (int)i;
		return -1;
	}

	// Choices may come before or after their setting, so they are attached once every line has been read.
	bool AttachChoices(CivPluginDescription* description, const std::vector<PendingChoice>& pending, const std::vector<std::string>& defaults,
		std::string* problem)
	{
		for (size_t i = 0; i < pending.size(); ++i)
		{
			const int index = SettingIndex(description->settings, pending[i].setting);
			CivSettingInfo* setting = index < 0 ? 0 : &description->settings[index];
			if (!setting || setting->kind != CIV_SETTING_KIND_CHOICE)
			{
				*problem = "gives the choice " + pending[i].choice.name + " to " + pending[i].setting + ", which is not a choice setting it gives";
				return false;
			}
			if (ChoiceIndex(*setting, pending[i].choice.name) >= 0)
			{
				*problem = "gives the setting " + setting->name + " the choice " + pending[i].choice.name + " twice";
				return false;
			}
			setting->choices.push_back(pending[i].choice);
		}
		for (size_t i = 0; i < description->settings.size(); ++i)
		{
			CivSettingInfo& setting = description->settings[i];
			if (setting.kind != CIV_SETTING_KIND_CHOICE)
				continue;
			setting.defaultValue = ChoiceIndex(setting, defaults[i]);
			if (setting.defaultValue < 0)
			{
				*problem = "gives the choice setting " + setting.name + " a starting choice that is not one of its choices";
				return false;
			}
			setting.minValue = 0;
			setting.maxValue = (int)setting.choices.size() - 1;
		}
		return true;
	}

	bool CheckConflictSettings(const CivPluginDescription& description, std::string* problem)
	{
		for (size_t i = 0; i < description.conflictsWith.size(); ++i)
		{
			const std::string& name = description.conflictsWith[i].setting;
			if (name.empty())
				continue;
			const CivSettingInfo* setting = CivFindSetting(description.settings, name);
			if (!setting || setting->kind != CIV_SETTING_KIND_ON_OFF)
			{
				*problem = "names " + name + " in a conflict, which is not an on-or-off setting it gives";
				return false;
			}
		}
		return true;
	}
}

bool CivReadDescription(const std::string& text, const std::string& ownModId, CivPluginDescription* description, std::string* problem)
{
	*description = CivPluginDescription();
	Field fields[] = {
		{"id", &description->id, false, false},
		{"name", &description->name, false, false},
		{"version", &description->version, true, false},
	};
	const size_t fieldCount = sizeof(fields) / sizeof(fields[0]);
	std::vector<PendingChoice> choices;
	std::vector<std::string> defaultChoices;
	const std::vector<std::string> lines = CivSplit(text, '\n');
	for (size_t i = 0; i < lines.size(); ++i)
	{
		if (lines[i].empty())
			continue;
		const std::vector<std::string> parts = CivSplit(lines[i], '\t');
		if (parts.size() < 2)
		{
			*problem = "has a line with text but no tab";
			return false;
		}
		if (parts[0] == "depends" || parts[0] == "conflicts")
		{
			CivPluginRef ref;
			if (!ReadRef(parts, ownModId, parts[0] == "conflicts", &ref, problem))
				return false;
			(parts[0] == "depends" ? description->dependsOn : description->conflictsWith).push_back(ref);
			continue;
		}
		if (parts[0] == "event")
		{
			if (parts.size() != 2 || parts[1].empty())
			{
				*problem = "gives an event record that has no name, or that holds an extra tab";
				return false;
			}
			description->events.push_back(parts[1]);
			continue;
		}
		if (parts[0] == "setting")
		{
			CivSettingInfo setting;
			std::string defaultChoice;
			if (!ReadSetting(parts, &setting, &defaultChoice, problem))
				return false;
			if (CivFindSetting(description->settings, setting.name))
			{
				*problem = "gives the setting " + setting.name + " twice";
				return false;
			}
			description->settings.push_back(setting);
			defaultChoices.push_back(defaultChoice);
			continue;
		}
		if (parts[0] == "choice")
		{
			if (parts.size() != 4 || !IsName(parts[2]) || parts[3].empty())
			{
				*problem = "gives a choice record whose name is empty or holds a character other than a letter, a digit or an "
					"underscore, or that has no label, or a field missing or an extra field";
				return false;
			}
			const PendingChoice choice = {parts[1], {parts[2], parts[3]}};
			choices.push_back(choice);
			continue;
		}
		for (size_t f = 0; f < fieldCount; ++f)
		{
			if (parts[0] != fields[f].kind)
				continue;
			if (fields[f].seen)
			{
				*problem = "gives its " + parts[0] + " twice";
				return false;
			}
			if (parts.size() != 2 || (parts[1].empty() && !fields[f].mayBeEmpty))
			{
				*problem = "gives its " + parts[0] + " empty or with an extra tab";
				return false;
			}
			fields[f].seen = true;
			*fields[f].value = parts[1];
		}
	}
	for (size_t f = 0; f < fieldCount; ++f)
	{
		if (!fields[f].seen)
		{
			*problem = std::string("gives no ") + fields[f].kind;
			return false;
		}
	}
	return AttachChoices(description, choices, defaultChoices, problem) && CheckConflictSettings(*description, problem);
}

const CivSettingInfo* CivFindSetting(const std::vector<CivSettingInfo>& settings, const std::string& name)
{
	const int index = SettingIndex(settings, name);
	return index < 0 ? 0 : &settings[index];
}

// A kind added to CivSettingKind without a case here fails the build.
#pragma warning(push)
#pragma warning(error : 4062)
const char* CivSettingKindName(CivSettingKind kind)
{
	switch (kind)
	{
	case CIV_SETTING_KIND_ON_OFF:
		return "on-off";
	case CIV_SETTING_KIND_NUMBER:
		return "number";
	case CIV_SETTING_KIND_CHOICE:
		return "choice";
	}
	return "";
}
#pragma warning(pop)
