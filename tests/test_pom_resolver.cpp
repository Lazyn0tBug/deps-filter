#include "core/maven/pom_parser.h"
#include "core/maven/pom_resolver.h"
#include "test_support.h"

#include <algorithm>
#include <doctest/doctest.h>
#include <string>
#include <string_view>

using namespace deps_filter;
using deps_filter::test::TempDir;
using deps_filter::test::write_file;

namespace
{
/* A lookup over a fixed map. */
PropertyLookup lookup_of(const PropertyMap& map)
{
    return [&map](std::string_view name) -> const std::string*
    {
        const auto found = map.find(name);
        return found == map.end() ? nullptr : &found->second;
    };
}

/* Read `files` (relative to dir) in file order and resolve them. */
struct Tree
{
        PomFileList    results;
        ResolveSummary summary;
};

Tree resolve_tree(const TempDir&                       dir,
                  std::initializer_list< const char* > files)
{
    PathList paths;
    for (const char* file : files)
    {
        paths.push_back(dir / file);
    }
    Tree tree;
    tree.results = parse_poms(paths, ConcurrencyMode::sequential, 1);
    tree.summary = resolve_maven_inheritance(tree.results);
    return tree;
}

CoordinateList coordinates(const PomFile& result)
{
    CoordinateList list;
    for (const auto& entry : result.declarations)
    {
        list.push_back(entry.coordinate);
    }
    return list;
}

bool has_warning(const PomFile& result, std::string_view text)
{
    return std::ranges::any_of(result.diagnostics,
                               [text](const std::string& warning)
                               {
                                   return warning.find(text) !=
                                          std::string::npos;
                               });
}

/* A pom: <parent> (or none), own coordinate, <properties>, dependencies. */
std::string pom(std::string_view parent, std::string_view own,
                std::string_view properties, std::string_view dependencies)
{
    std::string text = "<project>";
    text += parent;
    text += own;
    text += "<properties>";
    text += properties;
    text += "</properties><dependencies>";
    text += dependencies;
    text += "</dependencies></project>";
    return text;
}

std::string dependency(std::string_view group, std::string_view artifact)
{
    return "<dependency><groupId>" + std::string(group) +
           "</groupId><artifactId>" + std::string(artifact) +
           "</artifactId></dependency>";
}
}  // namespace

TEST_CASE("expand_properties replaces references, also inside values")
{
    const PropertyMap map {
        {    "a",       "x"},
        {    "b",  "${a}-y"},
        {"empty",        ""},
        { "self", "${self}"},
        {    "p",    "${q}"},
        {    "q",    "${p}"}
    };
    const auto lookup = lookup_of(map);

    CHECK(expand_properties("plain", lookup) == Expansion {"plain", {}, {}});
    CHECK(expand_properties("", lookup) == Expansion {});
    CHECK(expand_properties("${a}", lookup).text == "x");
    CHECK(expand_properties("pre-${b}-${a}", lookup).text == "pre-x-y-x");
    CHECK(expand_properties("[${empty}]", lookup).text == "[]");

    const Expansion undefined =
        expand_properties("${nope}.${a}.${nope}", lookup);
    CHECK(undefined.text == "${nope}.x.${nope}");
    CHECK(undefined.undefined == std::vector< std::string > {"nope"});
    CHECK(undefined.cycles.empty());

    // a value that leads back to itself stays as written
    const Expansion self = expand_properties("${self}", lookup);
    CHECK(self.text == "${self}");
    CHECK(self.cycles == std::vector< std::string > {"self -> self"});
    const Expansion loop = expand_properties("${p}", lookup);
    CHECK(loop.text == "${p}");
    CHECK(loop.cycles == std::vector< std::string > {"p -> q -> p"});

    // no closing brace: not a reference
    CHECK(expand_properties("${a", lookup).text == "${a");
    CHECK(expand_properties("$a}", lookup).text == "$a}");
}

TEST_CASE("parse_pom reads the own coordinate, parent and properties")
{
    TempDir dir;
    write_file(dir / "pom.xml", R"(<project>
  <parent>
    <groupId> com.acme </groupId><artifactId>parent</artifactId>
    <version>1.0</version><relativePath>../build/pom.xml</relativePath>
  </parent>
  <artifactId>app</artifactId>
  <properties><a> 1 </a><b>${a}</b><!-- note --><a>2</a></properties>
  <profiles>
    <profile><id>dev</id><properties><a>dev</a></properties></profile>
    <profile><id>ci</id></profile>
  </profiles>
</project>)");
    const PomFile result = parse_pom(dir / "pom.xml");
    REQUIRE(result.status == PomStatus::read);
    const PomModel& model = result.model;
    CHECK(model.own == DeclaredGav {"", "app", ""});
    REQUIRE(model.parent);
    CHECK(model.parent->gav == DeclaredGav {"com.acme", "parent", "1.0"});
    CHECK(model.parent->relative_path == "../build/pom.xml");
    // a name given twice keeps the later value
    CHECK(model.properties == PropertyMap {
                                  {"a",    "2"},
                                  {"b", "${a}"}
    });
    CHECK(model.profile_properties ==
          std::map< std::string, PropertyMap, std::less<> > {
              {"dev", {{"a", "dev"}}}
    });

    write_file(dir / "x/pom.xml", "<project><parent><artifactId>p</artifactId>"
                                  "<relativePath/></parent></project>");
    const PomFile empty_path = parse_pom(dir / "x/pom.xml");
    REQUIRE(empty_path.model.parent);
    CHECK(empty_path.model.parent->relative_path == "");

    write_file(dir / "y/pom.xml", "<project><parent/></project>");
    CHECK_FALSE(
        parse_pom(dir / "y/pom.xml").model.parent->relative_path.has_value());
}

TEST_CASE("resolve_maven_inheritance: properties and coordinates come "
          "from the parent at ../pom.xml")
{
    TempDir dir;
    write_file(dir / "pom.xml",
               pom("",
                   "<groupId>com.acme</groupId><artifactId>root</artifactId>"
                   "<version>2.0</version>",
                   "<lib.group>org.lib</lib.group><suffix>core</suffix>",
                   dependency("${lib.group}", "lib-${suffix}")));
    write_file(dir / "app/pom.xml",
               pom("<parent><groupId>com.acme</groupId>"
                   "<artifactId>root</artifactId><version>2.0</version>"
                   "</parent>",
                   "<artifactId>app</artifactId>",
                   "<suffix>api</suffix>",  // the child's value wins
                   dependency("${lib.group}", "lib-${suffix}") +
                       dependency("${project.groupId}", "util") +
                       dependency("${project.parent.groupId}",
                                  "${project.artifactId}-${pom.version}") +
                       dependency("${parent.groupId}", "x")));
    const Tree tree = resolve_tree(dir, {"app/pom.xml", "pom.xml"});

    CHECK(tree.results[0].diagnostics.empty());
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              { "org.lib", "lib-api"},
                                              {"com.acme",    "util"},
                                              {"com.acme", "app-2.0"},
                                              {"com.acme",       "x"}
    });
    CHECK(coordinates(tree.results[1]) == CoordinateList {
                                              {"org.lib", "lib-core"}
    });
    // the module's own groupId is inherited
    CHECK(tree.results[0].own_coordinate == Coordinate {"com.acme", "app"});
    CHECK(tree.results[1].own_coordinate == Coordinate {"com.acme", "root"});
    CHECK(tree.summary == ResolveSummary {.local_parents      = 1,
                                          .external_parents   = 0,
                                          .expanded_entries   = 5,
                                          .unexpanded_entries = 0});
}

TEST_CASE("resolve_maven_inheritance: relativePath to a file or a "
          "directory, else the parent by coordinate")
{
    TempDir           dir;
    const std::string parent_pom =
        pom("", "<groupId>g</groupId><artifactId>parent</artifactId>",
            "<x>from-parent</x>", "");
    write_file(dir / "build/parent/pom.xml", parent_pom);
    const std::string parent_ref =
        "<parent><groupId>g</groupId><artifactId>parent</artifactId>";
    write_file(dir / "a/pom.xml",
               pom(parent_ref +
                       "<relativePath>../build/parent</relativePath></parent>",
                   "<artifactId>a</artifactId>", "", dependency("g", "${x}")));
    write_file(dir / "b/pom.xml",
               pom(parent_ref + "<relativePath>../build/parent/pom.xml"
                                "</relativePath></parent>",
                   "<artifactId>b</artifactId>", "", dependency("g", "${x}")));
    // <relativePath/>: no lookup by path, found by groupId:artifactId
    write_file(dir / "c/d/pom.xml",
               pom(parent_ref + "<relativePath/></parent>",
                   "<artifactId>d</artifactId>", "", dependency("g", "${x}")));
    const Tree tree = resolve_tree(
        dir, {"a/pom.xml", "b/pom.xml", "build/parent/pom.xml", "c/d/pom.xml"});
    for (const std::size_t i : {0U, 1U, 3U})
    {
        CAPTURE(i);
        CHECK(tree.results[i].clean());
        CHECK(coordinates(tree.results[i]) == CoordinateList {
                                                  {"g", "from-parent"}
        });
    }
    CHECK(tree.summary.local_parents == 3);
}

TEST_CASE("resolve_maven_inheritance: a relativePath to another pom "
          "warns and falls back to the coordinate")
{
    TempDir dir;
    write_file(
        dir / "pom.xml",
        pom("", "<groupId>g</groupId><artifactId>aggregator</artifactId>",
            "<x>wrong</x>", ""));
    write_file(dir / "parent/pom.xml",
               pom("", "<groupId>g</groupId><artifactId>parent</artifactId>",
                   "<x>right</x>", ""));
    const std::string parent_ref =
        "<parent><groupId>g</groupId><artifactId>parent</artifactId>";
    // given explicitly: a warning
    write_file(dir / "a/pom.xml",
               pom(parent_ref + "<relativePath>../pom.xml</relativePath>"
                                "</parent>",
                   "<artifactId>a</artifactId>", "", dependency("g", "${x}")));
    // the default ../pom.xml is often only the module list: no warning
    write_file(dir / "b/pom.xml",
               pom(parent_ref + "</parent>", "<artifactId>b</artifactId>", "",
                   dependency("g", "${x}")));
    const Tree tree = resolve_tree(
        dir, {"a/pom.xml", "b/pom.xml", "parent/pom.xml", "pom.xml"});

    REQUIRE(tree.results[0].diagnostics.size() == 1);
    CHECK(has_warning(tree.results[0], "relativePath leads to"));
    CHECK(has_warning(tree.results[0], "which is g:aggregator"));
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {"g", "right"}
    });
    CHECK(tree.results[1].clean());
    CHECK(coordinates(tree.results[1]) == CoordinateList {
                                              {"g", "right"}
    });
}

TEST_CASE("resolve_maven_inheritance: an outside parent leaves its "
          "properties unknown")
{
    TempDir dir;
    write_file(dir / "pom.xml",
               pom("<parent><groupId>org.springframework.boot</groupId>"
                   "<artifactId>spring-boot-starter-parent</artifactId>"
                   "<version>3.2.0</version></parent>",
                   "<groupId>shop</groupId><artifactId>shop</artifactId>", "",
                   dependency("org.slf4j", "slf4j-api") +
                       dependency("${boot.group}", "x")));
    write_file(
        dir / "web/pom.xml",
        pom("<parent><groupId>shop</groupId><artifactId>shop</artifactId>"
            "</parent>",
            "<artifactId>web</artifactId>", "",
            dependency("${project.groupId}", "${web.artifact}")));
    const Tree tree = resolve_tree(dir, {"pom.xml", "web/pom.xml"});

    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {    "org.slf4j", "slf4j-api"},
                                              {"${boot.group}",         "x"}
    });
    REQUIRE(tree.results[0].diagnostics.size() == 1);
    CHECK(has_warning(tree.results[0], "${boot.group}:x in dependencies: "
                                       "property boot.group is not defined "
                                       "(an outside parent may define it); "
                                       "left as written"));
    // the module inherits the outside parent through the root
    CHECK(coordinates(tree.results[1]) == CoordinateList {
                                              {"shop", "${web.artifact}"}
    });
    CHECK(has_warning(tree.results[1], "an outside parent may define it"));
    CHECK(tree.summary == ResolveSummary {.local_parents      = 1,
                                          .external_parents   = 1,
                                          .expanded_entries   = 0,
                                          .unexpanded_entries = 2});
}

TEST_CASE("resolve_maven_inheritance: profile properties apply to that "
          "profile only")
{
    TempDir dir;
    write_file(dir / "pom.xml", R"(<project>
  <groupId>g</groupId><artifactId>a</artifactId>
  <properties><lib>main-lib</lib></properties>
  <dependencies>
    <dependency><groupId>g</groupId><artifactId>${lib}</artifactId></dependency>
    <dependency><groupId>g</groupId><artifactId>${only.dev}</artifactId></dependency>
  </dependencies>
  <profiles>
    <profile><id>dev</id>
      <properties><lib>dev-lib</lib><only.dev>dev-only</only.dev></properties>
      <dependencies>
        <dependency><groupId>g</groupId><artifactId>${lib}</artifactId></dependency>
      </dependencies>
    </profile>
    <profile><id>ci</id>
      <dependencies>
        <dependency><groupId>g</groupId><artifactId>${lib}</artifactId></dependency>
      </dependencies>
    </profile>
  </profiles>
</project>)");
    const Tree tree = resolve_tree(dir, {"pom.xml"});
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {"g",    "main-lib"},
                                              {"g", "${only.dev}"},
                                              {"g",     "dev-lib"},
                                              {"g",    "main-lib"}
    });
    REQUIRE(tree.results[0].diagnostics.size() == 1);
    CHECK(has_warning(tree.results[0], "property only.dev is not defined; "
                                       "left as written"));
}

TEST_CASE("resolve_maven_inheritance: several poms with the parent's "
          "coordinate")
{
    TempDir           dir;
    const std::string parent_ref =
        "<parent><groupId>g</groupId><artifactId>p</artifactId>"
        "<version>2</version><relativePath/></parent>";
    write_file(dir / "old/pom.xml",
               pom("",
                   "<groupId>g</groupId><artifactId>p</artifactId>"
                   "<version>1</version>",
                   "<x>one</x>", ""));
    write_file(dir / "new/pom.xml",
               pom("",
                   "<groupId>g</groupId><artifactId>p</artifactId>"
                   "<version>2</version>",
                   "<x>two</x>", ""));
    write_file(dir / "m/pom.xml", pom(parent_ref, "<artifactId>m</artifactId>",
                                      "", dependency("g", "${x}")));
    const Tree tree =
        resolve_tree(dir, {"m/pom.xml", "new/pom.xml", "old/pom.xml"});
    // the one with the parent's version, whatever the file order
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {"g", "two"}
    });
    CHECK(has_warning(tree.results[0], "parent g:p:2 matches 2 poms"));
}

TEST_CASE("resolve_maven_inheritance: parents that lead back in a loop "
          "are cut")
{
    TempDir dir;
    write_file(dir / "a/pom.xml",
               pom("<parent><groupId>g</groupId><artifactId>b</artifactId>"
                   "<relativePath>../b</relativePath></parent>",
                   "<artifactId>a</artifactId>", "<x>a</x>",
                   dependency("g", "${x}-${y}")));
    write_file(dir / "b/pom.xml",
               pom("<parent><groupId>g</groupId><artifactId>a</artifactId>"
                   "<relativePath>../a</relativePath></parent>",
                   "<artifactId>b</artifactId>", "<y>b</y>",
                   dependency("g", "${x}-${y}")));
    const Tree tree = resolve_tree(dir, {"a/pom.xml", "b/pom.xml"});
    // b's parent a is cut; a still inherits from b
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {"g", "a-b"}
    });
    CHECK(has_warning(tree.results[1], "leads back to this pom"));
    CHECK(has_warning(tree.results[1], "property x is not defined"));
    CHECK(tree.summary.local_parents == 1);
}

TEST_CASE("resolve_maven_inheritance: properties that refer to each "
          "other are warned about, and failed files are left alone")
{
    TempDir dir;
    write_file(dir / "a/pom.xml",
               pom("", "<groupId>g</groupId><artifactId>a</artifactId>",
                   "<p>${q}</p><q>${p}</q>", dependency("g", "${p}")));
    write_file(dir / "b/pom.xml", "<project><dependencies>");
    const Tree tree = resolve_tree(dir, {"a/pom.xml", "b/pom.xml"});
    CHECK(coordinates(tree.results[0]) == CoordinateList {
                                              {"g", "${p}"}
    });
    CHECK(has_warning(tree.results[0],
                      "properties refer to each other (p -> q -> p)"));
    CHECK(tree.results[1].failed());
    CHECK(tree.results[1].diagnostics.empty());
    CHECK(tree.results[1].own_coordinate == Coordinate {});
}

TEST_CASE("remove_own_modules takes out the project's own poms")
{
    TempDir dir;
    write_file(dir / "pom.xml",
               pom("", "<groupId>shop</groupId><artifactId>shop</artifactId>",
                   "", ""));
    write_file(
        dir / "core/pom.xml",
        pom("<parent><groupId>shop</groupId><artifactId>shop</artifactId>"
            "</parent>",
            "<artifactId>shop-core</artifactId>", "",
            dependency("org.slf4j", "slf4j-api")));
    write_file(
        dir / "web/pom.xml",
        pom("<parent><groupId>shop</groupId><artifactId>shop</artifactId>"
            "</parent>",
            "<artifactId>shop-web</artifactId>", "",
            dependency("${project.groupId}", "shop-core") +
                // same artifactId, another group: not a module
                dependency("other", "shop-core")));
    write_file(dir / "broken/pom.xml", "<project>");
    const Tree tree = resolve_tree(
        dir, {"broken/pom.xml", "core/pom.xml", "pom.xml", "web/pom.xml"});

    CoordinateList       dependencies = unique_coordinates(tree.results);
    const CoordinateList dropped =
        remove_own_modules(dependencies, tree.results);
    CHECK(dropped == CoordinateList {
                         {"shop", "shop-core"}
    });
    CHECK(dependencies == CoordinateList {
                              {"org.slf4j", "slf4j-api"},
                              {    "other", "shop-core"}
    });

    CoordinateList none {
        {"a", "b"}
    };
    CHECK(remove_own_modules(none, {}).empty());
    CHECK(none == CoordinateList {
                      {"a", "b"}
    });
}
