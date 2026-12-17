// Reading dependencies from pom files.
#pragma once

#include "core/concurrency.h"
#include "core/types.h"

#include <cstddef>
#include <filesystem>

namespace deps_filter
{
/* Counts of what read_pom_files produced. */
struct PomReadSummary
{
        std::size_t files {};          // pom files read or tried
        std::size_t clean {};          // read without any warning
        std::size_t with_warnings {};  // read, with at least one warning
        std::size_t not_a_pom {};      // XML, but not a pom: skipped
        std::size_t failed {};         // could not be read at all
        std::size_t warnings {};       // warnings over all files

        bool operator==(const PomReadSummary&) const = default;
};

/*
 * Read <dependencies>, <dependencyManagement>, <build><plugins> and
 * <build><pluginManagement> of one pom, and the same four sections of every
 * <profile>, each entry with its Origin. Never throws: a file that cannot be
 * read comes back failed with its error set, and well-formed XML whose root
 * is not <project> comes back as not_a_pom.
 */
PomResult read_pom_file(const std::filesystem::path& file) noexcept;

/*
 * Read every pom with the chosen backend and up to `jobs` worker threads.
 * One result per file, in the order of `files`, whatever the backend; a file
 * that cannot be read gives a result with its error, never an exception.
 */
PomResultList read_pom_files(const PathList& files, ConcurrencyMode mode,
                             std::size_t jobs);

/* Count clean, warned and failed files. */
PomReadSummary summarize(const PomResultList& results);

/* Log every warning and skipped non-pom (warn) and every failed file
 * (error) of `results`, in the order of `results`, each line starting with
 * the file it is about. */
void log_pom_results(const PomResultList& results);

/* Every dependency of the files that were read, sorted and without
 * duplicates. */
DependencyList merge_dependencies(const PomResultList& results);

/* Every place each dependency of `results` was declared. */
OriginIndex index_origins(const PomResultList& results);
}  // namespace deps_filter
