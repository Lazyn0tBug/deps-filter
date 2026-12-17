// Filter rules (filter.ini) and how dependencies are matched against them.
#pragma once

#include "core/types.h"

#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace deps_filter
{
using FilterRules = std::vector< std::string >;

/*
 * Read rules, one per line; blank lines and lines starting with '#' are
 * ignored, whitespace (also '\r') and a UTF-8 BOM are trimmed. A missing or
 * unreadable file throws std::runtime_error: an empty rule set would
 * silently turn every dependency into a "new" one.
 */
FilterRules load_filter_rules(const std::filesystem::path& filter_file);

/* Lower-case words of an artifact id, split at '-' and ' ', without empty
 * words. */
std::set< std::string > split_words(std::string_view text);

/*
 * True when the artifact id and the rule share a word. This rule is known to
 * be too loose (commons-lang3 also matches commons-io); it is kept unchanged
 * for now and will be replaced by groupId:artifactId rules in a later step.
 */
bool matches_rule(const std::string& artifact_id, const std::string& rule);

/* Split into dependencies no rule covers (new) and those a rule covers
 * (confirmed); both keep the input order. */
FilteredDependencies filter_dependencies(const DependencyList& dependencies,
                                         const FilterRules&    rules);
}  // namespace deps_filter
