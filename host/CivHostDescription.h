#pragma once

#include <string>
#include <vector>

// Another plugin that a description names, by its mod's ID and its plugin ID.
struct CivPluginRef
{
	std::string modId;
	std::string pluginId;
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
};

// False, with problem saying why, when the text has a line without a tab, lacks a record a description needs, holds one
// twice, or holds one with the wrong number of fields or an empty ID, name, plugin ID or event name. A record that names
// another plugin with an empty mod ID names a plugin of ownModId, the describing plugin's mod.
bool CivReadDescription(const std::string& text, const std::string& ownModId, CivPluginDescription* description, std::string* problem);
