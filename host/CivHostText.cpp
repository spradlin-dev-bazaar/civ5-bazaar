#include "CivHostText.h"

#include <limits.h>

std::vector<std::string> CivSplit(const std::string& text, char separator)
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

bool CivParseInt(const std::string& text, int* value)
{
	const size_t first = !text.empty() && text[0] == '-' ? 1 : 0;
	if (text.size() == first || text.size() - first > 10)
		return false;
	__int64 n = 0;
	for (size_t i = first; i < text.size(); ++i)
	{
		if (text[i] < '0' || text[i] > '9')
			return false;
		n = n * 10 + (text[i] - '0');
	}
	if (first)
		n = -n;
	if (n < INT_MIN || n > INT_MAX)
		return false;
	*value = (int)n;
	return true;
}

std::string CivNameList(const std::vector<std::string>& names)
{
	std::string list;
	for (size_t i = 0; i < names.size(); ++i)
		list += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
	return list;
}
