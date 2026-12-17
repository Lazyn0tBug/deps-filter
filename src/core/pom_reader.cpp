#include "core/pom_reader.h"

#include "core/text.h"

#include <algorithm>
#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>
#include <exception>
#include <pugixml.hpp>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string>
#include <string_view>

#ifdef DEPS_FILTER_WITH_FOLLY
#    include <folly/executors/CPUThreadPoolExecutor.h>
#    include <folly/futures/Future.h>
#endif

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

/*
 * All backends below fill one PomResult per input file, at the file's own
 * index. Workers never share a container and never lock: the slots are
 * disjoint, and the joins below happen-before the results are read. The
 * output is therefore identical, in content and order, to `sequential`.
 */

PomResultList read_sequential(const PathList& files)
{
    PomResultList results;
    results.reserve(files.size());
    for (const auto& file : files)
    {
        results.push_back(read_pom_file(file));
    }
    return results;
}

PomResultList read_with_boost_thread_pool(const PathList& files,
                                          std::size_t     jobs)
{
    PomResultList            results(files.size());
    boost::asio::thread_pool pool(jobs);
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        boost::asio::post(pool,
                          [&results, &files, i]
                          {
                              results[i] = read_pom_file(files[i]);
                          });
    }
    pool.join();
    return results;
}

#ifdef DEPS_FILTER_WITH_FOLLY
PomResultList read_with_folly_thread_pool(const PathList& files,
                                          std::size_t     jobs)
{
    PomResultList                results(files.size());
    folly::CPUThreadPoolExecutor pool(jobs);
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        pool.add(
            [&results, &files, i]
            {
                results[i] = read_pom_file(files[i]);
            });
    }
    pool.join();
    return results;
}

PomResultList read_with_folly_future(const PathList& files, std::size_t jobs)
{
    folly::CPUThreadPoolExecutor                  pool(jobs);
    std::vector< folly::SemiFuture< PomResult > > futures;
    futures.reserve(files.size());
    for (const auto& file : files)
    {
        futures.push_back(folly::via(&pool,
                                     [file]
                                     {
                                         return read_pom_file(file);
                                     })
                              .semi());
    }

    // collectAll keeps every Try: one failed file never drops the others
    std::vector< folly::Try< PomResult > > tries =
        folly::collectAll(std::move(futures)).get();

    PomResultList results;
    results.reserve(tries.size());
    for (std::size_t i = 0; i < tries.size(); ++i)
    {
        if (tries[i].hasValue())
        {
            results.push_back(std::move(tries[i]).value());
        } else
        {
            results.push_back(
                PomResult {files[i],
                           {},
                           tries[i].exception().what().toStdString()});
        }
    }
    return results;
}
#endif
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
    switch (mode)
    {
        case ConcurrencyMode::sequential:
            return read_sequential(files);
        case ConcurrencyMode::boost_thread_pool:
            return read_with_boost_thread_pool(files, jobs);
#ifdef DEPS_FILTER_WITH_FOLLY
        case ConcurrencyMode::folly_thread_pool:
            return read_with_folly_thread_pool(files, jobs);
        case ConcurrencyMode::folly_future:
            return read_with_folly_future(files, jobs);
#endif
    }
    throw std::logic_error("unhandled concurrency mode");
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
