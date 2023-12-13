/*
 * =====================================================================================
 *
 *       Filename:  dependency.h
 *
 *    Description:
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
#include "file_utils.h"
#include "utils.h"

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_dependencies_from_node
 *  Description:  extract dependencies from file from xml node
 * =====================================================================================
 */
Dependency extract_dependencies_from_node(pugi::xml_node dependency)
{
    Dependency dep;
    dep.group_id    = to_lower(dependency.child_value("groupId"));
    dep.artifact_id = to_lower(dependency.child_value("artifactId"));
    return dep;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_dependencies_from_file
 *  Description:  extract dependencies from pom file
 * =====================================================================================
 */
Deps_Vec extract_dependencies_from_file(const std::string& file_path)
{
    Deps_Vec           dependencies;
    pugi::xml_document doc;

    if (!std::filesystem::exists(file_path))
    {
        logger->error("file {} is not exists.", file_path);
        return dependencies;
    }

    auto result = doc.load_file(file_path.c_str());
    if (!result)
    {
        logger->error("file {} load result is {}.", file_path,
                      result.description());
        return dependencies;
    }

    auto root_node = doc.child("project");
    logger->debug("extract dependencies from {}", file_path);

    for (pugi::xml_node dependency :
         root_node.child("dependencies").children("dependency"))
    {
        // dep.version = dependency.child_value("version");
        dependencies.push_back(extract_dependencies_from_node(dependency));
    }
    logger->debug("extract {} dependencies", dependencies.size());

    for (pugi::xml_node dependency : root_node.child("dependencyManagement")
                                         .child("dependencies")
                                         .children("dependency"))
    {
        dependencies.push_back(extract_dependencies_from_node(dependency));
    }
    logger->debug("extract {} dependencies", dependencies.size());

    for (pugi::xml_node dependency :
         root_node.child("build").child("plugins").children("plugin"))
    {
        dependencies.push_back(extract_dependencies_from_node(dependency));
    }
    logger->debug("extract {} dependencies", dependencies.size());

    for (pugi::xml_node dependency : root_node.child("build")
                                         .child("pluginManagement")
                                         .child("plugins")
                                         .children("plugin"))
    {
        dependencies.push_back(extract_dependencies_from_node(dependency));
    }
    logger->info("extract {} dependencies from {}", dependencies.size(),
                 file_path);

    // dependencies.erase(std::unique(dependencies.begin(), dependencies.end(), eq_dependency), dependencies.end());
    // print_dependencies(dependencies);
    return dependencies;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_all_dependencies_by_pool
 *  Description:  
 * =====================================================================================
 */
Deps_Vec extract_all_dependencies_by_folly_pool(const Files_Vec& pom_files)
{
    // boost::asio::thread_pool pool(4);
    folly::CPUThreadPoolExecutor thread_pool(4);

    std::mutex               mutex;
    std::condition_variable  cv;
    std::queue< Dependency > dependencies;
    Deps_Vec                 all_dependencies;

    for (const auto& file : pom_files)
    {
        thread_pool.add(
            [&]
            {
                Deps_Vec dependencies = extract_dependencies_from_file(file);
                {
                    std::lock_guard< std::mutex > lock(mutex);
                    all_dependencies =
                        combine_vec(dependencies, all_dependencies);
                    logger->debug("insert {} items from {} to dependencies",
                                  dependencies.size(), file);
                    cv.notify_one();
                }
            });
        // boost::asio::post(
        //     pool,
    }

    thread_pool.join();

    logger->info("there are {} dependencies after unique",
                 all_dependencies.size());
    return all_dependencies;
} /* -----  end of function extract_all_dependencies_by_folly_pool  ----- */

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_all_dependencies_by_future
 *  Description:  
 * =====================================================================================
 */
Deps_Vec extract_all_dependencies_by_future(const Files_Vec& pom_files)
{
    std::vector< folly::SemiFuture< Deps_Vec > > futures;
    folly::CPUThreadPoolExecutor                 thread_pool(4);

    std::mutex mutex;
    Deps_Vec   all_dependencies;

    for (const auto& file : pom_files)
    {
        futures.emplace_back(folly::makeSemiFuture()
                                 .via(&thread_pool)
                                 .then(
                                     [&file](auto)
                                     {
                                         return extract_dependencies_from_file(
                                             file);
                                     }));
    }

    folly::collectAll(futures)
        .via(&thread_pool)
        .thenValue(
            [&](std::vector< folly::Try< Deps_Vec > >&& try_dependencies)
            {
                for (auto dependencies : try_dependencies)
                {
                    std::lock_guard< std::mutex > lock(mutex);
                    all_dependencies =
                        combine_vec(dependencies.value(), all_dependencies);
                }
            })
        .thenError(folly::tag_t< std::exception > {},
                   [&](const std::exception& e)
                   {
                       logger->error("Error is {}", e.what());
                   })
        .wait();

    logger->info("there are {} dependencies after unique",
                 all_dependencies.size());
    return all_dependencies;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_all_dependencies_by_thread_pool
 *  Description:  
 * =====================================================================================
 */
Deps_Vec extract_all_dependencies_by_thread_pool(const Files_Vec& pom_files)
{
    boost::asio::thread_pool pool(4);

    std::mutex               mutex;
    std::condition_variable  cv;
    std::queue< Dependency > dependencies;
    Deps_Vec                 all_dependencies;

    for (const auto& file : pom_files)
    {
        boost::asio::post(
            pool,
            [&]()
            {
                Deps_Vec dependencies = extract_dependencies_from_file(file);
                {
                    std::lock_guard< std::mutex > lock(mutex);
                    all_dependencies =
                        combine_vec(dependencies, all_dependencies);
                    logger->debug("insert {} items from {} to dependencies",
                                  dependencies.size(), file);
                    cv.notify_one();
                }
            });
    }

    pool.join();

    logger->info("there are {} dependencies after unique",
                 all_dependencies.size());
    return all_dependencies;
} /* -----  end of function extract_all_dependencies_by_thread_pool  ----- */

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_all_dependencies
 *  Description:  extract all dependencies from files using difference mode
 * =====================================================================================
 */
Deps_Vec extract_all_dependencies(const Files_Vec& pom_files,
                                  CurrencyMode     currency_mode)
{
    Deps_Vec all_dependencies;
    switch (currency_mode)
    {
        case CurrencyMode::folly_future:
            all_dependencies = extract_all_dependencies_by_future(pom_files);
            break;

        case CurrencyMode::folly_thread_pool:
            all_dependencies =
                extract_all_dependencies_by_folly_pool(pom_files);
            break;

        case CurrencyMode::boost_thread_pool:
            all_dependencies =
                extract_all_dependencies_by_thread_pool(pom_files);
            break;

        default:
            all_dependencies = extract_all_dependencies_by_future(pom_files);
            break;
    } /* -----  end switch  ----- */
    return all_dependencies;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  filter_dependencies
 *  Description:  
 * =====================================================================================
 */
std::pair< Deps_Vec, Deps_Vec > filter_dependencies(
    const Deps_Vec& all_dependencies, const Filters_Vec& filter_list_vec)
{
    Deps_Vec new_deps, confirmed_deps;
    // std::partition_copy(
    //     all_dependencies.begin(), all_dependencies.end(),
    std::ranges::partition_copy(
        all_dependencies, std::back_inserter(new_deps),
        std::back_inserter(confirmed_deps),
        [&filter_list_vec](const Dependency& dep)
        {
            // eg: dep is spring-boot-xxx ,filter_list is spring-admin-yi
            return !std::ranges::any_of(
                filter_list_vec,
                [&dep](const std::string& filter_dep_str)
                {
                    return compare_artifact(dep.artifact_id, filter_dep_str);
                });
        });
    auto result = std::make_pair(new_deps, confirmed_deps);
    logger->info("there are {} new dependencies and {} allowed dependencies",
                 new_deps.size(), confirmed_deps.size());
    return result;
}

#endif /* ----- #ifndef DEPENDENCY_INC  ----- */
