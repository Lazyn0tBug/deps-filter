#include "core/common/text.h"

#include <doctest/doctest.h>

using namespace deps_filter;

TEST_CASE("ascii_lower changes ASCII letters only")
{
    CHECK(ascii_lower("Commons-LANG3") == "commons-lang3");
    CHECK(ascii_lower("") == "");
    // bytes of a UTF-8 character stay as they are
    CHECK(ascii_lower("ÄB") == "Äb");
}

TEST_CASE("trim strips blanks, CR and LF on both ends")
{
    CHECK(trim("  spring \r\n") == "spring");
    CHECK(trim("\t\r\n ") == "");
    CHECK(trim("") == "");
    CHECK(trim("a b") == "a b");
}

TEST_CASE("UTF-8 text and paths round-trip, non-ASCII included")
{
    const std::string text = "代码/项目-ü";
    CHECK(to_utf8(path_from_utf8(text)) == text);
    CHECK(path_from_utf8(text).filename() == path_from_utf8("项目-ü"));
}
