#include "core/pom_reader.h"

#include "core/text.h"

#include <algorithm>
#include <exception>
#include <pugixml.hpp>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>

namespace deps_filter
{
namespace
{
/* Maven's implicit groupId for a <plugin> that does not name one. */
constexpr std::string_view default_plugin_group_id = "org.apache.maven.plugins";

/* groupId/artifactId of a <dependency> or <plugin>, trimmed, case kept. */
Dependency read_coordinate(pugi::xml_node   node,
                           std::string_view default_group_id)
{
    Dependency dep;
    dep.group_id    = trim(node.child_value("groupId"));
    dep.artifact_id = trim(node.child_value("artifactId"));
    if (dep.group_id.empty())
    {
        dep.group_id = default_group_id;
    }
    return dep;
}

/* Append the children of `container` named `child`, skipping (and logging)
 * entries without an artifactId. */
void collect(pugi::xml_node container, const char* child,
             std::string_view             default_group_id,
             const std::filesystem::path& file, std::string_view section,
             DependencyList& out)
{
    for (pugi::xml_node node : container.children(child))
    {
        Dependency dep = read_coordinate(node, default_group_id);
        if (dep.artifact_id.empty())
        {
            spdlog::warn("{}: <{}> in {} without artifactId at offset {}, "
                         "skipped",
                         to_utf8(file), child, section, node.offset_debug());
            continue;
        }
        if (dep.group_id.empty())
        {
            spdlog::warn("{}: {} in {} has no groupId", to_utf8(file),
                         dep.artifact_id, section);
        }
        out.push_back(std::move(dep));
    }
}

}  // namespace

PomResult read_pom_file(const std::filesystem::path& file) noexcept
{
    PomResult result {file, {}, {}};
    try
    {
        pugi::xml_document doc;
        // path::c_str() is wchar_t* on Windows: pugixml then opens the file
        // with its wide name, so non-ASCII paths work
        const pugi::xml_parse_result parsed = doc.load_file(file.c_str());
        if (!parsed)
        {
            result.error = std::string("XML parse error: ") +
                           parsed.description() + " at offset " +
                           std::to_string(parsed.offset);
            return result;
        }

        const pugi::xml_node project = doc.child("project");
        if (!project)
        {
            result.error = "no <project> root element, not a Maven pom";
            return result;
        }

        const pugi::xml_node build = project.child("build");
        collect(project.child("dependencies"), "dependency", {}, file,
                "dependencies", result.dependencies);
        collect(project.child("dependencyManagement").child("dependencies"),
                "dependency", {}, file, "dependencyManagement",
                result.dependencies);
        collect(build.child("plugins"), "plugin", default_plugin_group_id, file,
                "build/plugins", result.dependencies);
        collect(build.child("pluginManagement").child("plugins"), "plugin",
                default_plugin_group_id, file, "build/pluginManagement",
                result.dependencies);

        spdlog::debug("{}: {} dependencies", to_utf8(file),
                      result.dependencies.size());
    } catch (const std::exception& e)
    {
        result.dependencies.clear();
        result.error = e.what();
    } catch (...)
    {
        result.dependencies.clear();
        result.error = "unknown error";
    }
    return result;
}

PomResultList read_pom_files(const PathList& files, ConcurrencyMode mode,
                             std::size_t jobs)
{
    spdlog::info("reading {} pom files with {} ({} jobs)", files.size(),
                 to_string(mode), jobs);
    PomResultList results(files.size());
    // each task writes only its own slot; read_pom_file never throws
    run_indexed(mode, files.size(), jobs,
                [&results, &files](std::size_t i)
                {
                    results[i] = read_pom_file(files[i]);
                });
    return results;
}

DependencyList merge_dependencies(const PomResultList& results)
{
    DependencyList all;
    for (const auto& result : results)
    {
        all.insert(all.end(), result.dependencies.begin(),
                   result.dependencies.end());
    }
    std::ranges::sort(all);
    const auto [first, last] = std::ranges::unique(all);
    all.erase(first, last);
    return all;
}
}  // namespace deps_filter
