#include "CivHostOrder.h"
#include "CivHostPath.h"
#include "CivHostReport.h"
#include "CivHostSettings.h"
#include "CivHostText.h"

namespace
{
	const char* const kLoad = "load";
	const char* const kSkip = "skip";
	const char* const kSetting = "setting";

	bool Contains(const std::vector<std::string>& keys, const std::string& key)
	{
		for (size_t i = 0; i < keys.size(); ++i)
			if (CivSameText(keys[i], key))
				return true;
		return false;
	}

	// Tabs and line breaks separate the saved fields, so none may appear inside one.
	std::string Field(const std::string& text)
	{
		std::string field = text;
		for (size_t i = 0; i < field.size(); ++i)
			if (field[i] == '\t' || field[i] == '\r' || field[i] == '\n')
				field[i] = ' ';
		return field;
	}

	// The file keeps a key's mod ID and its plugin ID or file name in two fields.
	std::string KeyFields(const std::string& key)
	{
		const size_t tab = key.find('\t');
		return tab == std::string::npos ? "\t" + Field(key) : Field(key.substr(0, tab)) + "\t" + Field(key.substr(tab + 1));
	}

	// A choice is saved on one plugin's line but holds for both, so each of the two rows lists the other.
	std::vector<std::string> UseBothPartners(const std::vector<CivPlacedPlugin>& placed, const std::string& key)
	{
		std::vector<std::string> partners;
		for (size_t i = 0; i < placed.size(); ++i)
		{
			const CivOrderEntry& choice = placed[i].choice;
			for (size_t j = 0; j < choice.useBothWith.size(); ++j)
			{
				const std::string& a = choice.key;
				const std::string& b = choice.useBothWith[j];
				const std::string partner = CivSameText(a, key) ? b : (CivSameText(b, key) ? a : std::string());
				if (!partner.empty() && !Contains(partners, partner))
					partners.push_back(partner);
			}
		}
		return partners;
	}

	bool HasSetting(const std::vector<CivOrderSetting>& settings, const std::string& name)
	{
		for (size_t i = 0; i < settings.size(); ++i)
			if (settings[i].name == name)
				return true;
		return false;
	}

	void SetValue(std::vector<CivOrderSetting>* settings, const CivOrderSetting& setting)
	{
		for (size_t i = 0; i < settings->size(); ++i)
		{
			if ((*settings)[i].name == setting.name)
			{
				(*settings)[i].value = setting.value;
				return;
			}
		}
		settings->push_back(setting);
	}

	CivOrderEntry* EntryOf(std::vector<CivOrderEntry>* order, const std::string& key)
	{
		for (size_t i = 0; i < order->size(); ++i)
			if (CivSameText((*order)[i].key, key))
				return &(*order)[i];
		return 0;
	}

	const CivPluginRecord* RunningRecord(const std::vector<CivPluginRecord>& plugins, const std::string& key)
	{
		for (size_t i = 0; i < plugins.size(); ++i)
			if (CivSameText(plugins[i].key, key) && CivHostRunning(plugins[i]))
				return &plugins[i];
		return 0;
	}

	bool TakeLoadedRow(const std::vector<CivPluginReportRow>& loaded, const std::string& key, std::vector<bool>* taken,
		CivPluginReportRow* row)
	{
		for (size_t i = 0; i < loaded.size(); ++i)
		{
			if ((*taken)[i] || !CivSameText(loaded[i].key, key))
				continue;
			(*taken)[i] = true;
			*row = loaded[i];
			return true;
		}
		return false;
	}
}

std::vector<CivPlacedPlugin> CivPlacePlugins(const std::vector<CivFoundPlugin>& found, const std::vector<CivOrderEntry>& wanted)
{
	std::vector<bool> placed(found.size(), false);
	std::vector<CivPlacedPlugin> order;
	for (size_t w = 0; w < wanted.size(); ++w)
	{
		for (size_t f = 0; f < found.size(); ++f)
		{
			if (placed[f] || !CivSameText(found[f].file.key, wanted[w].key))
				continue;
			placed[f] = true;
			CivOrderEntry choice = wanted[w];
			choice.key = found[f].file.key;
			order.push_back(CivPlacedPlugin(found[f], choice));
			break;
		}
	}
	for (size_t f = 0; f < found.size(); ++f)
	{
		if (placed[f])
			continue;
		CivOrderEntry choice;
		choice.key = found[f].file.key;
		order.push_back(CivPlacedPlugin(found[f], choice));
	}
	return order;
}

std::vector<CivPluginFile> CivPluginsToLoad(const std::vector<CivPlacedPlugin>& placed)
{
	std::vector<CivPluginFile> files;
	for (size_t i = 0; i < placed.size(); ++i)
		if (!placed[i].choice.skip && placed[i].plugin.notLoaded.empty())
			files.push_back(placed[i].plugin.file);
	return files;
}

std::vector<CivOrderEntry> CivKeepUnlisted(const std::vector<CivOrderEntry>& order, const std::vector<CivOrderEntry>& saved)
{
	std::vector<CivOrderEntry> kept = order;
	for (size_t s = 0; s < saved.size(); ++s)
	{
		CivOrderEntry* listed = EntryOf(&kept, saved[s].key);
		if (!listed)
		{
			kept.push_back(saved[s]);
			continue;
		}
		for (size_t i = 0; i < saved[s].settings.size(); ++i)
			if (!HasSetting(listed->settings, saved[s].settings[i].name))
				listed->settings.push_back(saved[s].settings[i]);
	}
	return kept;
}

std::vector<CivOrderEntry> CivWithoutStartingValues(const std::vector<CivOrderEntry>& order, const std::vector<CivPluginRecord>& plugins)
{
	std::vector<CivOrderEntry> kept = order;
	for (size_t e = 0; e < kept.size(); ++e)
	{
		const CivPluginRecord* plugin = RunningRecord(plugins, kept[e].key);
		if (!plugin)
			continue;
		std::vector<CivOrderSetting> settings;
		for (size_t i = 0; i < kept[e].settings.size(); ++i)
		{
			const CivOrderSetting& chosen = kept[e].settings[i];
			const CivPluginSetting* setting = CivSettingNamed(*plugin, chosen.name);
			int value = 0;
			if (!setting || (CivSettingValueOf(setting->info, chosen.value, &value) && value != setting->info.defaultValue))
				settings.push_back(chosen);
		}
		kept[e].settings = settings;
	}
	return kept;
}

CivChosenSettings CivChosenFrom(const std::vector<CivPlacedPlugin>& placed)
{
	CivChosenSettings chosen;
	for (size_t i = 0; i < placed.size(); ++i)
	{
		const std::vector<CivOrderSetting>& settings = placed[i].choice.settings;
		for (size_t j = 0; j < settings.size(); ++j)
		{
			const CivChosenSetting setting = {placed[i].plugin.file.key, settings[j].name, settings[j].value};
			chosen.push_back(setting);
		}
	}
	return chosen;
}

std::string CivFormatOrder(const std::vector<CivOrderEntry>& order)
{
	std::string text;
	for (size_t i = 0; i < order.size(); ++i)
	{
		const CivOrderEntry& e = order[i];
		text += std::string(e.skip ? kSkip : kLoad) + "\t" + KeyFields(e.key);
		for (size_t j = 0; j < e.useBothWith.size(); ++j)
			text += "\t" + KeyFields(e.useBothWith[j]);
		text += "\r\n";
		for (size_t j = 0; j < e.settings.size(); ++j)
			text += std::string(kSetting) + "\t" + KeyFields(e.key) + "\t" + Field(e.settings[j].name) + "\t" + Field(e.settings[j].value) + "\r\n";
	}
	return text;
}

std::vector<CivOrderEntry> CivParseOrder(const std::string& text)
{
	std::vector<CivOrderEntry> order;
	std::vector<std::pair<std::string, CivOrderSetting> > settings;
	const char* const bom = "\xEF\xBB\xBF";
	const std::vector<std::string> lines = CivSplit(text.compare(0, 3, bom) == 0 ? text.substr(3) : text, '\n');
	for (size_t i = 0; i < lines.size(); ++i)
	{
		std::string line = lines[i];
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);
		const std::vector<std::string> fields = CivSplit(line, '\t');
		if (fields.size() == 5 && fields[0] == kSetting && !fields[2].empty() && !fields[3].empty())
		{
			const CivOrderSetting setting = {fields[3], fields[4]};
			settings.push_back(std::make_pair(CivPluginKey(fields[1], fields[2]), setting));
			continue;
		}
		if (fields.size() < 3 || fields[2].empty() || (fields[0] != kLoad && fields[0] != kSkip))
			continue;
		CivOrderEntry entry;
		entry.skip = fields[0] == kSkip;
		entry.key = CivPluginKey(fields[1], fields[2]);
		for (size_t j = 3; j + 1 < fields.size(); j += 2)
			if (!fields[j + 1].empty())
				entry.useBothWith.push_back(CivPluginKey(fields[j], fields[j + 1]));
		order.push_back(entry);
	}
	for (size_t i = 0; i < settings.size(); ++i)
		if (CivOrderEntry* entry = EntryOf(&order, settings[i].first))
			SetValue(&entry->settings, settings[i].second);
	return order;
}

CivKeyPairs CivUseBothPairs(const std::vector<CivPlacedPlugin>& placed)
{
	CivKeyPairs pairs;
	for (size_t i = 0; i < placed.size(); ++i)
	{
		const CivOrderEntry& choice = placed[i].choice;
		for (size_t j = 0; j < choice.useBothWith.size(); ++j)
			pairs.push_back(CivKeyPair(choice.key, choice.useBothWith[j]));
	}
	return pairs;
}

std::vector<std::string> CivNotLoadedLines(const std::vector<CivPlacedPlugin>& placed)
{
	std::vector<std::string> lines;
	for (size_t i = 0; i < placed.size(); ++i)
	{
		const CivFoundPlugin& plugin = placed[i].plugin;
		if (placed[i].choice.skip || plugin.notLoaded.empty())
			continue;
		const std::string file = CivFileName(plugin.file.path);
		const std::string named = CivSameText(plugin.file.name, file) ? file : plugin.file.name + " (" + file + ")";
		lines.push_back(named + ": " + plugin.notLoaded);
	}
	return lines;
}

std::vector<CivPluginReportRow> CivOrderReportRows(const std::vector<CivPlacedPlugin>& placed,
	const std::vector<CivPluginReportRow>& loaded)
{
	std::vector<CivPluginReportRow> rows;
	std::vector<bool> taken(loaded.size(), false);
	for (size_t i = 0; i < placed.size(); ++i)
	{
		const CivPlacedPlugin& p = placed[i];
		CivPluginReportRow row;
		row.name = p.plugin.file.name;
		row.version = p.plugin.version;
		if (p.choice.skip)
		{
			row.status = CIV_REPORT_SKIPPED;
			row.skipped = true;
		}
		else if (!p.plugin.notLoaded.empty())
		{
			row.status = CIV_REPORT_NOT_LOADED;
			row.problems = p.plugin.notLoaded;
			row.failed = true;
		}
		else if (!TakeLoadedRow(loaded, p.plugin.file.key, &taken, &row))
		{
			row.status = CIV_REPORT_NOT_LOADED;
			row.failed = true;
		}
		row.key = p.plugin.file.key;
		row.file = CivFileName(p.plugin.file.path);
		row.useBothWith = UseBothPartners(placed, p.plugin.file.key);
		if (!p.plugin.note.empty())
			row.problems += (row.problems.empty() ? "" : "\n") + p.plugin.note;
		rows.push_back(row);
	}
	return rows;
}

std::vector<CivPluginReportRow> CivWithNote(const char* warning, const std::vector<CivPluginReportRow>& rows)
{
	std::vector<CivPluginReportRow> noted;
	if (warning)
	{
		CivPluginReportRow note;
		note.name = "Bazaar";
		note.status = CIV_REPORT_WARNING;
		note.problems = warning;
		noted.push_back(note);
	}
	noted.insert(noted.end(), rows.begin(), rows.end());
	return noted;
}
