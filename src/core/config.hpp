#pragma once

#include "types.hpp"
#include <string>
#include <vector>

namespace piko {

std::string default_config_dir();
std::string default_home_dir();
std::string path_join(const std::string& a, const std::string& b);
bool ensure_dir_exists(const std::string& path);
bool read_text_file(const std::string& path, std::string& out);
bool write_text_file(const std::string& path, const std::string& content, bool restrict_perms = false);
bool remove_file_if_exists(const std::string& path);
std::string generate_random_hex_token(size_t bytes = 16);

void sanitize_tab_order(int order[11]);
int sanitize_apps_max_count(int n);

Settings load_settings(const std::string& config_dir);
bool save_settings(const std::string& config_dir, const Settings& s);

std::vector<CalendarEvent> load_events(const std::string& config_dir);
bool save_events(const std::string& config_dir, const std::vector<CalendarEvent>& events);

std::vector<AppEntry> load_apps(const std::string& config_dir);
bool save_apps(const std::string& config_dir, const std::vector<AppEntry>& apps);

void load_chats(const std::string& config_dir, std::vector<ChatSession>& out_sessions, int& out_active_idx);
bool save_chats(const std::string& config_dir, const std::vector<ChatSession>& sessions, int active_idx);

bool load_runtime_info(const std::string& config_dir, RuntimeInfo& out);
bool save_runtime_info(const std::string& config_dir, const RuntimeInfo& info);
void remove_runtime_info(const std::string& config_dir);

} // namespace piko
