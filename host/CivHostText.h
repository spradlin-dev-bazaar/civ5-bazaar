#pragma once

#include <string>
#include <vector>

// The parts between separators: an empty text gives one empty part, and a separator at the end an empty last part.
std::vector<std::string> CivSplit(const std::string& text, char separator);
