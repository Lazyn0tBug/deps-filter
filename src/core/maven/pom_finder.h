// Finding pom files under a directory.
#pragma once

#include "core/model/types.h"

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
        PathList files;  // sorted
        // one "path: reason" per place the walk could not look into (a
        // directory it could not open or finish listing, an entry whose type
        // it could not get, a pom link that leads nowhere), sorted; non-empty
        // means pom files may be missing
        std::vector< std::string > errors;
};

/*
 * Walk input_directory recursively, skipping is_skipped_directory ones.
 * Links are not followed into directories (as std::filesystem's recursive
 * iterator does by default), but a link named like a pom is read when it
 * leads to a file. A directory that cannot be opened or listed is recorded
 * in `errors` and the walk goes on with the rest, so one unreadable folder
 * neither hides the others nor goes unnoticed. Errors are also logged.
 * Throws std::runtime_error when input_directory itself is not a directory
 * or cannot be opened: then there is nothing to report on.
 */
PomDiscovery find_pom_files(const std::filesystem::path& input_directory);
}  // namespace deps_filter
