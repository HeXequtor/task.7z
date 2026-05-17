#pragma once

#include "target.hpp"
#include <vector>
#include <string>

std::vector<Target> parse_targets(const std::string& filename);
