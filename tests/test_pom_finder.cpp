#include "core/maven/pom_finder.h"

#include "core/common/text.h"
#include "test_support.h"

#include <doctest/doctest.h>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

#ifndef _WIN32
#    include <unistd.h>
#endif

using namespace deps_filter;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;
namespace fs = std::filesystem;

TEST_CASE("is_pom_file: *.xml with 'pom' in the name, not flattened")
{
    CHECK(is_pom_file("pom.xml"));
    CHECK(is_pom_file("POM.XML"));
    CHECK(is_pom_file("dir/pom-dev.xml"));
    CHECK(is_pom_file("parent-pom.xml"));
    CHECK_FALSE(is_pom_file(".flattened-pom.xml"));
    CHECK_FALSE(is_pom_file("pom.xml.bak"));
    CHECK_FALSE(is_pom_file("build.xml"));
    CHECK_FALSE(is_pom_file("pom"));
}

TEST_CASE("is_skipped_directory: build output, VCS and IDE directories")
{
    for (const char* name :
         {"target", "node_modules", ".git", ".svn", ".hg", ".idea", ".gradle"})
    {
        CAPTURE(name);
        CHECK(is_skipped_directory(fs::path("a") / name));
    }
    CHECK_FALSE(is_skipped_directory("build"));
    CHECK_FALSE(is_skipped_directory("src"));
    CHECK_FALSE(is_skipped_directory("Target"));  // names are exact
}

TEST_CASE("find_pom_files finds poms recursively, sorted, skipping "
          "excluded directories")
{
    TempDir dir;
    for (const char* file :
         {"pom.xml", "b/pom.xml", "a/pom-dev.xml", "a/deep/er/pom.xml",
          "模块/pom.xml", "a/.flattened-pom.xml", "a/target/pom.xml",
          "node_modules/x/pom.xml", ".git/pom.xml", "a/readme.txt"})
    {
        write_file(dir / file, "<project/>");
    }
    const PomDiscovery found = find_pom_files(dir.path());
    CHECK(found.errors.empty());
    CHECK(found.files == PathList {dir / "a/deep/er/pom.xml",
                                   dir / "a/pom-dev.xml", dir / "b/pom.xml",
                                   dir / "pom.xml", dir / "模块/pom.xml"});
}

TEST_CASE("find_pom_files: an empty tree gives nothing, a missing one "
          "throws")
{
    TempDir dir;
    const PomDiscovery found = find_pom_files(dir.path());
    CHECK(found.files.empty());
    CHECK(found.errors.empty());
    CHECK_THROWS_AS(find_pom_files(dir / "missing"), std::runtime_error);
    write_file(dir / "file.txt", "x");
    CHECK_THROWS_AS(find_pom_files(dir / "file.txt"), std::runtime_error);
}

#ifndef _WIN32
TEST_CASE("find_pom_files: links to poms are read, links to directories "
          "are not followed, dangling pom links are reported")
{
    TempDir dir;
    write_file(dir / "outside/pom.xml", "<project/>");
    write_file(dir / "root/real/pom.xml", "<project/>");
    fs::create_directories(dir / "root/links");
    fs::create_symlink(dir / "outside/pom.xml", dir / "root/links/linked-pom.xml");
    fs::create_symlink(dir / "nowhere.xml", dir / "root/links/dangling-pom.xml");
    fs::create_directory_symlink(dir / "root/real", dir / "root/links/dir");
    fs::create_directory_symlink(dir / "root", dir / "root/links/loop");

    const PomDiscovery found = find_pom_files(dir / "root");
    CHECK(found.files == PathList {dir / "root/links/linked-pom.xml",
                                   dir / "root/real/pom.xml"});
    REQUIRE(found.errors.size() == 1);
    CHECK(found.errors[0].find("dangling-pom.xml") != std::string::npos);
}

TEST_CASE("find_pom_files reports a directory it cannot open and goes on")
{
    if (::geteuid() == 0)
    {
        // root reads every directory, permissions or not
        MESSAGE("skipped: running as root");
        return;
    }
    TempDir dir;
    write_file(dir / "a/pom.xml", "<project/>");
    write_file(dir / "locked/pom.xml", "<project/>");
    write_file(dir / "z/pom.xml", "<project/>");
    fs::permissions(dir / "locked", fs::perms::none);

    const PomDiscovery found = find_pom_files(dir.path());
    CHECK(found.files == PathList {dir / "a/pom.xml", dir / "z/pom.xml"});
    REQUIRE(found.errors.size() == 1);
    CHECK(found.errors[0].find("locked") != std::string::npos);
    CHECK(found.errors[0].find("cannot open directory") != std::string::npos);
}
#endif
