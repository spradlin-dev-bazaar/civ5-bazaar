#pragma once

#include <string>
#include <vector>

// The parts between separators: an empty text gives one empty part, and a separator at the end an empty last part.
std::vector<std::string> CivSplit(const std::string& text, char separator);
// Only digits, after an optional minus sign, that fit in an int.
bool CivParseInt(const std::string& text, int* value);
std::string CivNameList(const std::vector<std::string>& names);
