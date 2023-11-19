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

#include "dep_types.h"
#include "pugixml.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <rapidcsv.h>
#include <unordered_set>
#include <vector>
#include <xlnt/xlnt.hpp>

void print_dependency(const Dependency& dependency)
{
    fmt::memory_buffer out;
    fmt::format_to(out, "{}\n", dependency.to_string());
    fmt::print("{}", out.data());
}

void print_dependencies(const Dep_Vec& dependencies)
{
    fmt::memory_buffer out;
    for (const auto& dep : dependencies)
    {
        fmt::format_to(out, "{}\n", dep.to_string());
    }
    fmt::print("{}", out.data());
}

std::vector< std::string > find_pom_files(const std::string& input_directory)
{
    std::vector< std::string > pom_files;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(input_directory))
    {
        if (entry.is_regular_file() && entry.path().filename() == "pom.xml")
        {
            pom_files.push_back(entry.path().string());
        }
    }

    logger->info("there are {} pom files", pom_files.size());
    return pom_files;
}

Dep_Vec extract_dependencies(const std::string& file_path)
{
    Dep_Vec            dependencies;
    pugi::xml_document doc;

    if (!std::filesystem::exists(file_path))
        return dependencies;

    if (!doc.load_file(file_path.c_str()))
    {
        return dependencies;
    }

    for (pugi::xml_node dependency :
         doc.child("project").child("dependencies").children("dependency"))
    {
        Dependency dep;
        dep.group_id    = dependency.child_value("groupId");
        dep.artifact_id = dependency.child_value("artifactId");
        // dep.version = dependency.child_value("version");
        dependencies.push_back(dep);
    }

    // dependencies.erase(std::unique(dependencies.begin(), dependencies.end(), eq_dependency), dependencies.end());
    // print_dependencies(dependencies);
    return dependencies;
}

std::vector< Dep_Vec > filter_dependencies(
    const Dep_Vec&                    all_dependencies,
    const std::vector< std::string >& deps_list)
{
    Dep_Vec new_deps, allowed_deps;
    std::partition_copy(
        all_dependencies.begin(), all_dependencies.end(),
        std::back_inserter(new_deps), std::back_inserter(allowed_deps),
        [&deps_list](const Dependency& dep)
        {
            return !std::any_of(deps_list.begin(), deps_list.end(),
                                [&dep](const std::string& filter_dep)
                                {
                                    return dep.artifact_id.find(filter_dep) !=
                                           std::string::npos;
                                });
        });
    std::vector< Dep_Vec > result;
    result.emplace_back(new_deps);
    result.emplace_back(allowed_deps);
    logger->info("there are {} new dependencies and {} allowed dependencies",
                 new_deps.size(), allowed_deps.size());
    return result;
}

void export_file(const std::vector< Dep_Vec >& dep_vecs,
                 const std::string&            directory,
                 const std::string&            format = "xlsx")
{
    std::string dest_filename   = directory + "/dependencies." + format;
    Dep_Vec     new_dep_vec     = dep_vecs.at(0);
    Dep_Vec     allowed_dep_vec = dep_vecs.at(1);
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
        SheetData_Vec              new_dep_data, allowed_dep_data;
        std::vector< std::string > banner = {"group_id", "artifact_id"};
        new_dep_data.push_back(banner);
        allowed_dep_data.push_back(banner);

        for (auto& dependency : new_dep_vec)
        {
            std::vector< std::string > rowsData;
            rowsData.push_back(dependency.group_id);
            rowsData.push_back(dependency.artifact_id);
            new_dep_data.push_back(rowsData);
        }

        for (auto& dependency : allowed_dep_vec)
        {
            std::vector< std::string > rowsData;
            rowsData.push_back(dependency.group_id);
            rowsData.push_back(dependency.artifact_id);
            allowed_dep_data.push_back(rowsData);
        }

        xlnt::workbook  wb;
        xlnt::worksheet ws = wb.active_sheet();
        ws.title("未知依赖列表");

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
        ws2.title("当前依赖列表");

        for (int fOut = 0; fOut < allowed_dep_data.size(); fOut++)
        {
            for (int fIn = 0; fIn < allowed_dep_data.at(fOut).size(); fIn++)
            {
                ws2.cell(xlnt::cell_reference(fIn + 1, fOut + 1))
                    .value(allowed_dep_data.at(fOut).at(fIn));
            }
        }
        // for (size_t i = 0; i < dependencies.size(); ++i) {
        //     ws.cell(xlnt::cell_reference(i + 1,
        //     1)).value(dependencies[i].group_id); ws.cell(xlnt::cell_reference(i +
        //     1, 2)).value(dependencies[i].artifact_id);
        //     // ws.cell(i + 1, 3, dependencies[i].version);
        // }
        wb.save(dest_filename);
    } else
    {
        throw std::invalid_argument("Unsupported file format");
    }
}
