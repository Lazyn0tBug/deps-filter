/*
 * =====================================================================================
 *
 *       Filename:  dependency.h
 *
 *    Description:  Reading dependencies from pom files and filtering them.
 *
 *        Version:  1.0
 *        Created:  2023/11/19 10:53:08
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef DEPENDENCY_INC
#define DEPENDENCY_INC

#include "dep_types.h"
#include "utils.h"

#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>
#include <pugixml.hpp>

#ifdef DEPS_FILTER_WITH_FOLLY
#    include <folly/executors/CPUThreadPoolExecutor.h>
#    include <folly/futures/Future.h>
#endif

#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

/* Maven's implicit groupId for a <plugin> that does not name one. */
inline constexpr std::string_view default_plugin_group_id =
    "org.apache.maven.plugins";

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_dependency_from_node
 *  Description:  read groupId/artifactId of a <dependency> or <plugin> node.
 *                Values are trimmed but keep their case.
 * =====================================================================================
 */
inline Dependency extract_dependency_from_node(
    pugi::xml_node node, std::string_view default_group_id = {})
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
inline void collect_nodes(pugi::xml_node container, const char* child,
                          std::string_view             default_group_id,
                          const std::filesystem::path& file,
                          std::string_view section, Deps_Vec& out)
{
    for (pugi::xml_node node : container.children(child))
    {
        Dependency dep = extract_dependency_from_node(node, default_group_id);
        if (dep.artifact_id.empty())
        {
            logger->warn("{}: <{}> in {} without artifactId at offset {}, "
                         "skipped",
                         to_utf8(file), child, section, node.offset_debug());
            continue;
        }
        if (dep.group_id.empty())
        {
            logger->warn("{}: {} in {} has no groupId", to_utf8(file),
                         dep.artifact_id, section);
        }
        out.push_back(std::move(dep));
    }
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_dependencies_from_file
 *  Description:  read one pom file. Never throws; a file that cannot be read
 *                is returned with its error set.
 * =====================================================================================
 */
inline FileResult extract_dependencies_from_file(
    const std::filesystem::path& file) noexcept
{
    FileResult result {file, {}, {}};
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
        collect_nodes(project.child("dependencies"), "dependency", {}, file,
                      "dependencies", result.dependencies);
        collect_nodes(
            project.child("dependencyManagement").child("dependencies"),
            "dependency", {}, file, "dependencyManagement",
            result.dependencies);
        collect_nodes(build.child("plugins"), "plugin", default_plugin_group_id,
                      file, "build/plugins", result.dependencies);
        collect_nodes(build.child("pluginManagement").child("plugins"),
                      "plugin", default_plugin_group_id, file,
                      "build/pluginManagement", result.dependencies);

        logger->debug("{}: {} dependencies", to_utf8(file),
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

/*
 * All backends below fill one FileResult per input file, at the file's own
 * index. Workers never share a container and never lock: the slots are
 * disjoint, and the joins below happen-before the results are read. The
 * output is therefore identical, in content and order, to `sequential`.
 */

inline FileResults_Vec extract_all_sequential(const Files_Vec& pom_files)
{
    FileResults_Vec results;
    results.reserve(pom_files.size());
    for (const auto& file : pom_files)
    {
        results.push_back(extract_dependencies_from_file(file));
    }
    return results;
}

inline FileResults_Vec extract_all_by_boost_thread_pool(
    const Files_Vec& pom_files, std::size_t jobs)
{
    FileResults_Vec          results(pom_files.size());
    boost::asio::thread_pool pool(jobs);
    for (std::size_t i = 0; i < pom_files.size(); ++i)
    {
        boost::asio::post(pool,
                          [&results, &pom_files, i]
                          {
                              results[i] =
                                  extract_dependencies_from_file(pom_files[i]);
                          });
    }
    pool.join();
    return results;
}

#ifdef DEPS_FILTER_WITH_FOLLY
inline FileResults_Vec extract_all_by_folly_thread_pool(
    const Files_Vec& pom_files, std::size_t jobs)
{
    FileResults_Vec              results(pom_files.size());
    folly::CPUThreadPoolExecutor pool(jobs);
    for (std::size_t i = 0; i < pom_files.size(); ++i)
    {
        pool.add(
            [&results, &pom_files, i]
            {
                results[i] = extract_dependencies_from_file(pom_files[i]);
            });
    }
    pool.join();
    return results;
}

inline FileResults_Vec extract_all_by_folly_future(const Files_Vec& pom_files,
                                                   std::size_t      jobs)
{
    folly::CPUThreadPoolExecutor                   pool(jobs);
    std::vector< folly::SemiFuture< FileResult > > futures;
    futures.reserve(pom_files.size());
    for (const auto& file : pom_files)
    {
        futures.push_back(folly::via(&pool,
                                     [file]
                                     {
                                         return extract_dependencies_from_file(
                                             file);
                                     })
                              .semi());
    }

    // collectAll keeps every Try: one failed file never drops the others
    std::vector< folly::Try< FileResult > > tries =
        folly::collectAll(std::move(futures)).get();

    FileResults_Vec results;
    results.reserve(tries.size());
    for (std::size_t i = 0; i < tries.size(); ++i)
    {
        if (tries[i].hasValue())
        {
            results.push_back(std::move(tries[i]).value());
        } else
        {
            results.push_back(
                FileResult {pom_files[i],
                            {},
                            tries[i].exception().what().toStdString()});
        }
    }
    return results;
}
#endif

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_all_dependencies
 *  Description:  read every pom file with the chosen backend; one result per
 *                file, in the order of pom_files.
 * =====================================================================================
 */
inline FileResults_Vec extract_all_dependencies(const Files_Vec& pom_files,
                                                ConcurrencyMode  mode,
                                                std::size_t      jobs)
{
    logger->info("reading {} pom files with {} ({} jobs)", pom_files.size(),
                 to_string(mode), jobs);
    switch (mode)
    {
        case ConcurrencyMode::sequential:
            return extract_all_sequential(pom_files);
        case ConcurrencyMode::boost_thread_pool:
            return extract_all_by_boost_thread_pool(pom_files, jobs);
#ifdef DEPS_FILTER_WITH_FOLLY
        case ConcurrencyMode::folly_thread_pool:
            return extract_all_by_folly_thread_pool(pom_files, jobs);
        case ConcurrencyMode::folly_future:
            return extract_all_by_folly_future(pom_files, jobs);
#endif
    }
    throw std::logic_error("unhandled concurrency mode");
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  filter_dependencies
 *  Description:  split into dependencies no rule covers (new) and those a
 *                rule covers (confirmed).
 * =====================================================================================
 */
inline FilteredDependencies filter_dependencies(
    const Deps_Vec& all_dependencies, const Filters_Vec& filter_rules)
{
    FilteredDependencies result;
    std::ranges::partition_copy(
        all_dependencies, std::back_inserter(result.new_deps),
        std::back_inserter(result.confirmed_deps),
        [&filter_rules](const Dependency& dep)
        {
            return !std::ranges::any_of(filter_rules,
                                        [&dep](const std::string& rule)
                                        {
                                            return compare_artifact(
                                                dep.artifact_id, rule);
                                        });
        });
    logger->info("{} new dependencies, {} confirmed by filter rules",
                 result.new_deps.size(), result.confirmed_deps.size());
    return result;
}

#endif /* ----- #ifndef DEPENDENCY_INC  ----- */
