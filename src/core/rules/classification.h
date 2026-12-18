// Sorting coordinates by the filter rules, and checking the rules.
#pragma once

#include "core/model/types.h"
#include "core/rules/filter_rules.h"

#include <cstddef>

namespace deps_filter
{
/* Split into coordinates no rule confirms (unknown) and those a rule
 * confirms (confirmed, each with its rule); both keep the input order. */
Classification classify(const CoordinateList& dependencies,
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
                      const CoordinateList& dependencies);
}  // namespace deps_filter
