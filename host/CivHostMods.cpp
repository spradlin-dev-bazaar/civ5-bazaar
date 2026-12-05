#include "CivHostMods.h"
#include "CivHostDescription.h"
#include "CivHostImage.h"
#include "CivHostPath.h"
#include "CivHostReport.h"

namespace
{
	std::string WindowsPath(const std::string& path)
	{
		std::string out = path;
		for (size_t i = 0; i < out.size(); ++i)
			if (out[i] == '/')
				out[i] = '\\';
		return out;
	}

	bool IsDll(const std::string& fileName)
	{
		return fileName.size() > 4 && CivSameText(fileName.substr(fileName.size() - 4), ".dll");
	}
}

void CivAddModRow(std::vector<CivActiveMod>* mods, const std::string& id, int version, const std::string& affectsSavedGames,
	const std::string& path, bool imported)
{
	if (mods->empty() || mods->back().id != id || mods->back().version != version)
	{
		CivActiveMod mod;
		mod.id = id;
		mod.version = version;
		mod.affectsSavedGames = affectsSavedGames == "1";
		mods->push_back(mod);
	}
	if (path.empty())
		return;
	CivModFile file;
	file.path = path;
	file.imported = imported;
	mods->back().files.push_back(file);
}

std::string CivModImportedFilePath(const CivActiveMod& mod, const std::string& fileName)
{
	std::string found;
	for (size_t i = 0; i < mod.files.size(); ++i)
		if (mod.files[i].imported && CivSameText(CivFileName(mod.files[i].path), fileName))
			found = WindowsPath(mod.files[i].path);
	return found;
}

std::vector<CivFoundPlugin> CivFindPlugins(const std::vector<CivActiveMod>& mods)
{
	std::vector<CivFoundPlugin> found;
	for (size_t m = 0; m < mods.size(); ++m)
	{
		for (size_t f = 0; f < mods[m].files.size(); ++f)
		{
			const std::string path = WindowsPath(mods[m].files[f].path);
			const std::string fileName = CivFileName(path);
			if (!IsDll(fileName))
				continue;
			const std::string fullPath = CivFullPath(path);
			const CivPluginImage image = CivImageReadPlugin(fullPath);
			if (image.versionRead == CIV_EXPORT_NOT_OPENED)
				CivHostLog("Windows could not open %s (error %lu), so Bazaar could not tell whether it holds a plugin.", fullPath.c_str(),
					image.openError);
			if (image.versionRead != CIV_EXPORT_FOUND)
				continue;
			CivPluginDescription description;
			std::string problem;
			const bool described = image.descriptionRead == CIV_EXPORT_FOUND && CivReadDescription(image.description, &description, &problem);
			CivFoundPlugin plugin(CivPluginFile(path, mods[m].id, described ? CivPluginKey(mods[m].id, description.id) : std::string()));
			plugin.name = described ? description.name : fileName;
			plugin.version = described ? description.version : std::string();
			for (size_t d = 0; described && d < description.dependsOn.size(); ++d)
			{
				const CivPluginRef needed = CivResolveRef(description.dependsOn[d], mods[m].id);
				plugin.dependsOn.push_back(CivPluginKey(needed.modId, needed.pluginId));
			}
			if (!mods[m].affectsSavedGames)
				plugin.notLoaded = CIV_REPORT_NOT_IN_SAVES;
			found.push_back(plugin);
		}
	}
	return found;
}
