// Reading dependencies from pom files.
#pragma once

#include "core/concurrency.h"
#include "core/types.h"

#include <cstddef>
#include <filesystem>

namespace deps_filter
{
/*
 * Read <dependencies>, <dependencyManagement>, <build><plugins> and
 * <build><pluginManagement> of one pom. Never throws: a file that cannot be
 * read is returned with its error set.
 */
PomResult read_pom_file(const std::filesystem::path& file) noexcept;

/*
 * Read every pom with the chosen backend and up to `jobs` worker threads.
 * One result per file, in the order of `files`, whatever the backend; a file
 * that cannot be read gives a result with its error, never an exception.
 */
PomResultList read_pom_files(const PathList& files, ConcurrencyMode mode,
                             std::size_t jobs);

/* Every dependency of the files that were read, sorted and without
 * duplicates. */
DependencyList merge_dependencies(const PomResultList& results);
}  // namespace deps_filter
