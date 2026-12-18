#include "core/rules/classification.h"

#include "core/common/text.h"

#include <fmt/format.h>
#include <spdlog/spdlog.h>
#include <string>
#include <utility>
#include <vector>

namespace deps_filter
{
Classification classify(const CoordinateList& dependencies,
                        const FilterRules&    rules)
{
    Classification result;
    for (const Coordinate& dep : dependencies)
    {
        const FilterRule* rule = deciding_rule(rules, dep);
        if (rule == nullptr || rule->exclude)
        {
            result.unknown.push_back(dep);
        } else
        {
            result.confirmed.push_back({dep, rule->to_string()});
        }
    }
    spdlog::info("{} new dependencies, {} confirmed by filter rules",
                 result.unknown.size(), result.confirmed.size());
    return result;
}

namespace
{
bool confirms(const FilterRule* rule)
{
    return rule != nullptr && !rule->exclude;
}

std::string describe(const FilterRule& rule)
{
    return fmt::format("{} {} on line {}", rule.exclude ? "exclusion" : "rule",
                       rule.to_string(), rule.line);
}
}  // namespace

RuleAudit audit_rules(const FilterRules&    rules,
                      const CoordinateList& dependencies)
{
    // the same rules, lower-cased, at the same indexes
    FilterRules folded = rules;
    for (FilterRule& rule : folded)
    {
        rule.group    = ascii_lower(std::move(rule.group));
        rule.artifact = ascii_lower(std::move(rule.artifact));
    }

    RuleAudit                  audit;
    std::vector< std::size_t > decided(rules.size(), 0);
    for (const Coordinate& dep : dependencies)
    {
        const FilterRule* exact = deciding_rule(rules, dep);
        if (exact != nullptr)
        {
            ++decided[static_cast< std::size_t >(exact - rules.data())];
        }

        const FilterRule* loose = deciding_rule(
            folded, {ascii_lower(dep.group_id), ascii_lower(dep.artifact_id)});
        if (confirms(exact) == confirms(loose))
        {
            continue;
        }
        // an exact match also matches ignoring case, so loose is set here
        const FilterRule& other =
            rules[static_cast< std::size_t >(loose - folded.data())];
        ++audit.case_only;
        if (confirms(loose))
        {
            spdlog::warn("{} is new, but {} would confirm it if case were "
                         "ignored; rules are case-sensitive",
                         dep.to_string(), describe(other));
        } else
        {
            spdlog::warn("{} is confirmed by {}, but {} would make it new if "
                         "case were ignored; rules are case-sensitive",
                         dep.to_string(), describe(*exact), describe(other));
        }
    }

    for (std::size_t i = 0; i < rules.size(); ++i)
    {
        if (decided[i] == 0)
        {
            ++audit.unused;
            spdlog::info("{} decided no dependency", describe(rules[i]));
        }
    }
    return audit;
}
}  // namespace deps_filter
