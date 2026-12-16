#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace open_potassium::roblox {

extern std::unordered_map<std::string, int> g_ClassSortPriority;
extern std::unordered_map<std::string, std::vector<std::string>> g_ServiceMembers;
const std::unordered_map<std::string, const char*>& get_explorer_class_icons();

} // namespace open_potassium::roblox
