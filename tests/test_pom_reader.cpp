#include "core/pom_reader.h"

#include "test_support.h"

#include <doctest/doctest.h>
#include <string>

using namespace deps_filter;
using deps_filter::test::pom_with;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

namespace
{
/* The coordinates of a result's entries, in order. */
CoordinateList coordinates(const PomFile& result)
{
    CoordinateList list;
    for (const auto& entry : result.declarations)
    {
        list.push_back(entry.coordinate);
    }
    return list;
}
}  // namespace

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

    const PomFile result = read_pom_file(dir / "pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK(result.clean());
    CHECK(result.error.empty());
    CHECK(result.declarations ==
          DeclarationList {
              {{"org.slf4j", "slf4j-api"},  // trimmed
               {"", PomSection::dependencies}},
              {{"com.google.guava", "guava"},
               {"", PomSection::dependency_management}},
              // Maven's implicit group of a plugin
              {{"org.apache.maven.plugins", "maven-compiler-plugin"},
               {"", PomSection::plugins}},
              {{"org.codehaus.mojo", "exec-maven-plugin"},
               {"", PomSection::plugin_management}},
          });
}

TEST_CASE("read_pom_file reads every profile, active or not")
{
    TempDir dir;
    write_file(dir / "pom.xml", R"(<project>
  <dependencies>
    <dependency><groupId>g</groupId><artifactId>main</artifactId></dependency>
  </dependencies>
  <profiles>
    <profile>
      <id> dev </id>
      <dependencies>
        <dependency><groupId>g</groupId><artifactId>dev-only</artifactId></dependency>
      </dependencies>
      <build><plugins><plugin><artifactId>maven-jar-plugin</artifactId></plugin></plugins></build>
    </profile>
    <profile>
      <activation><activeByDefault>true</activeByDefault></activation>
      <dependencyManagement><dependencies>
        <dependency><groupId>g</groupId><artifactId>managed</artifactId></dependency>
      </dependencies></dependencyManagement>
      <build><pluginManagement><plugins>
        <plugin><groupId>p</groupId><artifactId>managed-plugin</artifactId></plugin>
      </plugins></pluginManagement></build>
    </profile>
  </profiles>
</project>)");
    const PomFile result = read_pom_file(dir / "pom.xml");
    CHECK(result.clean());
    CHECK(result.declarations ==
          DeclarationList {
              {{"g", "main"}, {"", PomSection::dependencies}},
              {{"g", "dev-only"}, {"dev", PomSection::dependencies}},
              {{"org.apache.maven.plugins", "maven-jar-plugin"},
               {"dev", PomSection::plugins}},
              // a profile without <id> is Maven's "default"
              {{"g", "managed"},
               {"default", PomSection::dependency_management}},
              {{"p", "managed-plugin"},
               {"default", PomSection::plugin_management}},
          });
}

TEST_CASE("Origin::to_string names the section and the profile")
{
    CHECK(Origin {"", PomSection::dependencies}.to_string() ==
          "dependencies");
    CHECK(Origin {"", PomSection::dependency_management}.to_string() ==
          "dependencyManagement");
    CHECK(Origin {"dev", PomSection::plugins}.to_string() ==
          "profile:dev/plugins");
    CHECK(Origin {"ci", PomSection::plugin_management}.to_string() ==
          "profile:ci/pluginManagement");
    // outside profiles sorts first, then by section
    CHECK(Origin {"", PomSection::plugins} <
          Origin {"a", PomSection::dependencies});
    CHECK(Origin {"", PomSection::dependencies} <
          Origin {"", PomSection::dependency_management});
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
    const PomFile result = read_pom_file(dir / "pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK_FALSE(result.clean());
    CHECK(coordinates(result) == CoordinateList {{"", "lonely"}});
    REQUIRE(result.diagnostics.size() == 2);
    CHECK(result.diagnostics[0].find("lonely") != std::string::npos);
    CHECK(result.diagnostics[1].find("without artifactId") !=
          std::string::npos);
}

TEST_CASE("read_pom_file: a non-pom XML is skipped, not failed")
{
    TempDir dir;
    write_file(dir / "checkstyle-pom-rules.xml", "<settings><a/></settings>");
    const PomFile result = read_pom_file(dir / "checkstyle-pom-rules.xml");
    CHECK(result.status == PomStatus::not_a_pom);
    CHECK_FALSE(result.failed());
    CHECK(result.declarations.empty());
    CHECK(result.error.find("<settings>") != std::string::npos);
}

TEST_CASE("read_pom_file: broken XML and a missing file fail, never throw")
{
    TempDir dir;
    write_file(dir / "pom.xml", "<project><dependencies><dependency>");
    const PomFile broken = read_pom_file(dir / "pom.xml");
    CHECK(broken.failed());
    CHECK(broken.declarations.empty());
    CHECK(broken.error.find("XML parse error") != std::string::npos);

    const PomFile missing = read_pom_file(dir / "nope" / "pom.xml");
    CHECK(missing.failed());
    CHECK_FALSE(missing.error.empty());
}

TEST_CASE("read_pom_file reads a pom under a non-ASCII path")
{
    TempDir dir;
    write_file(dir / "项目/模块/pom.xml", pom_with({"g:a"}));
    const PomFile result = read_pom_file(dir / "项目/模块/pom.xml");
    CHECK(result.status == PomStatus::read);
    CHECK(coordinates(result) == CoordinateList {{"g", "a"}});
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
        const PomFileList results =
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
                CHECK(coordinates(results[i]) ==
                      CoordinateList {{"g", "a" + std::to_string(i)}});
            }
        }
    }
}

TEST_CASE("summarize counts clean, warned, skipped and failed files")
{
    PomFileList results(5);
    results[1].diagnostics = {"w1", "w2"};
    results[2].diagnostics = {"w3"};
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
    PomFileList results(3);
    const Origin deps {"", PomSection::dependencies};
    results[0].declarations = {{{"b", "x"}, deps}, {{"a", "y"}, deps}};
    results[1].declarations = {{{"a", "y"}, deps}, {{"a", "x"}, deps}};
    // a failed file has no entries; nothing of it is merged
    results[2].status = PomStatus::failed;
    CHECK(merge_dependencies(results) ==
          CoordinateList {{"a", "x"}, {"a", "y"}, {"b", "x"}});
}

TEST_CASE("index_origins gathers every place a dependency was declared")
{
    const Origin  deps {"", PomSection::dependencies};
    const Origin  managed {"", PomSection::dependency_management};
    const Origin  dev {"dev", PomSection::dependencies};
    PomFileList results(2);
    results[0].declarations = {{{"a", "x"}, dev}, {{"a", "x"}, deps}};
    results[1].declarations = {{{"a", "x"}, managed}, {{"a", "x"}, deps},
                               {{"b", "y"}, managed}};
    const OriginIndex index = index_origins(results);
    REQUIRE(index.size() == 2);
    // sorted, duplicates removed, outside profiles first
    CHECK(index.at({"a", "x"}) == std::vector< Origin > {deps, managed, dev});
    CHECK(index.at({"b", "y"}) == std::vector< Origin > {managed});
}
