#include "core/maven/pom_parser.h"

#include "core/common/text.h"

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
Coordinate read_coordinate(pugi::xml_node   node,
                           std::string_view default_group_id)
{
    Coordinate dep;
    dep.group_id    = trim(node.child_value("groupId"));
    dep.artifact_id = trim(node.child_value("artifactId"));
    if (dep.group_id.empty())
    {
        dep.group_id = default_group_id;
    }
    return dep;
}

/* Append the children of `container` named `child` to pom.declarations. A
 * declaration without an artifactId is skipped and one without a groupId
 * is kept; both leave a warning in pom.diagnostics. */
void collect(pugi::xml_node container, const char* child,
             std::string_view default_group_id, const Origin& origin,
             PomFile& pom)
{
    for (pugi::xml_node node : container.children(child))
    {
        Coordinate dep = read_coordinate(node, default_group_id);
        if (dep.artifact_id.empty())
        {
            pom.diagnostics.push_back(
                fmt::format("<{}> in {} without artifactId at offset {}, "
                            "skipped",
                            child, origin.to_string(), node.offset_debug()));
            continue;
        }
        if (dep.group_id.empty())
        {
            pom.diagnostics.push_back(fmt::format(
                "{} in {} has no groupId at offset {}", dep.artifact_id,
                origin.to_string(), node.offset_debug()));
        }
        pom.declarations.push_back({std::move(dep), origin});
    }
}

/* The four sections of <project>, or of one <profile> (which has the same
 * ones), in this order. */
void collect_sections(pugi::xml_node scope, const std::string& profile,
                      PomFile& pom)
{
    const pugi::xml_node build = scope.child("build");
    collect(scope.child("dependencies"), "dependency", {},
            {profile, PomSection::dependencies}, pom);
    collect(scope.child("dependencyManagement").child("dependencies"),
            "dependency", {}, {profile, PomSection::dependency_management},
            pom);
    collect(build.child("plugins"), "plugin", default_plugin_group_id,
            {profile, PomSection::plugins}, pom);
    collect(build.child("pluginManagement").child("plugins"), "plugin",
            default_plugin_group_id, {profile, PomSection::plugin_management},
            pom);
}

/* Maven's id of a profile that does not name one. */
constexpr std::string_view default_profile_id = "default";

DeclaredGav read_gav(pugi::xml_node node)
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
    model.own        = read_gav(project);
    model.properties = read_properties(project);
    if (const pugi::xml_node parent = project.child("parent"))
    {
        ParentReference reference;
        reference.gav = read_gav(parent);
        if (const pugi::xml_node relative = parent.child("relativePath"))
        {
            reference.relative_path = trim(relative.child_value());
        }
        model.parent = std::move(reference);
    }
}

}  // namespace

PomFile parse_pom(const std::filesystem::path& file) noexcept
{
    PomFile pom;
    pom.file = file;
    try
    {
        pugi::xml_document doc;
        // path::c_str() is wchar_t* on Windows: pugixml then opens the file
        // with its wide name, so non-ASCII paths work
        const pugi::xml_parse_result parsed = doc.load_file(file.c_str());
        if (!parsed)
        {
            pom.status = PomStatus::failed;
            pom.error  = fmt::format("XML parse error: {} at offset {}",
                                     parsed.description(), parsed.offset);
            return pom;
        }

        const pugi::xml_node project = doc.child("project");
        if (!project)
        {
            // e.g. a checkstyle-pom-rules.xml: a file name that matched,
            // not a missing pom
            pom.status = PomStatus::not_a_pom;
            pom.error  = fmt::format("root element is <{}>, not <project>",
                                     doc.document_element().name());
            return pom;
        }

        read_model(project, pom.model);
        collect_sections(project, {}, pom);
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
            collect_sections(profile, id, pom);
            PropertyMap properties = read_properties(profile);
            if (!properties.empty())
            {
                // a later profile with the same id adds to the earlier one
                auto& merged = pom.model.profile_properties[id];
                for (auto& [name, value] : properties)
                {
                    merged[name] = std::move(value);
                }
            }
        }

        spdlog::debug("{}: {} dependencies, {} warnings", to_utf8(file),
                      pom.declarations.size(), pom.diagnostics.size());
    } catch (const std::exception& e)
    {
        // a half-read file is a failed file: keep nothing of it
        pom.declarations.clear();
        pom.diagnostics.clear();
        pom.model  = {};
        pom.status = PomStatus::failed;
        pom.error  = e.what();
    } catch (...)
    {
        pom.declarations.clear();
        pom.diagnostics.clear();
        pom.model  = {};
        pom.status = PomStatus::failed;
        pom.error  = "unknown error";
    }
    return pom;
}

PomFileList parse_poms(const PathList& files, ConcurrencyMode mode,
                       std::size_t jobs)
{
    spdlog::info("reading {} pom files with {} ({} jobs)", files.size(),
                 to_string(mode), jobs);
    PomFileList poms(files.size());
    // each task writes only its own slot; parse_pom never throws
    parallel_for_each_index(mode, files.size(), jobs,
                            [&poms, &files](std::size_t i)
                            {
                                poms[i] = parse_pom(files[i]);
                            });
    return poms;
}

PomReadSummary count_pom_outcomes(const PomFileList& poms)
{
    PomReadSummary summary;
    summary.files = poms.size();
    for (const auto& pom : poms)
    {
        switch (pom.status)
        {
        case PomStatus::read:
            if (pom.diagnostics.empty())
            {
                ++summary.clean;
            } else
            {
                ++summary.with_warnings;
                summary.warnings += pom.diagnostics.size();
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

void log_pom_diagnostics(const PomFileList& poms)
{
    for (const auto& pom : poms)
    {
        if (pom.clean())
        {
            continue;
        }
        const std::string file = to_utf8(pom.file);
        for (const auto& warning : pom.diagnostics)
        {
            spdlog::warn("{}: {}", file, warning);
        }
        switch (pom.status)
        {
        case PomStatus::read:
            break;
        case PomStatus::not_a_pom:
            spdlog::warn("{}: skipped, not a Maven pom: {}", file, pom.error);
            break;
        case PomStatus::failed:
            spdlog::error("{}: cannot read: {}", file, pom.error);
            break;
        }
    }
}

CoordinateList unique_coordinates(const PomFileList& poms)
{
    CoordinateList all;
    for (const auto& pom : poms)
    {
        for (const auto& declaration : pom.declarations)
        {
            all.push_back(declaration.coordinate);
        }
    }
    std::ranges::sort(all);
    const auto [first, last] = std::ranges::unique(all);
    all.erase(first, last);
    return all;
}

OriginIndex origins_by_coordinate(const PomFileList& poms)
{
    OriginIndex index;
    for (const auto& pom : poms)
    {
        for (const auto& declaration : pom.declarations)
        {
            index[declaration.coordinate].push_back(declaration.origin);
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
