// Shared value types of deps_filter.
#pragma once

#include <compare>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace deps_filter
{
/*
 * groupId:artifactId of a dependency or plugin, with the case written in
 * the pom: what filter rules match (case-sensitively, see rules/filter_rules.h)
 * and what the report lists. The version is left out on purpose.
 */
struct Coordinate
{
        std::string group_id;
        std::string artifact_id;

        auto operator<=>(const Coordinate &) const = default;
        bool operator==(const Coordinate &) const  = default;

        std::string to_string() const
        {
            return group_id + ':' + artifact_id;
        }
};

using CoordinateList = std::vector< Coordinate >;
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

/* One <dependency> or <plugin> of a pom: what it names, and where. */
struct Declaration
{
        Coordinate coordinate;
        Origin     origin;

        bool operator==(const Declaration&) const = default;
};

using DeclarationList = std::vector< Declaration >;

/* Every place each coordinate was declared, over all poms: sorted, without
 * duplicates, outside profiles first. */
using OriginIndex = std::map< Coordinate, std::vector< Origin > >;

/* <properties> of a pom or of one of its profiles: name -> value, trimmed,
 * as written (not expanded). */
using PropertyMap = std::map< std::string, std::string, std::less<> >;

/* groupId, artifactId and version (GAV) as written in the pom, trimmed;
 * any of them may be empty or hold ${...}. Used for a pom's own <project>
 * and its <parent>, where the version matters. */
struct DeclaredGav
{
        std::string group_id;
        std::string artifact_id;
        std::string version;

        bool operator==(const DeclaredGav&) const = default;

        /* "group:artifact", or "group:artifact:version" with a version. */
        std::string to_string() const;
};

/* <parent> of a pom. */
struct ParentReference
{
        DeclaredGav gav;
        // <relativePath>: nullopt when absent (Maven then looks at
        // ../pom.xml), "" for an empty <relativePath/> (no lookup by path)
        std::optional< std::string > relative_path;

        bool operator==(const ParentReference&) const = default;
};

/*
 * What of a pom, besides its declarations, Maven semantics need: its own
 * GAV, its parent and its properties. Read as written; the
 * resolver (maven/pom_resolver.h) puts the poms together.
 */
struct PomModel
{
        DeclaredGav                       own;  // of <project>
        std::optional< ParentReference >  parent;
        PropertyMap                       properties;
        std::map< std::string, PropertyMap, std::less<> > profile_properties;

        bool operator==(const PomModel&) const = default;
};

/* How reading one pom file ended. */
enum class PomStatus
{
    read,       // read; it may still have warnings
    not_a_pom,  // well-formed XML whose root is not <project>: skipped
    failed,     // could not be read; its dependencies are missing
};

/*
 * One pom file, as read and then resolved. A file that could not be read
 * keeps the reason so the run can report it instead of silently dropping
 * it; problems that did not stop the read (an entry skipped, a field
 * missing) are kept as diagnostics. Both are logged by the caller, in file
 * order, so the log reads the same whatever the concurrency mode.
 */
struct PomFile
{
        std::filesystem::path      file;
        // in the order of the file; after resolve_maven_inheritance, with ${...} expanded
        // where the properties are known
        DeclarationList            declarations;
        PomModel                   model;
        // this pom's own groupId:artifactId, inherited and expanded; set by
        // resolve_maven_inheritance
        Coordinate                 own_coordinate;
        // problems that did not stop the read, as log lines
        std::vector< std::string > diagnostics;
        PomStatus                  status {PomStatus::read};
        std::string                error;  // why it was not read, else empty

        bool failed() const
        {
            return status == PomStatus::failed;
        }
        bool clean() const
        {
            return status == PomStatus::read && diagnostics.empty();
        }
};

using PomFileList = std::vector< PomFile >;

/* A coordinate a filter rule confirmed, with that rule as written. */
struct ConfirmedCoordinate
{
        Coordinate  coordinate;
        std::string rule;

        bool operator==(const ConfirmedCoordinate &) const = default;
};

using ConfirmedList = std::vector< ConfirmedCoordinate >;

/* The unique coordinates sorted by the filter rules: the two sheets of
 * the report. */
struct Classification
{
        // no rule, or an exclusion, decides these: 未知依赖
        CoordinateList unknown;
        // a rule that is not an exclusion decides these: 已确认依赖
        ConfirmedList  confirmed;
};
}  // namespace deps_filter
