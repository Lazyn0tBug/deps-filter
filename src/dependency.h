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
#include "utils.h"

#include <exception>

void print_dependency(const Dependency& dependency)
{
    std::cout << std::format("{}\n", dependency.to_string());
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  print_dependencies
 *  Description: print the std::vector<dependency>
 * =====================================================================================
 */
void print_dependencies(const Dep_Vec& dependencies)
{
    std::string dep_buf;
    std::ranges::for_each(dependencies,
                          [&dep_buf](const auto& dep)
                          {
                              std::format_to(std::back_inserter(dep_buf), "{},",
                                             dep.to_string());
                          });
    // std::ranges::copy(dependencies | std::views::transform(
    //                                      [](const auto& dep)
    //                                      {
    //                                          return dep.to_string();
    //                                      }),
    //                   std::back_inserter(dep_buf));
    dep_buf.pop_back();
    std::cout << dep_buf << std::endl;
}

std::vector< std::string > find_pom_files(const std::string& input_directory)
{
    std::vector< std::string > pom_files;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(input_directory))
    {
        logger->debug("file name is {}, extension is {}",
                      entry.path().filename().generic_string(),
                      entry.path().extension().generic_string());
        if (entry.is_regular_file() && entry.path().extension() == ".xml" &&
            entry.path().filename().generic_string().find("pom") !=
                std::string::npos)
        {
            pom_files.push_back(entry.path().string());
        }
    }

    logger->info("there are {} pom files", pom_files.size());
    return pom_files;
}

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
Dep_Vec extract_dependencies_from_file(const std::string& file_path)
{
    Dep_Vec            dependencies;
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
 *         Name:  extract_all_dependencies
 *  Description:  
 * =====================================================================================
 */

Dep_Vec extract_all_dependencies(const std::vector< std::string >& pom_files)
{
    std::vector< folly::SemiFuture< Dep_Vec > > futures;
    folly::CPUThreadPoolExecutor                thread_pool(4);

    std::mutex mutex;
    Dep_Vec    all_dependencies;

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
            [&](std::vector< folly::Try< Dep_Vec > >&& try_dependencies)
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
 *         Name:  filter_dependencies
 *  Description:  
 * =====================================================================================
 */
std::pair< Dep_Vec, Dep_Vec > filter_dependencies(
    const Dep_Vec&                    all_dependencies,
    const std::vector< std::string >& filter_list_vec)
{
    Dep_Vec new_deps, confirmed_deps;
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

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  export_xlsx_file
 *  Description:  
 * =====================================================================================
 */
void export_xlsx_file(const std::pair< Dep_Vec, Dep_Vec >& dep_vecs,
                      const std::string&                   directory,
                      const std::string&                   dest_filename)
{
    Dep_Vec new_dep_vec       = dep_vecs.first;
    Dep_Vec confirmed_dep_vec = dep_vecs.second;

    SheetData_Vec              new_dep_data, confirmed_dep_data;
    std::vector< std::string > new_banner = {"group_id", "artifact_id",
                                             "符合性说明", "检查结果"};

    std::vector< std::string > confirmed_banner = {"group_id", "artifact_id"};
    new_dep_data.push_back(new_banner);
    confirmed_dep_data.push_back(confirmed_banner);

    for (auto& new_dep : new_dep_vec)
    {
        std::vector< std::string > rowsData;
        rowsData.push_back(new_dep.group_id);
        rowsData.push_back(new_dep.artifact_id);
        new_dep_data.push_back(rowsData);
    }

    for (auto& comfirmed_dep : confirmed_dep_vec)
    {
        std::vector< std::string > rowsData;
        rowsData.push_back(comfirmed_dep.group_id);
        rowsData.push_back(comfirmed_dep.artifact_id);
        confirmed_dep_data.push_back(rowsData);
    }

    xlnt::workbook  wb;
    xlnt::worksheet ws = wb.active_sheet();
    ws.title("未知依赖列表说明");


    for (int fOut = 0; fOut < new_dep_data.size(); fOut++)
    {
        for (int fIn = 0; fIn < new_dep_data.at(fOut).size(); fIn++)
        {
            ws.cell(xlnt::cell_reference(fIn + 1, fOut + 1))
                .value(new_dep_data.at(fOut).at(fIn));
        }
    }

    wb.create_sheet();
    xlnt::worksheet ws2 = wb.sheet_by_id(2);
    ws2.title("已确认依赖列表");


    for (int fOut = 0; fOut < confirmed_dep_data.size(); fOut++)
    {
        for (int fIn = 0; fIn < confirmed_dep_data.at(fOut).size(); fIn++)
        {
            ws2.cell(xlnt::cell_reference(fIn + 1, fOut + 1))
                .value(confirmed_dep_data.at(fOut).at(fIn));
        }
    }
    // for (size_t i = 0; i < dependencies.size(); ++i) {
    //     ws.cell(xlnt::cell_reference(i + 1,
    //     1)).value(dependencies[i].group_id); ws.cell(xlnt::cell_reference(i +
    //     1, 2)).value(dependencies[i].artifact_id);
    //     // ws.cell(i + 1, 3, dependencies[i].version);
    // }
    wb.save(dest_filename);
    logger->info("export file {}", dest_filename);
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  export_file
 *  Description: export dependencies to files: xlsx, csv, or others 
 * =====================================================================================
 */
void export_file(const std::pair< Dep_Vec, Dep_Vec >& dep_vecs,
                 const std::string&                   directory,
                 const std::string&                   format = "xlsx")
{
    char        separator    = std::filesystem::path::preferred_separator;
    std::string project_name = directory;
    std::erase(project_name, separator);
    std::string dest_filename =
        directory + "/统一技术栈使用情况说明-"+ project_name + "." +             format;
 


    logger->info("export dependencies {1} to {0}",
                 std::filesystem::current_path().generic_string() + separator +
                     project_name,
                 dest_filename);
    XLOGF(INFO, "export dependencies {1} to {0}",
          std::filesystem::current_path().generic_string() + separator +
              project_name,
          dest_filename);

    if (format == "csv")
    {
        std::cout << "csv export is not finished. \n Please wait." << std::endl;
        // rapidcsv::Document doc(dest_filename, rapidcsv::LabelParams(-1, -1));
        // for (size_t i = 0; i < dependencies.size(); ++i) {
        //   doc.SetRow<std::string>(
        //     { dependencies[i].group_id, dependencies[i].artifact_id }, i);
        // }
    } else if (format == "xlsx")
    {
        export_xlsx_file(dep_vecs, directory, dest_filename);
    } else
    {
        logger->error("Unsupported file format");
        throw std::invalid_argument("Unsupported file format");
    }
}

#endif /* ----- #ifndef DEPENDENCY_INC  ----- */
