// Shared value types of deps_filter.
#pragma once

#include <compare>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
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

/* The pom sections dependencies are read from. */
enum class PomSection
{
    dependencies,           // <dependencies>
    dependency_management,  // <dependencyManagement><dependencies>
    plugins,                // <build><plugins>
    plugin_management,      // <build><pluginManagement><plugins>
};

/* The element name Maven uses: "dependencyManagement", ... */
std::string_view to_string(PomSection section);

/*
 * Where in a pom a dependency was declared: the section, and the profile
 * it is in (empty outside <profiles>). Profiles are all read, active or
 * not: which one is active is only known when Maven runs.
 */
struct Origin
{
        std::string profile;  // <profile><id>, empty outside profiles
        PomSection  section {PomSection::dependencies};

        auto operator<=>(const Origin&) const = default;
        bool operator==(const Origin&) const  = default;

        /* "dependencies", or "profile:dev/plugins" in a profile. */
        std::string to_string() const;
};

/* One <dependency> or <plugin> of a pom, and where it was declared. */
struct PomEntry
{
        Dependency dependency;
        Origin     origin;

        bool operator==(const PomEntry&) const = default;
};

using PomEntryList = std::vector< PomEntry >;

/* Every place each dependency was declared, over all poms: sorted, without
 * duplicates, outside profiles first. */
using OriginIndex = std::map< Dependency, std::vector< Origin > >;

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
        PomEntryList               entries;  // in the order of the file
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
