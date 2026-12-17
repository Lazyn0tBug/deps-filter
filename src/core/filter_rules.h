// Filter rules (filter.ini) and how dependencies are matched against them.
#pragma once

#include "core/types.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace deps_filter
{
/*
 * One line of the rule file: groupId:artifactId, each part a pattern in
 * which '*' stands for any run of characters (none included). A leading
 * '!' makes it an exclusion. Matching is case-sensitive, as Maven
 * coordinates are.
 *
 *   org.springframework.boot:spring-boot-starter-web   that one artifact
 *   org.springframework.boot:*                         the whole group
 *   org.springframework*:*                             the group and its subgroups
 *   !commons-collections:commons-collections           take one back out
 */
struct FilterRule
{
        std::string group;     // pattern for the groupId
        std::string artifact;  // pattern for the artifactId
        bool        exclude {false};
        std::size_t line {0};  // line in the rule file, 0 if not from a file

        bool operator==(const FilterRule&) const = default;

        /* The rule as written: [!]group:artifact */
        std::string to_string() const;
};

using FilterRules = std::vector< FilterRule >;

/*
 * Parse one rule (already trimmed, not blank, not a comment). Throws
 * std::invalid_argument with a message for the user: a line without ':'
 * (the old word rules), more than one ':', an empty part, or a character
 * that cannot be in a Maven coordinate.
 */
FilterRule parse_filter_rule(std::string_view text, std::size_t line = 0);

/*
 * Read rules, one per line; '#' starts a comment (also after a rule), blank
 * lines are ignored, whitespace (also '\r') and a UTF-8 BOM are trimmed. Every
 * invalid line is logged as an error with its line number, and then
 * std::runtime_error is thrown: a rule that is silently dropped would turn
 * dependencies into "new" ones nobody notices, a typo in an exclusion
 * would confirm what should not be. A missing or unreadable file throws as
 * well. A rule that repeats an earlier one is logged as a warning.
 */
FilterRules load_filter_rules(const std::filesystem::path& filter_file);

/* '*' matches any run of characters, every other character itself. */
bool glob_match(std::string_view pattern, std::string_view text);

/* Both parts of the rule match the coordinate. */
bool rule_matches(const FilterRule& rule, const Dependency& dependency);

/*
 * The rule that decides a dependency: the last one in the file that
 * matches it, as in .gitignore. nullptr when none matches. The dependency
 * is confirmed when that rule exists and is not an exclusion.
 */
const FilterRule* deciding_rule(const FilterRules& rules,
                                const Dependency&  dependency);

/* Split into dependencies no rule confirms (new) and those a rule confirms
 * (confirmed, each with its rule); both keep the input order. */
FilteredDependencies filter_dependencies(const DependencyList& dependencies,
                                         const FilterRules&    rules);

/* What audit_rules found, for the summary. */
struct RuleAudit
{
        std::size_t unused {0};     // rules that decided no dependency
        std::size_t case_only {0};  // dependencies case alone decided

        bool operator==(const RuleAudit&) const = default;
};

/*
 * Check the rules against the dependencies they were used on, and log:
 * - each rule that decided no dependency (info, in file order): it matched
 *   nothing, or a later rule always overrode it. Not a warning: one rule
 *   file is often shared by many projects.
 * - each dependency (warning, in input order) that would be decided the
 *   other way if case were ignored, e.g. a rule org.Springframework:* that
 *   was meant to confirm org.springframework:spring-core. Usually a typo
 *   in the rule file.
 */
RuleAudit audit_rules(const FilterRules&    rules,
                      const DependencyList& dependencies);
}  // namespace deps_filter
