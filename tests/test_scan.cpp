#include "core/scan.h"
#include "test_support.h"

#include <doctest/doctest.h>
#include <filesystem>

using namespace deps_filter;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

namespace
{
/* A two-module tree: root (the parent) and core, which inherits the
 * groupId and a property; root depends on core, a module of the tree. */
void write_tree(const TempDir& dir)
{
    write_file(dir / "src/pom.xml", R"(<project>
  <groupId>com.acme</groupId>
  <artifactId>root</artifactId>
  <version>1.0</version>
  <properties><spring.group>org.springframework</spring.group></properties>
  <dependencies>
    <dependency><groupId>com.acme</groupId><artifactId>core</artifactId></dependency>
    <dependency><groupId>${spring.group}</groupId><artifactId>spring-core</artifactId></dependency>
    <dependency><groupId>com.google.guava</groupId><artifactId>guava</artifactId></dependency>
  </dependencies>
</project>)");
    write_file(dir / "src/core/pom.xml", R"(<project>
  <parent><groupId>com.acme</groupId><artifactId>root</artifactId><version>1.0</version></parent>
  <artifactId>core</artifactId>
  <dependencies>
    <dependency><groupId>io.netty</groupId><artifactId>netty-all</artifactId></dependency>
    <dependency><groupId>${spring.group}</groupId><artifactId>spring-core</artifactId></dependency>
  </dependencies>
</project>)");
    write_file(dir / "filter.ini", "org.springframework*:*\n");
}

ScanRequest request_for(const TempDir& dir)
{
    return {.include = dir / "src",
            .filter  = dir / "filter.ini",
            .output  = dir / "out",
            .format  = "xlsx",
            .mode    = ConcurrencyMode::thread_pool,
            .jobs    = 2};
}
}  // namespace

TEST_CASE("scan_project runs every stage and keeps what each found")
{
    TempDir dir;
    write_tree(dir);

    const ProjectScan scan = scan_project(request_for(dir));

    CHECK(scan.rules.size() == 1);
    CHECK(scan.discovery.files.size() == 2);
    REQUIRE(scan.poms.size() == 2);
    CHECK(scan.inheritance.local_parents == 1);
    CHECK(scan.inheritance.external_parents == 0);
    CHECK(scan.outcomes.clean == 2);
    CHECK(scan.own_modules == CoordinateList {
                                  {"com.acme", "core"}
    });
    CHECK(scan.coordinates == CoordinateList {
                                  {   "com.google.guava",       "guava"},
                                  {           "io.netty",   "netty-all"},
                                  {"org.springframework", "spring-core"}
    });
    CHECK(scan.classification.unknown == CoordinateList {
                                             {"com.google.guava",     "guava"},
                                             {        "io.netty", "netty-all"}
    });
    CHECK(scan.classification.confirmed ==
          ConfirmedList {
              {{"org.springframework", "spring-core"},
               "org.springframework*:*"}
    });
    CHECK(scan.origins.at({"org.springframework", "spring-core"}).size() == 1);
    CHECK(scan.audit.unused == 0);
    CHECK(std::filesystem::is_regular_file(scan.report));
    CHECK(scan.report.parent_path() == dir / "out");
    CHECK(scan.complete());
}

TEST_CASE("scan_project: a pom that cannot be read makes the scan "
          "incomplete, not failed")
{
    TempDir dir;
    write_tree(dir);
    write_file(dir / "src/broken/pom.xml", "<project><dependencies>");

    const ProjectScan scan = scan_project(request_for(dir));

    CHECK(scan.outcomes.failed == 1);
    CHECK_FALSE(scan.complete());
    // the readable poms are still in the report
    CHECK(scan.classification.unknown.size() == 2);
    CHECK(std::filesystem::is_regular_file(scan.report));
}

TEST_CASE("scan_project: a bad rules file stops the scan before any work")
{
    TempDir dir;
    write_tree(dir);
    write_file(dir / "filter.ini", "no-colon-here\n");

    CHECK_THROWS(scan_project(request_for(dir)));
    CHECK_FALSE(std::filesystem::exists(dir / "out"));
}
