// Shared value types of deps_filter.
#pragma once

#include <compare>
#include <filesystem>
#include <string>
#include <vector>

namespace deps_filter
{
/*
 * One Maven coordinate, with the case written in the pom; filter rules
 * match it case-sensitively (see filter_rules.h).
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

/* How reading one pom file ended. */
enum class PomStatus
{
    read,       // read; it may still have warnings
    not_a_pom,  // well-formed XML whose root is not <project>: skipped
    failed,     // could not be read; its dependencies are missing
};

/*
 * What reading one pom file produced. A file that could not be read keeps
 * the reason so the run can report it instead of silently dropping it;
 * problems that did not stop the read (an entry skipped, a field missing)
 * are kept as warnings. Both are logged by the caller, in file order, so
 * the log reads the same whatever the concurrency mode.
 */
struct PomResult
{
        std::filesystem::path      file;
        DependencyList             dependencies;
        std::vector< std::string > warnings;
        PomStatus                  status {PomStatus::read};
        std::string                error;  // why it was not read, else empty

        bool failed() const
        {
            return status == PomStatus::failed;
        }
        bool clean() const
        {
            return status == PomStatus::read && warnings.empty();
        }
};

using PomResultList = std::vector< PomResult >;

/* A dependency a filter rule confirmed, with that rule as written. */
struct ConfirmedDependency
{
        Dependency  dependency;
        std::string rule;

        bool operator==(const ConfirmedDependency &) const = default;
};

using ConfirmedList = std::vector< ConfirmedDependency >;

/* The two halves of the report. */
struct FilteredDependencies
{
        // no rule, or an exclusion, decides these
        DependencyList new_deps;
        // a rule that is not an exclusion decides these
        ConfirmedList confirmed_deps;
};
}  // namespace deps_filter
