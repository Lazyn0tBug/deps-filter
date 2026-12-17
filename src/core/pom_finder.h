// Finding pom files under a directory.
#pragma once

#include "core/types.h"

#include <filesystem>
#include <string>
#include <vector>

namespace deps_filter
{
/* Build output, VCS data and IDE state: target/, node_modules/, .git/,
 * .svn/, .hg/, .idea/, .gradle/. Their pom copies are not sources. */
bool is_skipped_directory(const std::filesystem::path& dir);

/* Any *.xml (any case) whose name contains "pom" (pom.xml, pom-dev.xml, ...)
 * except generated flattened poms. */
bool is_pom_file(const std::filesystem::path& file);

/* What a directory walk found, and what it could not look at. */
struct PomDiscovery
{
        PathList                   files;   // sorted
        std::vector< std::string > errors;  // non-empty: the walk was cut short
};

/*
 * Walk input_directory recursively. Directories that cannot be opened are
 * skipped; any other error stops the walk and is returned in `errors`, so
 * the caller can report the result as incomplete. The file list is sorted,
 * so every run and every backend sees the same order. Throws
 * std::runtime_error when input_directory itself cannot be walked.
 */
PomDiscovery find_pom_files(const std::filesystem::path& input_directory);
}  // namespace deps_filter
