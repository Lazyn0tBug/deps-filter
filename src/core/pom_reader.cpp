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

/* Append the children of `container` named `child` to result.entries. An
 * entry without an artifactId is skipped and an entry without a groupId is
 * kept; both leave a warning in result.warnings. */
void collect(pugi::xml_node container, const char* child,
             std::string_view default_group_id, const Origin& origin,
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
                            child, origin.to_string(), node.offset_debug()));
            continue;
        }
        if (dep.group_id.empty())
        {
            result.warnings.push_back(fmt::format(
                "{} in {} has no groupId at offset {}", dep.artifact_id,
                origin.to_string(), node.offset_debug()));
        }
        result.entries.push_back({std::move(dep), origin});
    }
}

/* The four sections of <project>, or of one <profile> (which has the same
 * ones), in this order. */
void collect_sections(pugi::xml_node scope, const std::string& profile,
                      PomResult& result)
{
    const pugi::xml_node build = scope.child("build");
    collect(scope.child("dependencies"), "dependency", {},
            {profile, PomSection::dependencies}, result);
    collect(scope.child("dependencyManagement").child("dependencies"),
            "dependency", {}, {profile, PomSection::dependency_management},
            result);
    collect(build.child("plugins"), "plugin", default_plugin_group_id,
            {profile, PomSection::plugins}, result);
    collect(build.child("pluginManagement").child("plugins"), "plugin",
            default_plugin_group_id, {profile, PomSection::plugin_management},
            result);
}

/* Maven's id of a profile that does not name one. */
constexpr std::string_view default_profile_id = "default";

PomCoordinate read_pom_coordinate(pugi::xml_node node)
{
    return {trim(node.child_value("groupId")),
            trim(node.child_value("artifactId")),
            trim(node.child_value("version"))};
}

/* <properties> of `scope`: every child element, name -> trimmed text. A
 * name given twice keeps the later value, as in Maven. */
PropertyMap read_properties(pugi::xml_node scope)
{
    PropertyMap properties;
    for (pugi::xml_node property : scope.child("properties").children())
    {
        if (property.type() == pugi::node_element)
        {
            properties[property.name()] = trim(property.child_value());
        }
    }
    return properties;
}

/* Own coordinate, parent and properties of <project>. */
void read_model(pugi::xml_node project, PomModel& model)
{
    model.own        = read_pom_coordinate(project);
    model.properties = read_properties(project);
    if (const pugi::xml_node parent = project.child("parent"))
    {
        ParentReference reference;
        reference.coordinate = read_pom_coordinate(parent);
        if (const pugi::xml_node relative = parent.child("relativePath"))
        {
            reference.relative_path = trim(relative.child_value());
        }
        model.parent = std::move(reference);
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

        read_model(project, result.model);
        collect_sections(project, {}, result);
        // every profile, active or not: which ones are active is only known
        // when Maven runs, and a dependency left out would go unchecked
        for (pugi::xml_node profile :
             project.child("profiles").children("profile"))
        {
            std::string id = trim(profile.child_value("id"));
            if (id.empty())
            {
                id = default_profile_id;
            }
            collect_sections(profile, id, result);
            PropertyMap properties = read_properties(profile);
            if (!properties.empty())
            {
                // a later profile with the same id adds to the earlier one
                auto& merged = result.model.profile_properties[id];
                for (auto& [name, value] : properties)
                {
                    merged[name] = std::move(value);
                }
            }
        }

        spdlog::debug("{}: {} dependencies, {} warnings", to_utf8(file),
                      result.entries.size(), result.warnings.size());
    } catch (const std::exception& e)
    {
        // a half-read file is a failed file: keep nothing of it
        result.entries.clear();
        result.warnings.clear();
        result.model  = {};
        result.status = PomStatus::failed;
        result.error  = e.what();
    } catch (...)
    {
        result.entries.clear();
        result.warnings.clear();
        result.model  = {};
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
        for (const auto& entry : result.entries)
        {
            all.push_back(entry.dependency);
        }
    }
    std::ranges::sort(all);
    const auto [first, last] = std::ranges::unique(all);
    all.erase(first, last);
    return all;
}

OriginIndex index_origins(const PomResultList& results)
{
    OriginIndex index;
    for (const auto& result : results)
    {
        for (const auto& entry : result.entries)
        {
            index[entry.dependency].push_back(entry.origin);
        }
    }
    for (auto& [dependency, origins] : index)
    {
        std::ranges::sort(origins);
        const auto [first, last] = std::ranges::unique(origins);
        origins.erase(first, last);
    }
    return index;
}
}  // namespace deps_filter
