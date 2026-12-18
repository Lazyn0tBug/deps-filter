// Reading dependencies from pom files.
#pragma once

#include "core/common/concurrency.h"
#include "core/model/types.h"

#include <cstddef>
#include <filesystem>

namespace deps_filter
{
/* Counts of what parse_poms produced. */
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
 * <profile>, each declaration with its Origin. Never throws: a file that
 * cannot be read comes back failed with its error set, and well-formed XML
 * whose root is not <project> comes back as not_a_pom.
 */
PomFile parse_pom(const std::filesystem::path& file) noexcept;

/*
 * Read every pom with the chosen backend and up to `jobs` worker threads.
 * One pom per file, in the order of `files`, whatever the backend; a file
 * that cannot be read gives a pom with its error, never an exception.
 */
PomFileList parse_poms(const PathList& files, ConcurrencyMode mode,
                       std::size_t jobs);

/* Count clean, warned and failed files. */
PomReadSummary count_pom_outcomes(const PomFileList& poms);

/* Log every warning and skipped non-pom (warn) and every failed file
 * (error) of `poms`, in the order of `poms`, each line starting with
 * the file it is about. */
void log_pom_diagnostics(const PomFileList& poms);

/* Every dependency of the files that were read, sorted and without
 * duplicates. */
CoordinateList unique_coordinates(const PomFileList& poms);

/* Every place each dependency of `poms` was declared. */
OriginIndex origins_by_coordinate(const PomFileList& poms);
}  // namespace deps_filter
