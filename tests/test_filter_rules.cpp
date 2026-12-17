#include "core/filter_rules.h"

#include "test_support.h"

#include <doctest/doctest.h>
#include <stdexcept>
#include <string>

using namespace deps_filter;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

namespace
{
FilterRule rule(std::string group, std::string artifact, bool exclude = false,
                std::size_t line = 0)
{
    return FilterRule {std::move(group), std::move(artifact), exclude, line};
}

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

bool confirmed(const FilterRules& rules, const Dependency& dep)
{
    const FilterRule* r = deciding_rule(rules, dep);
    return r != nullptr && !r->exclude;
}
}  // namespace

TEST_CASE("parse_filter_rule reads group, artifact and '!'")
{
    CHECK(parse_filter_rule("org.springframework:spring-core", 3) ==
          rule("org.springframework", "spring-core", false, 3));
    CHECK(parse_filter_rule("org.springframework*:*") ==
          rule("org.springframework*", "*"));
    CHECK(parse_filter_rule("!commons-collections:commons-collections") ==
          rule("commons-collections", "commons-collections", true));
    CHECK(parse_filter_rule("Com_Example:A.b-c_9") ==
          rule("Com_Example", "A.b-c_9"));
    CHECK(parse_filter_rule("!a:*").to_string() == "!a:*");
}

TEST_CASE("parse_filter_rule rejects what is not groupId:artifactId")
{
    // the old word rules
    CHECK_THROWS_WITH_AS(parse_filter_rule("spring"),
                         doctest::Contains("is not groupId:artifactId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("!spring-boot"),
                         doctest::Contains("is not groupId:artifactId"),
                         std::invalid_argument);
    // versions or classifiers
    CHECK_THROWS_WITH_AS(parse_filter_rule("a:b:1.0"),
                         doctest::Contains("more than one ':'"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule(":b"),
                         doctest::Contains("empty groupId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("a:"),
                         doctest::Contains("empty artifactId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("!"),
                         doctest::Contains("is not groupId:artifactId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("a b:c"),
                         doctest::Contains("' ' cannot be in the groupId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("a:c?"),
                         doctest::Contains("'?' cannot be in the artifactId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("a:!c"),
                         doctest::Contains("'!' cannot be in the artifactId"),
                         std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse_filter_rule("组:c"),
                         doctest::Contains("byte 0xE7 cannot be in the groupId"),
                         std::invalid_argument);
}

TEST_CASE("load_filter_rules skips comments and blanks, trims, keeps case")
{
    TempDir dir;
    write_file(dir / "filter.ini",
               "\xEF\xBB\xBF# allowed stack\r\n"
               "org.springframework.boot:Spring-Boot\r\n"
               "\r\n"
               "   \t\r\n"
               "  !commons-io:*   # not this one\r\n"
               "# jackson\r\n");
    CHECK(load_filter_rules(dir / "filter.ini") ==
          FilterRules {rule("org.springframework.boot", "Spring-Boot", false, 2),
                       rule("commons-io", "*", true, 5)});
}

TEST_CASE("load_filter_rules: a BOM before the first rule is dropped")
{
    TempDir dir;
    write_file(dir / "filter.ini", "\xEF\xBB\xBF" "com.google.guava:guava\n");
    CHECK(load_filter_rules(dir / "filter.ini") ==
          FilterRules {rule("com.google.guava", "guava", false, 1)});
}

TEST_CASE("load_filter_rules: an empty file gives no rules, a missing one "
          "throws")
{
    TempDir dir;
    write_file(dir / "empty.ini", "# nothing here\n\n");
    CHECK(load_filter_rules(dir / "empty.ini").empty());
    CHECK_THROWS_AS(load_filter_rules(dir / "missing.ini"),
                    std::runtime_error);
}

TEST_CASE("load_filter_rules: any invalid line fails the whole file")
{
    TempDir dir;
    write_file(dir / "old.ini", "org.springframework*:*\nspring\nnetty\n");
    CHECK_THROWS_WITH_AS(load_filter_rules(dir / "old.ini"),
                         doctest::Contains("has 2 invalid rules"),
                         std::runtime_error);
}

TEST_CASE("load_filter_rules keeps a repeated rule (it only warns)")
{
    TempDir dir;
    write_file(dir / "filter.ini", "a:b\n!a:b\na:b\n");
    CHECK(load_filter_rules(dir / "filter.ini").size() == 3);
}

TEST_CASE("load_filter_rules reads a file under a non-ASCII path")
{
    TempDir dir;
    write_file(dir / "规则/过滤.ini", "io.netty:*\n");
    CHECK(load_filter_rules(dir / "规则/过滤.ini") ==
          FilterRules {rule("io.netty", "*", false, 1)});
}

TEST_CASE("glob_match: '*' is any run of characters, the rest is literal")
{
    CHECK(glob_match("abc", "abc"));
    CHECK_FALSE(glob_match("abc", "abcd"));
    CHECK_FALSE(glob_match("abc", "ab"));
    CHECK_FALSE(glob_match("abc", "ABC"));  // case-sensitive
    CHECK(glob_match("*", ""));
    CHECK(glob_match("*", "anything.at-all"));
    CHECK(glob_match("org.springframework*", "org.springframework"));
    CHECK(glob_match("org.springframework*", "org.springframework.boot"));
    CHECK_FALSE(glob_match("org.springframework*", "org.spring"));
    CHECK(glob_match("*-starter-*", "spring-boot-starter-web"));
    CHECK_FALSE(glob_match("*-starter-*", "spring-boot-starter"));
    CHECK(glob_match("a*b*c", "a-b-b-c"));
    CHECK(glob_match("a**c", "ac"));
    CHECK_FALSE(glob_match("a*c", "a-b-b-d"));
    CHECK_FALSE(glob_match("", "a"));
    CHECK(glob_match("", ""));
    // a '.' is not special
    CHECK_FALSE(glob_match("a.c", "abc"));
}

TEST_CASE("rules match on groupId and artifactId, not on words")
{
    const FilterRules r = rules({"org.apache.commons:commons-lang3"});
    CHECK(confirmed(r, {"org.apache.commons", "commons-lang3"}));
    // the old word rule confirmed both of these
    CHECK_FALSE(confirmed(r, {"commons-io", "commons-io"}));
    CHECK_FALSE(confirmed(r, {"org.apache.commons", "commons-text"}));
    // same artifactId, other group
    CHECK_FALSE(confirmed(r, {"evil.example", "commons-lang3"}));
    // case matters
    CHECK_FALSE(confirmed(r, {"org.apache.commons", "Commons-Lang3"}));
}

TEST_CASE("the last matching rule decides, exclusions included")
{
    const FilterRules r = rules({
        "org.apache.commons:*",
        "!org.apache.commons:commons-collections*",
        "org.apache.commons:commons-collections4",
    });
    CHECK(confirmed(r, {"org.apache.commons", "commons-lang3"}));
    CHECK_FALSE(confirmed(r, {"org.apache.commons", "commons-collections"}));
    CHECK(confirmed(r, {"org.apache.commons", "commons-collections4"}));
    CHECK_FALSE(confirmed(r, {"com.google.guava", "guava"}));

    const FilterRule* decided =
        deciding_rule(r, {"org.apache.commons", "commons-collections"});
    REQUIRE(decided != nullptr);
    CHECK(decided->to_string() == "!org.apache.commons:commons-collections*");
    CHECK(deciding_rule(r, {"com.google.guava", "guava"}) == nullptr);

    // an exclusion that comes first is overridden by a later rule
    CHECK(confirmed(rules({"!a:b", "a:*"}), {"a", "b"}));
}

TEST_CASE("filter_dependencies splits and keeps the input order")
{
    const DependencyList deps {
        {"org.springframework", "spring-core"},
        {"com.google.guava", "guava"},
        {"org.springframework.boot", "spring-boot"},
        {"io.netty", "netty-all"},
        {"org.springframework", "spring-jcl"},
    };
    const FilteredDependencies result = filter_dependencies(
        deps, rules({"org.springframework*:*", "io.netty:*",
                     "!org.springframework:spring-jcl"}));
    CHECK(result.new_deps ==
          DependencyList {{"com.google.guava", "guava"},
                          {"org.springframework", "spring-jcl"}});
    CHECK(result.confirmed_deps ==
          ConfirmedList {
              {{"org.springframework", "spring-core"}, "org.springframework*:*"},
              {{"org.springframework.boot", "spring-boot"},
               "org.springframework*:*"},
              {{"io.netty", "netty-all"}, "io.netty:*"}});

    const FilteredDependencies none = filter_dependencies(deps, {});
    CHECK(none.new_deps == deps);
    CHECK(none.confirmed_deps.empty());
}

TEST_CASE("audit_rules counts rules that decided nothing")
{
    const DependencyList deps {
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
    const DependencyList deps {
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
