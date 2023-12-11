/*
 * =====================================================================================
 *
 *       Filename:  file_utils.h
 *
 *    Description:  
 *
 *        Version:  1.0
 *        Created:  2023/12/12 0:10:48
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef  FILE_UTILS_INC
#define  FILE_UTILS_INC

#include "dep_types.h"
#include "utils.h"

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

std::vector< std::string > import_filter()
{
    std::vector< std::string > result;
    std::ifstream              fin("filter.ini");
    if (fin)
    {
        std::string line;
        while (std::getline(fin, line))
        {
            // 过滤掉空行和注释行

            if (line.empty() || line[0] == '#')
            {
                continue;
            }
            result.push_back(to_lower(line));
        }
    }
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
        directory + "/统一技术栈使用情况说明-"+ project_name + "." +              format;
 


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

#endif   /* ----- #ifndef FILE_UTILS_INC  ----- */
