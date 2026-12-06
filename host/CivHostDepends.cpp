#include "CivHostDepends.h"
#include "CivHostPath.h"
#include "CivHostRuntime.h"

namespace
{
	typedef std::vector<std::vector<bool> > Matrix;

	// needs[i][j]: plugin i depends on plugin j. A plugin that names itself, or another copy of itself, depends on nothing
	// by that, as at load.
	Matrix DirectNeeds(const std::vector<CivPlacedPlugin>& placed)
	{
		const size_t n = placed.size();
		Matrix needs(n, std::vector<bool>(n, false));
		for (size_t i = 0; i < n; ++i)
			for (size_t d = 0; d < placed[i].plugin.dependsOn.size(); ++d)
			{
				const std::string& key = placed[i].plugin.dependsOn[d];
				if (CivSameText(key, placed[i].plugin.file.key))
					continue;
				for (size_t j = 0; j < n; ++j)
					if (CivSameText(placed[j].plugin.file.key, key))
						needs[i][j] = true;
			}
		return needs;
	}

	Matrix Closure(Matrix reach)
	{
		const size_t n = reach.size();
		for (size_t k = 0; k < n; ++k)
			for (size_t i = 0; i < n; ++i)
				if (reach[i][k])
					for (size_t j = 0; j < n; ++j)
						if (reach[k][j])
							reach[i][j] = true;
		return reach;
	}

	std::string NameList(const std::vector<std::string>& names)
	{
		std::string list;
		for (size_t i = 0; i < names.size(); ++i)
			list += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
		return list;
	}

	// Places a plugin's loop, or the plugin alone, after everything outside it that it depends on.
	class Sorter
	{
	public:
		Sorter(const std::vector<CivPlacedPlugin>& placed, const Matrix& needs, const std::vector<size_t>& loop)
			: m_placed(placed), m_needs(needs), m_loop(loop), m_done(placed.size(), false)
		{
		}

		void Place(size_t first)
		{
			if (m_done[first])
				return;
			m_done[first] = true;
			const std::vector<size_t> members = Members(first);
			for (size_t m = 0; m < members.size(); ++m)
				for (size_t j = 0; j < m_placed.size(); ++j)
					if (m_needs[members[m]][j] && m_loop[j] != first)
						Place(m_loop[j]);
			for (size_t m = 0; m < members.size(); ++m)
			{
				m_sorted.push_back(m_placed[members[m]]);
				if (members.size() < 2)
					continue;
				std::vector<std::string> others;
				for (size_t k = 0; k < members.size(); ++k)
					if (k != m)
						others.push_back(m_placed[members[k]].plugin.file.name);
				m_sorted.back().plugin.note = CivHostFormat("It and %s depend on one another in a loop, so each one depends on another that is not loaded yet when it loads, and none of them loads.",
					NameList(others).c_str());
			}
		}

		const std::vector<CivPlacedPlugin>& Sorted() const
		{
			return m_sorted;
		}

	private:
		std::vector<size_t> Members(size_t first) const
		{
			std::vector<size_t> members;
			for (size_t i = 0; i < m_placed.size(); ++i)
				if (m_loop[i] == first)
					members.push_back(i);
			return members;
		}

		const std::vector<CivPlacedPlugin>& m_placed;
		const Matrix& m_needs;
		const std::vector<size_t>& m_loop;
		std::vector<bool> m_done;
		std::vector<CivPlacedPlugin> m_sorted;
	};
}

std::vector<CivPlacedPlugin> CivSortByDependencies(const std::vector<CivPlacedPlugin>& placed)
{
	const size_t n = placed.size();
	const Matrix needs = DirectNeeds(placed);
	const Matrix reach = Closure(needs);
	// The first plugin of each one's loop, or the plugin itself when it is in none.
	std::vector<size_t> loop(n);
	for (size_t i = 0; i < n; ++i)
	{
		loop[i] = i;
		for (size_t k = 0; k < i; ++k)
			if (reach[i][k] && reach[k][i])
			{
				loop[i] = k;
				break;
			}
	}
	Sorter sorter(placed, needs, loop);
	for (size_t i = 0; i < n; ++i)
		sorter.Place(loop[i]);
	return sorter.Sorted();
}
