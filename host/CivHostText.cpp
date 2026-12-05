#include "CivHostText.h"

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
