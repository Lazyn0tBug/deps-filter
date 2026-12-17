#include "core/filter_rules.h"

#include "test_support.h"

#include <doctest/doctest.h>
#include <set>
#include <stdexcept>
#include <string>

using namespace deps_filter;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

TEST_CASE("load_filter_rules skips comments and blanks, trims, lower-cases")
{
    TempDir dir;
    write_file(dir / "filter.ini",
               "\xEF\xBB\xBF# allowed stack\r\n"
               "Spring-Boot\r\n"
               "\r\n"
               "   \t\r\n"
               "  commons \r\n"
               "# jackson\r\n");
    CHECK(load_filter_rules(dir / "filter.ini") ==
          FilterRules {"spring-boot", "commons"});
}

TEST_CASE("load_filter_rules: a BOM before the first rule is dropped")
{
    TempDir dir;
    write_file(dir / "filter.ini", "\xEF\xBB\xBFguava\n");
    CHECK(load_filter_rules(dir / "filter.ini") == FilterRules {"guava"});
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

TEST_CASE("load_filter_rules reads a file under a non-ASCII path")
{
    TempDir dir;
    write_file(dir / "规则/过滤.ini", "netty\n");
    CHECK(load_filter_rules(dir / "规则/过滤.ini") == FilterRules {"netty"});
}

TEST_CASE("split_words splits at '-' and ' ' and drops empty words")
{
    using Words = std::set< std::string >;
    CHECK(split_words("Spring-Boot-Starter") ==
          Words {"spring", "boot", "starter"});
    CHECK(split_words("--a  b--") == Words {"a", "b"});
    CHECK(split_words("").empty());
    CHECK(split_words("- -").empty());
    CHECK(split_words("commons.lang3") == Words {"commons.lang3"});
}

// The current, word-based matching. It is known to be too loose and is
// to be replaced by groupId:artifactId rules; these cases pin down today's
// behaviour so the replacement is a visible, deliberate change.
TEST_CASE("matches_rule: a shared word is a match")
{
    CHECK(matches_rule("spring-boot-starter-web", "spring-boot"));
    CHECK(matches_rule("Spring-Core", "spring"));
    CHECK_FALSE(matches_rule("guava", "spring"));
    CHECK_FALSE(matches_rule("", "spring"));
    CHECK_FALSE(matches_rule("guava", ""));
    // the known looseness: any shared word, here "commons"
    CHECK(matches_rule("commons-io", "commons-lang3"));
}

TEST_CASE("filter_dependencies splits and keeps the input order")
{
    const DependencyList deps {
        {"org.springframework", "spring-core"},
        {"com.google.guava", "guava"},
        {"org.springframework.boot", "spring-boot"},
        {"io.netty", "netty-all"},
    };
    const FilteredDependencies result =
        filter_dependencies(deps, FilterRules {"spring", "netty"});
    CHECK(result.new_deps == DependencyList {{"com.google.guava", "guava"}});
    CHECK(result.confirmed_deps ==
          DependencyList {{"org.springframework", "spring-core"},
                          {"org.springframework.boot", "spring-boot"},
                          {"io.netty", "netty-all"}});

    const FilteredDependencies none = filter_dependencies(deps, {});
    CHECK(none.new_deps == deps);
    CHECK(none.confirmed_deps.empty());
}
