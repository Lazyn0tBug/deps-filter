#include "core/rules/classification.h"

#include <doctest/doctest.h>
#include <initializer_list>
#include <string_view>

using namespace deps_filter;

namespace
{
/* Rules as written, in file order, for compact test tables. */
FilterRules rules(std::initializer_list< std::string_view > texts)
{
    FilterRules result;
    for (const auto text : texts)
    {
        result.push_back(parse_filter_rule(text));
    }
    return result;
}
}  // namespace

TEST_CASE("classify splits and keeps the input order")
{
    const CoordinateList deps {
        {"org.springframework", "spring-core"},
        {"com.google.guava", "guava"},
        {"org.springframework.boot", "spring-boot"},
        {"io.netty", "netty-all"},
        {"org.springframework", "spring-jcl"},
    };
    const Classification result = classify(
        deps, rules({"org.springframework*:*", "io.netty:*",
                     "!org.springframework:spring-jcl"}));
    CHECK(result.unknown ==
          CoordinateList {{"com.google.guava", "guava"},
                          {"org.springframework", "spring-jcl"}});
    CHECK(result.confirmed ==
          ConfirmedList {
              {{"org.springframework", "spring-core"}, "org.springframework*:*"},
              {{"org.springframework.boot", "spring-boot"},
               "org.springframework*:*"},
              {{"io.netty", "netty-all"}, "io.netty:*"}});

    const Classification none = classify(deps, {});
    CHECK(none.unknown == deps);
    CHECK(none.confirmed.empty());
}

TEST_CASE("audit_rules counts rules that decided nothing")
{
    const CoordinateList deps {
        {"org.springframework", "spring-core"},
        {"io.netty", "netty-all"},
    };
    // line 2 is always overridden by line 3, line 4 matches nothing
    const FilterRules r = rules({"org.springframework*:*", "io.netty:netty-all",
                                 "io.netty:*", "com.google.guava:*"});
    CHECK(audit_rules(r, deps) == RuleAudit {.unused = 2, .case_only = 0});
    CHECK(audit_rules(r, {}) == RuleAudit {.unused = 4, .case_only = 0});
    CHECK(audit_rules({}, deps) == RuleAudit {});
}

TEST_CASE("audit_rules finds dependencies only case decides")
{
    const CoordinateList deps {
        {"org.springframework", "spring-core"},  // rule has a capital S
        {"io.netty", "netty-all"},               // exclusion has a capital N
        {"com.google.guava", "guava"},           // right case: no warning
        {"Com.Example", "x"},                    // no rule either way
    };
    const FilterRules r = rules({
        "org.Springframework:*",
        "io.netty:*",
        "!io.netty:Netty-all",
        "com.google.guava:guava",
    });
    // spring-core: new, would be confirmed; netty-all: confirmed, the
    // exclusion would make it new
    CHECK(audit_rules(r, deps) == RuleAudit {.unused = 2, .case_only = 2});

    // a dependency confirmed either way is not reported
    CHECK(audit_rules(rules({"a:*", "A:*"}), {{"a", "b"}}) ==
          RuleAudit {.unused = 1, .case_only = 0});
}
