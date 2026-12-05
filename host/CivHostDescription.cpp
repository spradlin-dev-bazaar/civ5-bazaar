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

	// A record that may appear any number of times, naming another plugin.
	std::vector<CivPluginRef>* RefList(CivPluginDescription* description, const std::string& kind)
	{
		if (kind == "depends")
			return &description->dependsOn;
		if (kind == "conflicts")
			return &description->conflictsWith;
		return 0;
	}
}

CivPluginRef CivResolveRef(const CivPluginRef& ref, const std::string& ownModId)
{
	const CivPluginRef resolved = {ref.modId.empty() ? ownModId : ref.modId, ref.pluginId};
	return resolved;
}

bool CivReadDescription(const std::string& text, CivPluginDescription* description, std::string* problem)
{
	*description = CivPluginDescription();
	Field fields[] = {
		{"id", &description->id, false, false},
		{"name", &description->name, false, false},
		{"version", &description->version, true, false},
	};
	const size_t fieldCount = sizeof(fields) / sizeof(fields[0]);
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
		if (std::vector<CivPluginRef>* refs = RefList(description, parts[0]))
		{
			if (parts.size() != 3 || parts[2].empty())
			{
				*problem = "gives a " + parts[0] + " record that has no plugin ID, or that is missing a field or has an extra field";
				return false;
			}
			const CivPluginRef ref = {parts[1], parts[2]};
			refs->push_back(ref);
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
	return true;
}
