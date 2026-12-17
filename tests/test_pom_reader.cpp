#include "core/pom_reader.h"

#include "test_support.h"

#include <doctest/doctest.h>
#include <string>

using namespace deps_filter;
using deps_filter::test::pom_with;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

TEST_CASE("read_pom_file reads all four sections")
{
    TempDir dir;
    write_file(dir / "pom.xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<project xmlns="http://maven.apache.org/POM/4.0.0">
  <dependencies>
    <dependency>
      <groupId> org.slf4j </groupId>
      <artifactId>slf4j-api</artifactId>
    </dependency>
  </dependencies>
  <dependencyManagement><dependencies>
    <dependency><groupId>com.google.guava</groupId><artifactId>guava</artifactId></dependency>
  </dependencies></dependencyManagement>
  <build>
    <plugins>
      <plugin><artifactId>maven-compiler-plugin</artifactId></plugin>
    </plugins>
    <pluginManagement><plugins>
      <plugin><groupId>org.codehaus.mojo</groupId><artifactId>exec-maven-plugin</artifactId></plugin>
    </plugins></pluginManagement>
  </build>
</project>)");

    const PomResult result = read_pom_file(dir / "pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK(result.clean());
    CHECK(result.error.empty());
    CHECK(result.dependencies ==
          DependencyList {
              {"org.slf4j", "slf4j-api"},  // trimmed
              {"com.google.guava", "guava"},
              // Maven's implicit group of a plugin
              {"org.apache.maven.plugins", "maven-compiler-plugin"},
              {"org.codehaus.mojo", "exec-maven-plugin"},
          });
}

TEST_CASE("read_pom_file keeps a missing groupId, skips a missing "
          "artifactId, and warns about both")
{
    TempDir dir;
    write_file(dir / "pom.xml",
               "<project><dependencies>"
               "<dependency><artifactId>lonely</artifactId></dependency>"
               "<dependency><groupId>g</groupId></dependency>"
               "</dependencies></project>");
    const PomResult result = read_pom_file(dir / "pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK_FALSE(result.clean());
    CHECK(result.dependencies == DependencyList {{"", "lonely"}});
    REQUIRE(result.warnings.size() == 2);
    CHECK(result.warnings[0].find("lonely") != std::string::npos);
    CHECK(result.warnings[1].find("without artifactId") != std::string::npos);
}

TEST_CASE("read_pom_file: a non-pom XML is skipped, not failed")
{
    TempDir dir;
    write_file(dir / "checkstyle-pom-rules.xml", "<settings><a/></settings>");
    const PomResult result = read_pom_file(dir / "checkstyle-pom-rules.xml");
    CHECK(result.status == PomStatus::not_a_pom);
    CHECK_FALSE(result.failed());
    CHECK(result.dependencies.empty());
    CHECK(result.error.find("<settings>") != std::string::npos);
}

TEST_CASE("read_pom_file: broken XML and a missing file fail, never throw")
{
    TempDir dir;
    write_file(dir / "pom.xml", "<project><dependencies><dependency>");
    const PomResult broken = read_pom_file(dir / "pom.xml");
    CHECK(broken.failed());
    CHECK(broken.dependencies.empty());
    CHECK(broken.error.find("XML parse error") != std::string::npos);

    const PomResult missing = read_pom_file(dir / "nope" / "pom.xml");
    CHECK(missing.failed());
    CHECK_FALSE(missing.error.empty());
}

TEST_CASE("read_pom_file reads a pom under a non-ASCII path")
{
    TempDir dir;
    write_file(dir / "项目/模块/pom.xml", pom_with({"g:a"}));
    const PomResult result = read_pom_file(dir / "项目/模块/pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK(result.dependencies == DependencyList {{"g", "a"}});
}

TEST_CASE("read_pom_files gives one result per file, in order, in every "
          "mode")
{
    TempDir  dir;
    PathList files;
    for (int i = 0; i < 40; ++i)
    {
        const auto file = dir / ("m" + std::to_string(i) + "/pom.xml");
        write_file(file, i == 7 ? std::string("<broken")
                                : pom_with({"g:a" + std::to_string(i)}));
        files.push_back(file);
    }
    for (const auto name : concurrency_mode_names())
    {
        CAPTURE(name);
        const PomResultList results =
            read_pom_files(files, *parse_concurrency_mode(name), 4);
        REQUIRE(results.size() == files.size());
        for (std::size_t i = 0; i < files.size(); ++i)
        {
            CHECK(results[i].file == files[i]);
            if (i == 7)
            {
                CHECK(results[i].failed());
            } else
            {
                CHECK(results[i].dependencies ==
                      DependencyList {{"g", "a" + std::to_string(i)}});
            }
        }
    }
}

TEST_CASE("summarize counts clean, warned, skipped and failed files")
{
    PomResultList results(5);
    results[1].warnings = {"w1", "w2"};
    results[2].warnings = {"w3"};
    results[3].status   = PomStatus::not_a_pom;
    results[4].status   = PomStatus::failed;
    const PomReadSummary expected {.files         = 5,
                                   .clean         = 1,
                                   .with_warnings = 2,
                                   .not_a_pom     = 1,
                                   .failed        = 1,
                                   .warnings      = 3};
    CHECK(summarize(results) == expected);
    CHECK(summarize({}) == PomReadSummary {});
}

TEST_CASE("merge_dependencies sorts and removes duplicates")
{
    PomResultList results(3);
    results[0].dependencies = {{"b", "x"}, {"a", "y"}};
    results[1].dependencies = {{"a", "y"}, {"a", "x"}};
    // a failed file has no dependencies; nothing of it is merged
    results[2].status = PomStatus::failed;
    CHECK(merge_dependencies(results) ==
          DependencyList {{"a", "x"}, {"a", "y"}, {"b", "x"}});
}
