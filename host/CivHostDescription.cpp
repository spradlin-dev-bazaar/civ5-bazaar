#include "CivHostDescription.h"

#include <vector>

namespace
{
	std::vector<std::string> Split(const std::string& text, char separator)
	{
		std::vector<std::string> parts;
		size_t start = 0;
		for (;;)
		{
			const size_t end = text.find(separator, start);
			if (end == std::string::npos)
			{
				parts.push_back(text.substr(start));
				return parts;
			}
			parts.push_back(text.substr(start, end - start));
			start = end + 1;
		}
	}

	struct Field
	{
		const char* kind;
		std::string* value;
		bool mayBeEmpty;
		bool seen;
	};
}

bool CivReadDescription(const std::string& text, CivPluginDescription* description, std::string* problem)
{
	Field fields[] = {
		{"id", &description->id, false, false},
		{"name", &description->name, false, false},
		{"version", &description->version, true, false},
	};
	const size_t fieldCount = sizeof(fields) / sizeof(fields[0]);
	const std::vector<std::string> lines = Split(text, '\n');
	for (size_t i = 0; i < lines.size(); ++i)
	{
		if (lines[i].empty())
			continue;
		const std::vector<std::string> parts = Split(lines[i], '\t');
		if (parts.size() < 2)
		{
			*problem = "has a line with text but no tab";
			return false;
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
