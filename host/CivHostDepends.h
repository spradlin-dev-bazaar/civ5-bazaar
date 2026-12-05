#pragma once

#include "CivHostOrder.h"

#include <vector>

// The plugins with each one after the plugins it depends on, and otherwise in the order given. Plugins that depend on one
// another in a loop keep the order given, and each gets a note naming the others.
std::vector<CivPlacedPlugin> CivSortByDependencies(const std::vector<CivPlacedPlugin>& placed);
