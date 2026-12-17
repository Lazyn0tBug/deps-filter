#include "core/pom_resolver.h"

#include "core/text.h"

#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <map>
#include <optional>
#include <spdlog/spdlog.h>
#include <system_error>
#include <utility>

namespace deps_filter
{
namespace fs = std::filesystem;

namespace
{
constexpr std::string_view reference_start = "${";

void add_once(std::vector< std::string >& list, std::string item)
{
    if (std::ranges::find(list, item) == list.end())
    {
        list.push_back(std::move(item));
    }
}

void expand_into(std::string_view text, const PropertyLookup& lookup,
                 std::vector< std::string >& stack, Expansion& out,
                 std::string& dest)
{
    std::size_t pos = 0;
    while (true)
    {
        const std::size_t start = text.find(reference_start, pos);
        const std::size_t end   = start == std::string_view::npos
                                      ? std::string_view::npos
                                      : text.find('}', start + 2);
        if (end == std::string_view::npos)
        {
            dest.append(text.substr(pos));
            return;
        }
        dest.append(text.substr(pos, start - pos));
        const std::string_view whole = text.substr(start, end - start + 1);
        const std::string_view name  = whole.substr(2, whole.size() - 3);
        pos                          = end + 1;

        const auto loop = std::ranges::find(stack, name);
        if (loop != stack.end())
        {
            std::string cycle;
            for (auto it = loop; it != stack.end(); ++it)
            {
                cycle += *it + " -> ";
            }
            cycle += name;
            add_once(out.cycles, std::move(cycle));
            dest.append(whole);
            continue;
        }
        const std::string* value = lookup(name);
        if (value == nullptr)
        {
            add_once(out.undefined, std::string(name));
            dest.append(whole);
            continue;
        }
        stack.emplace_back(name);
        expand_into(*value, lookup, stack, out, dest);
        stack.pop_back();
    }
}

bool has_reference(std::string_view text)
{
    return text.find(reference_start) != std::string_view::npos;
}

/* A path in one spelling for both the walk's files and <relativePath>. */
fs::path normal_path(const fs::path& path)
{
    std::error_code ec;
    fs::path        absolute = fs::absolute(path, ec);
    return (ec ? path : absolute).lexically_normal();
}

/* groupId, artifactId and version of a pom with what it inherits from the
 * <parent> element: a pom without its own groupId or version takes the
 * parent's. Still as written, ${...} not expanded. */
PomCoordinate inherited_coordinate(const PomModel& model)
{
    PomCoordinate coordinate = model.own;
    if (model.parent)
    {
        if (coordinate.group_id.empty())
        {
            coordinate.group_id = model.parent->coordinate.group_id;
        }
        if (coordinate.version.empty())
        {
            coordinate.version = model.parent->coordinate.version;
        }
    }
    return coordinate;
}

std::string key_of(const PomCoordinate& coordinate)
{
    return coordinate.group_id + ':' + coordinate.artifact_id;
}

/* project.*, pom.*, project.parent.* and parent.* of one pom; only the
 * values it has. */
PropertyMap builtin_properties(const PomModel& model)
{
    PropertyMap builtins;
    const auto  own = inherited_coordinate(model);
    const auto  add =
        [&builtins](const std::string& prefix, const PomCoordinate& coordinate)
    {
        if (!coordinate.group_id.empty())
        {
            builtins[prefix + "groupId"] = coordinate.group_id;
        }
        if (!coordinate.artifact_id.empty())
        {
            builtins[prefix + "artifactId"] = coordinate.artifact_id;
        }
        if (!coordinate.version.empty())
        {
            builtins[prefix + "version"] = coordinate.version;
        }
    };
    add("project.", own);
    add("pom.", own);  // Maven 2 names, still accepted
    if (model.parent)
    {
        add("project.parent.", model.parent->coordinate);
        add("parent.", model.parent->coordinate);
    }
    return builtins;
}

const std::string* find_in(const PropertyMap& map, std::string_view name)
{
    const auto found = map.find(name);
    return found == map.end() ? nullptr : &found->second;
}

/* Resolution of the poms of one run. */
class Resolver
{
    public:
        explicit Resolver(PomResultList& results) : results_ {results}
        {
            for (std::size_t i = 0; i < results_.size(); ++i)
            {
                if (results_[i].status != PomStatus::read)
                {
                    continue;
                }
                by_path_.emplace(normal_path(results_[i].file), i);
                by_key_[key_of(inherited_coordinate(results_[i].model))]
                    .push_back(i);
            }
            parent_.resize(results_.size());
            external_.resize(results_.size(), false);
            effective_.resize(results_.size());
        }

        ResolveSummary run()
        {
            for (std::size_t i = 0; i < results_.size(); ++i)
            {
                if (results_[i].status == PomStatus::read &&
                    results_[i].model.parent)
                {
                    find_parent(i);
                }
            }
            break_cycles();
            for (std::size_t i = 0; i < results_.size(); ++i)
            {
                if (results_[i].status == PomStatus::read)
                {
                    expand_pom(i);
                }
            }
            return summary_;
        }

    private:
        PomResultList&                                      results_;
        std::map< fs::path, std::size_t >                   by_path_;
        std::map< std::string, std::vector< std::size_t > > by_key_;
        std::vector< std::optional< std::size_t > >         parent_;
        // the chain of parents ends outside the poms read
        std::vector< bool >                         external_;
        std::vector< std::optional< PropertyMap > > effective_;
        ResolveSummary                              summary_;

        void warn(std::size_t i, std::string message)
        {
            results_[i].warnings.push_back(std::move(message));
        }

        std::string file(std::size_t i) const
        {
            return to_utf8(results_[i].file);
        }

        /* The pom at <relativePath>, when it was read; nullopt when the
         * path is empty or leads to no pom that was read. */
        std::optional< std::size_t > at_relative_path(std::size_t i) const
        {
            const ParentReference& parent = *results_[i].model.parent;
            const std::string      relative =
                parent.relative_path.value_or("../pom.xml");
            if (relative.empty())
            {
                return std::nullopt;
            }
            fs::path path =
                results_[i].file.parent_path() / path_from_utf8(relative);
            std::error_code ec;
            if (fs::is_directory(path, ec))
            {
                path /= "pom.xml";
            }
            const auto found = by_path_.find(normal_path(path));
            if (found == by_path_.end())
            {
                return std::nullopt;
            }
            return found->second;
        }

        void find_parent(std::size_t i)
        {
            const ParentReference& reference = *results_[i].model.parent;
            const PomCoordinate&   wanted    = reference.coordinate;
            const std::string      key       = key_of(wanted);

            if (const auto at_path = at_relative_path(i))
            {
                const PomCoordinate found =
                    inherited_coordinate(results_[*at_path].model);
                if (*at_path != i && key_of(found) == key)
                {
                    take_parent(i, *at_path);
                    return;
                }
                std::string message = fmt::format(
                    "parent {}: {} leads to {}, which is {}; looking for the "
                    "parent by groupId:artifactId instead",
                    wanted.to_string(),
                    reference.relative_path ? "relativePath"
                                            : "the default relativePath "
                                              "../pom.xml",
                    file(*at_path), found.to_string());
                if (reference.relative_path)
                {
                    warn(i, std::move(message));
                } else
                {
                    // usual when ../pom.xml only lists the modules and the
                    // parent is an outside one such as a Spring Boot parent
                    spdlog::debug("{}: {}", file(i), message);
                }
            }

            std::vector< std::size_t > candidates;
            if (const auto found = by_key_.find(key); found != by_key_.end())
            {
                for (const std::size_t j : found->second)
                {
                    if (j != i)
                    {
                        candidates.push_back(j);
                    }
                }
            }
            if (candidates.empty())
            {
                parent_[i]   = std::nullopt;
                external_[i] = true;
                ++summary_.external_parents;
                spdlog::info("{}: parent {} is not among the poms read; "
                             "properties it defines are unknown here",
                             file(i), wanted.to_string());
                return;
            }
            if (candidates.size() > 1)
            {
                // the same version first; within it, file order
                std::ranges::stable_partition(
                    candidates,
                    [&](std::size_t j)
                    {
                        return inherited_coordinate(results_[j].model)
                                   .version == wanted.version;
                    });
                std::string all;
                for (const std::size_t j : candidates)
                {
                    all += (all.empty() ? "" : ", ") + file(j);
                }
                warn(i, fmt::format("parent {} matches {} poms ({}); using "
                                    "{}",
                                    wanted.to_string(), candidates.size(), all,
                                    file(candidates.front())));
            }
            take_parent(i, candidates.front());
        }

        void take_parent(std::size_t i, std::size_t j)
        {
            parent_[i] = j;
            ++summary_.local_parents;
            const PomCoordinate& wanted = results_[i].model.parent->coordinate;
            const std::string    version =
                inherited_coordinate(results_[j].model).version;
            if (!wanted.version.empty() && !version.empty() &&
                !has_reference(wanted.version) && !has_reference(version) &&
                wanted.version != version)
            {
                spdlog::info("{}: parent {} is {}, which has version {}; "
                             "using its properties anyway",
                             file(i), wanted.to_string(), file(j), version);
            }
            spdlog::debug("{}: parent is {}", file(i), file(j));
        }

        /* A parent chain that comes back to a pom is cut there, so every
         * chain ends. */
        void break_cycles()
        {
            enum class Mark
            {
                none,
                on_path,
                done
            };
            std::vector< Mark > mark(results_.size(), Mark::none);
            for (std::size_t start = 0; start < results_.size(); ++start)
            {
                std::vector< std::size_t > path;
                std::size_t                j = start;
                while (mark[j] == Mark::none)
                {
                    mark[j] = Mark::on_path;
                    path.push_back(j);
                    if (!parent_[j])
                    {
                        break;
                    }
                    j = *parent_[j];
                }
                if (mark[j] == Mark::on_path && parent_[path.back()] &&
                    *parent_[path.back()] == j)
                {
                    const std::size_t last = path.back();
                    std::string       loop;
                    for (auto it = std::ranges::find(path, j); it != path.end();
                         ++it)
                    {
                        loop += file(*it) + " -> ";
                    }
                    loop += file(j);
                    warn(
                        last,
                        fmt::format(
                            "parent {} leads back to this pom "
                            "({}); the parent is ignored",
                            results_[last].model.parent->coordinate.to_string(),
                            loop));
                    parent_[last] = std::nullopt;
                    --summary_.local_parents;
                }
                for (const std::size_t k : path)
                {
                    mark[k] = Mark::done;
                }
            }
        }

        /* Properties of pom i with what its parents define, a child's
         * value winning. */
        const PropertyMap& effective_properties(std::size_t i)
        {
            std::vector< std::size_t > chain;
            for (std::optional< std::size_t > j = i; j && !effective_[*j];
                 j                              = parent_[*j])
            {
                chain.push_back(*j);
            }
            for (auto it = chain.rbegin(); it != chain.rend(); ++it)
            {
                const auto  parent = parent_[*it];
                PropertyMap merged =
                    parent ? *effective_[*parent] : PropertyMap {};
                for (const auto& [name, value] : results_[*it].model.properties)
                {
                    merged[name] = value;
                }
                effective_[*it] = std::move(merged);
                if (parent && external_[*parent])
                {
                    external_[*it] = true;
                }
            }
            return *effective_[i];
        }

        void expand_pom(std::size_t i)
        {
            PomResult&         result     = results_[i];
            const PropertyMap  builtins   = builtin_properties(result.model);
            const PropertyMap& properties = effective_properties(i);
            const std::string  hint =
                external_[i] ? " (an outside parent may define it)" : "";

            const auto lookup_in =
                [&](const PropertyMap* profile) -> PropertyLookup
            {
                return [&builtins, &properties,
                        profile](std::string_view name) -> const std::string*
                {
                    if (const auto* value = find_in(builtins, name))
                    {
                        return value;
                    }
                    if (profile != nullptr)
                    {
                        if (const auto* value = find_in(*profile, name))
                        {
                            return value;
                        }
                    }
                    return find_in(properties, name);
                };
            };
            const PropertyLookup project_lookup = lookup_in(nullptr);

            const PomCoordinate own = inherited_coordinate(result.model);
            result.project          = {
                expand_properties(own.group_id, project_lookup).text,
                expand_properties(own.artifact_id, project_lookup).text};

            for (PomEntry& entry : result.entries)
            {
                Dependency& dep = entry.dependency;
                if (!has_reference(dep.group_id) &&
                    !has_reference(dep.artifact_id))
                {
                    continue;
                }
                const PropertyMap* profile = nullptr;
                if (!entry.origin.profile.empty())
                {
                    const auto found = result.model.profile_properties.find(
                        entry.origin.profile);
                    if (found != result.model.profile_properties.end())
                    {
                        profile = &found->second;
                    }
                }
                const PropertyLookup lookup  = lookup_in(profile);
                const std::string    written = dep.to_string();
                Expansion group    = expand_properties(dep.group_id, lookup);
                Expansion artifact = expand_properties(dep.artifact_id, lookup);
                dep.group_id       = std::move(group.text);
                dep.artifact_id    = std::move(artifact.text);

                for (auto& name : artifact.undefined)
                {
                    add_once(group.undefined, std::move(name));
                }
                for (auto& cycle : artifact.cycles)
                {
                    add_once(group.cycles, std::move(cycle));
                }
                for (const auto& name : group.undefined)
                {
                    warn(i, fmt::format("{} in {}: property {} is not "
                                        "defined{}; left as written",
                                        written, entry.origin.to_string(), name,
                                        hint));
                }
                for (const auto& cycle : group.cycles)
                {
                    warn(i,
                         fmt::format("{} in {}: properties refer to each "
                                     "other ({}); left as written",
                                     written, entry.origin.to_string(), cycle));
                }
                if (has_reference(dep.group_id) ||
                    has_reference(dep.artifact_id))
                {
                    ++summary_.unexpanded_entries;
                } else
                {
                    ++summary_.expanded_entries;
                    spdlog::debug("{}: {} is {}", file(i), written,
                                  dep.to_string());
                }
            }
        }
};
}  // namespace

Expansion expand_properties(std::string_view text, const PropertyLookup& lookup)
{
    Expansion                  out;
    std::vector< std::string > stack;
    expand_into(text, lookup, stack, out, out.text);
    return out;
}

ResolveSummary resolve_poms(PomResultList& results)
{
    return Resolver(results).run();
}

DependencyList drop_project_modules(DependencyList&      dependencies,
                                    const PomResultList& results)
{
    // the first pom with a coordinate names it in the log
    std::map< Dependency, const fs::path* > modules;
    for (const auto& result : results)
    {
        if (result.status == PomStatus::read &&
            !result.project.artifact_id.empty())
        {
            modules.emplace(result.project, &result.file);
        }
    }

    DependencyList dropped;
    std::erase_if(dependencies,
                  [&](const Dependency& dependency)
                  {
                      const auto found = modules.find(dependency);
                      if (found == modules.end())
                      {
                          return false;
                      }
                      spdlog::info("{} is a module of this project ({}); "
                                   "not in the report",
                                   dependency.to_string(),
                                   to_utf8(*found->second));
                      dropped.push_back(dependency);
                      return true;
                  });
    std::ranges::sort(dropped);
    return dropped;
}
}  // namespace deps_filter
