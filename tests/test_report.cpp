#include "core/report.h"

#include "core/text.h"
#include "test_support.h"

#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <xlnt/xlnt.hpp>

using namespace deps_filter;
using deps_filter::test::TempDir;
namespace fs = std::filesystem;

TEST_CASE("sanitize_file_name replaces what Windows forbids")
{
    CHECK(sanitize_file_name("shop") == "shop");
    CHECK(sanitize_file_name("a<b>c:d\"e/f\\g|h?i*j") == "a_b_c_d_e_f_g_h_i_j");
    CHECK(sanitize_file_name(std::string("a\tb\x01", 4)) == "a_b_");
    CHECK(sanitize_file_name("name. . ") == "name");
    CHECK(sanitize_file_name("...") == "project");
    CHECK(sanitize_file_name("") == "project");
    CHECK(sanitize_file_name("项目") == "项目");
}

TEST_CASE("project_name_of takes the last component, trailing separator or "
          "not")
{
    TempDir dir;
    fs::create_directories(dir / "shop");
    CHECK(project_name_of(dir / "shop") == "shop");
    CHECK(project_name_of((dir / "shop") / "") == "shop");
    CHECK(project_name_of(dir / "not-there") == "not-there");
}

TEST_CASE("report_path and is_supported_format")
{
    const fs::path path = report_path("out", "code/shop", "xlsx");
    CHECK(path.parent_path() == fs::path("out"));
    CHECK(to_utf8(path.filename()) == "统一技术栈使用情况说明-shop.xlsx");
    CHECK(is_supported_format("xlsx"));
    CHECK_FALSE(is_supported_format("csv"));
    CHECK_FALSE(is_supported_format("XLSX"));  // the command line lower-cases
}

TEST_CASE("write_report writes both sheets into a new directory")
{
    TempDir                    dir;
    const FilteredDependencies filtered {
        .new_deps       = {{"com.google.guava", "guava"}, {"io.netty", "netty"}},
        .confirmed_deps = {
            {{"org.springframework", "spring-core"}, "org.springframework*:*"}}};
    const OriginIndex origins {
        {{"com.google.guava", "guava"},
         {{"", PomSection::dependencies},
          {"dev", PomSection::dependency_management}}},
        {{"org.springframework", "spring-core"},
         {{"", PomSection::plugins}}},
    };
    const fs::path out = dir / "报表/out";

    const fs::path file =
        write_report(filtered, origins, dir / "shop", out, "xlsx");
    CHECK(file == report_path(out, dir / "shop", "xlsx"));
    REQUIRE(fs::is_regular_file(file));

    std::ifstream  in(file, std::ios::binary);
    xlnt::workbook wb;
    wb.load(in);
    REQUIRE(wb.sheet_count() == 2);

    const xlnt::worksheet news = wb.sheet_by_index(0);
    CHECK(news.title() == "未知依赖列表说明");
    CHECK(news.cell("A1").to_string() == "group_id");
    CHECK(news.cell("D1").to_string() == "检查结果");
    CHECK(news.cell("A2").to_string() == "com.google.guava");
    CHECK(news.cell("E1").to_string() == "来源");
    CHECK(news.cell("E2").to_string() ==
          "dependencies, profile:dev/dependencyManagement");
    CHECK(news.cell("B3").to_string() == "netty");
    // a dependency without origins: no cell
    CHECK_FALSE(news.has_cell(xlnt::cell_reference("E3")));
    CHECK_FALSE(news.has_cell(xlnt::cell_reference("A4")));

    const xlnt::worksheet confirmed = wb.sheet_by_index(1);
    CHECK(confirmed.title() == "已确认依赖列表");
    CHECK(confirmed.cell("C1").to_string() == "匹配规则");
    CHECK(confirmed.cell("B2").to_string() == "spring-core");
    CHECK(confirmed.cell("C2").to_string() == "org.springframework*:*");
    CHECK(confirmed.cell("D1").to_string() == "来源");
    CHECK(confirmed.cell("D2").to_string() == "plugins");
    CHECK_FALSE(confirmed.has_cell(xlnt::cell_reference("A3")));
}

TEST_CASE("write_report rejects a format it cannot write")
{
    TempDir dir;
    CHECK_THROWS_AS(write_report({}, {}, dir.path(), dir.path(), "csv"),
                    std::invalid_argument);
    CHECK(fs::is_empty(dir.path()));
}
