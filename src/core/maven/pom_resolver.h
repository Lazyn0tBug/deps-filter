// Maven semantics over the poms that were read: parents and properties.
#pragma once

#include "core/model/types.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace deps_filter
{
/* What one ${...} expansion produced. */
struct Expansion
{
        std::string text;  // unknown references are left as written
        // names with no value, each once, in the order met
        std::vector< std::string > undefined;
        // "a -> b -> a" for each loop met, each once
        std::vector< std::string > cycles;

        bool operator==(const Expansion&) const = default;
};

/* The value of a property, or nullptr when it is not defined. */
using PropertyLookup = std::function< const std::string*(std::string_view) >;

/*
 * Replace every ${name} in `text` by the value `lookup` gives, expanding
 * ${...} inside values too. A name with no value, or one whose value
 * leads back to itself, stays as written (and is listed), so the text
 * never loses what the pom said.
 */
Expansion expand_properties(std::string_view      text,
                            const PropertyLookup& lookup);

/* Counts of what resolve_maven_inheritance did, for the summary. */
struct ResolveSummary
{
        std::size_t local_parents {};       // parents found among the poms read
        std::size_t external_parents {};    // parents outside them
        std::size_t expanded_entries {};    // entries whose ${...} all expanded
        std::size_t unexpanded_entries {};  // entries still holding ${...}

        bool operator==(const ResolveSummary&) const = default;
};

/*
 * Put the poms that were read together as Maven would, without a local
 * repository or the network:
 *
 * - The parent of a pom is looked for first at <relativePath> (default
 *   ../pom.xml; a directory means its pom.xml), and is taken when that pom
 *   has the parent's groupId:artifactId; otherwise among all poms read, by
 *   groupId:artifactId (the same version first, then the first in file
 *   order). A parent not among them, such as spring-boot-starter-parent,
 *   is external: what it defines is unknown.
 * - Properties are inherited down the parents, a child's value winning.
 * - ${...} in the groupId and artifactId of every declaration is expanded
 *   with project.groupId/artifactId/version (and the old pom.* names),
 *   project.parent.* and parent.*, then the properties of the
 *   declaration's own profile, then the inherited properties. env.* and
 *   settings.xml are not read. A reference that cannot be expanded stays
 *   as written: no rule can match it, so the dependency stays unknown.
 * - pom.own_coordinate is set to each pom's own groupId:artifactId.
 *
 * Problems go into the diagnostics of the pom they are about; parents
 * outside the tree are logged at info. Only poms with status read take part.
 * Runs on the calling thread, so the outcome and the log never depend on
 * how the poms were read.
 */
ResolveSummary resolve_maven_inheritance(PomFileList& poms);

/*
 * Take out of `dependencies` those that are poms of this project
 * themselves (pom.own_coordinate of a pom that was read, as set by
 * resolve_maven_inheritance): a module that uses another module, or the
 * project's own BOM. They are not third-party code, so there is nothing to
 * confirm. Each is logged at info with its pom. Returns them, sorted.
 */
CoordinateList remove_own_modules(CoordinateList&    dependencies,
                                  const PomFileList& poms);
}  // namespace deps_filter
