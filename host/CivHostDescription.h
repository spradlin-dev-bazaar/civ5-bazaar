#pragma once

#include <string>
#include <vector>

// Another plugin that a description names: its mod's ID, empty for the describing plugin's own mod, and its plugin ID.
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

CivPluginRef CivResolveRef(const CivPluginRef& ref, const std::string& ownModId);

// False, with problem saying why, when the text has a line without a tab, lacks a record a description needs, holds one
// twice, or holds one with the wrong number of fields or an empty ID, name, plugin ID or event name.
bool CivReadDescription(const std::string& text, CivPluginDescription* description, std::string* problem);
