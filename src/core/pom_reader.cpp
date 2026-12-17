#include "core/pom_reader.h"

#include "core/text.h"

#include <algorithm>
#include <exception>
#include <fmt/format.h>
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

/* Append the children of `container` named `child` to result.dependencies.
 * An entry without an artifactId is skipped and an entry without a groupId
 * is kept; both leave a warning in result.warnings. */
void collect(pugi::xml_node container, const char* child,
             std::string_view default_group_id, std::string_view section,
             PomResult& result)
{
    for (pugi::xml_node node : container.children(child))
    {
        Dependency dep = read_coordinate(node, default_group_id);
        if (dep.artifact_id.empty())
        {
            result.warnings.push_back(
                fmt::format("<{}> in {} without artifactId at offset {}, "
                            "skipped",
                            child, section, node.offset_debug()));
            continue;
        }
        if (dep.group_id.empty())
        {
            result.warnings.push_back(
                fmt::format("{} in {} has no groupId at offset {}",
                            dep.artifact_id, section, node.offset_debug()));
        }
        result.dependencies.push_back(std::move(dep));
    }
}

}  // namespace

PomResult read_pom_file(const std::filesystem::path& file) noexcept
{
    PomResult result;
    result.file = file;
    try
    {
        pugi::xml_document doc;
        // path::c_str() is wchar_t* on Windows: pugixml then opens the file
        // with its wide name, so non-ASCII paths work
        const pugi::xml_parse_result parsed = doc.load_file(file.c_str());
        if (!parsed)
        {
            result.status = PomStatus::failed;
            result.error  = fmt::format("XML parse error: {} at offset {}",
                                        parsed.description(), parsed.offset);
            return result;
        }

        const pugi::xml_node project = doc.child("project");
        if (!project)
        {
            // e.g. a checkstyle-pom-rules.xml: a file name that matched,
            // not a missing pom
            result.status = PomStatus::not_a_pom;
            result.error  = fmt::format("root element is <{}>, not <project>",
                                        doc.document_element().name());
            return result;
        }

        const pugi::xml_node build = project.child("build");
        collect(project.child("dependencies"), "dependency", {},
                "dependencies", result);
        collect(project.child("dependencyManagement").child("dependencies"),
                "dependency", {}, "dependencyManagement", result);
        collect(build.child("plugins"), "plugin", default_plugin_group_id,
                "build/plugins", result);
        collect(build.child("pluginManagement").child("plugins"), "plugin",
                default_plugin_group_id, "build/pluginManagement", result);

        spdlog::debug("{}: {} dependencies, {} warnings", to_utf8(file),
                      result.dependencies.size(), result.warnings.size());
    } catch (const std::exception& e)
    {
        // a half-read file is a failed file: keep nothing of it
        result.dependencies.clear();
        result.warnings.clear();
        result.status = PomStatus::failed;
        result.error  = e.what();
    } catch (...)
    {
        result.dependencies.clear();
        result.warnings.clear();
        result.status = PomStatus::failed;
        result.error  = "unknown error";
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

PomReadSummary summarize(const PomResultList& results)
{
    PomReadSummary summary;
    summary.files = results.size();
    for (const auto& result : results)
    {
        switch (result.status)
        {
        case PomStatus::read:
            if (result.warnings.empty())
            {
                ++summary.clean;
            } else
            {
                ++summary.with_warnings;
                summary.warnings += result.warnings.size();
            }
            break;
        case PomStatus::not_a_pom:
            ++summary.not_a_pom;
            break;
        case PomStatus::failed:
            ++summary.failed;
            break;
        }
    }
    return summary;
}

void log_pom_results(const PomResultList& results)
{
    for (const auto& result : results)
    {
        if (result.clean())
        {
            continue;
        }
        const std::string file = to_utf8(result.file);
        for (const auto& warning : result.warnings)
        {
            spdlog::warn("{}: {}", file, warning);
        }
        switch (result.status)
        {
        case PomStatus::read:
            break;
        case PomStatus::not_a_pom:
            spdlog::warn("{}: skipped, not a Maven pom: {}", file,
                         result.error);
            break;
        case PomStatus::failed:
            spdlog::error("{}: cannot read: {}", file, result.error);
            break;
        }
    }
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
