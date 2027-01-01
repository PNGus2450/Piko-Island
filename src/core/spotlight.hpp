#pragma once

#include "types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace piko {

// Security helpers for safe read-only file/folder indexing & execution
bool is_sensitive_segment_name(const std::string& name_lower);
bool is_sensitive_filename(const std::string& name_lower);
bool is_risky_executable_extension(const std::string& ext_lower);
std::vector<std::string> safe_spotlight_roots(const std::string& home_dir);
bool is_path_within_safe_roots(
    const std::string& raw_path,
    const std::vector<std::string>& canonical_roots);

// Bounded, read-only, non-symlink-following scan of safe user folders (Desktop, Documents, Downloads, Pictures, Music, Videos).
// Never reads file contents, never follows symlinks/junctions, never traverses hidden/credential/system dirs.
std::vector<SpotlightFileEntry> scan_safe_user_files(
    const std::string& home_dir,
    size_t max_entries = 3500,
    int max_depth = 4);

// Pure C++17 safe math & unit conversion evaluator (no eval, no shell, no network)
bool evaluate_spotlight_math(
    const std::string& query,
    Language lang,
    std::string& out_answer,
    std::string& out_detail);

// Unified Spotlight fuzzy ranking & result builder
std::vector<SpotlightResult> build_spotlight_results(
    const std::string& raw_query,
    SpotlightScope scope,
    Language lang,
    bool is_macos,
    const std::vector<AppEntry>& apps,
    const std::vector<SpotlightFileEntry>& files,
    const std::vector<ClipItem>& clips,
    size_t max_results = 28);

} // namespace piko
