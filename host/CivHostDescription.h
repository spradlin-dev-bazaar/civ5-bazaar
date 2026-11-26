#pragma once

#include <string>

// What a plugin says about itself in its description, which Bazaar reads from its file before running any of its code.
struct CivPluginDescription
{
	std::string id;
	std::string name;
	std::string version;
};

// False, with problem saying why, when the text has a line without a tab, lacks a record a description needs, holds one
// twice, or holds one with the wrong number of fields or an empty ID or name.
bool CivReadDescription(const std::string& text, CivPluginDescription* description, std::string* problem);
