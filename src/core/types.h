// Shared value types of deps_filter.
#pragma once

#include <compare>
#include <filesystem>
#include <string>
#include <vector>

namespace deps_filter
{
/*
 * One Maven coordinate. Coordinates keep the case written in the pom;
 * matching against filter rules is case-insensitive (see filter_rules.h).
 */
struct Dependency
{
        std::string group_id;
        std::string artifact_id;

        auto operator<=>(const Dependency &) const = default;
        bool operator==(const Dependency &) const  = default;

        std::string to_string() const
        {
            return group_id + ':' + artifact_id;
        }
};

using DependencyList = std::vector< Dependency >;
using PathList       = std::vector< std::filesystem::path >;

/*
 * What reading one pom file produced. A file that could not be read keeps
 * its error so the run can report it instead of silently dropping it.
 */
struct PomResult
{
        std::filesystem::path file;
        DependencyList        dependencies;
        std::string           error;  // empty when the file was read

        bool ok() const
        {
            return error.empty();
        }
};

using PomResultList = std::vector< PomResult >;

/* The two halves of the report. */
struct FilteredDependencies
{
        DependencyList new_deps;        // not covered by any filter rule
        DependencyList confirmed_deps;  // covered by a filter rule
};
}  // namespace deps_filter
