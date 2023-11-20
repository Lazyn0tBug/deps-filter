/*
 * =====================================================================================
 *
 *       Filename:  main.cpp
 *
 *    Description:
 *
 *        Version:  1.0
 *        Created:  2023/11/18 20:39:25
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#include "dep_types.h"
#include "dependency.h"
#include "pugixml.hpp"
// #include "quill/Quill.h"
#include "utils.h"

#include <boost/program_options.hpp>
#include <rapidcsv.h>
#include <xlnt/xlnt.hpp>

// static quill::Handler handler;

int main(int argc, char* argv[])
{
    namespace po             = boost::program_options;
    namespace fs             = std::filesystem;
    std::string current_path = fs::current_path().generic_string();

    // 使用当前路径为input_directory的默认参数，

    // 使用csv为output_format的默认参数，

    // 使用当前路径下的filtered.xlsx为filter_file的默认参数

    int                     opt;
    po::options_description desc("Allowed options");
    desc.add_options()("help", "produce help message")(
        "input_directory",
        po::value< std::string >()->default_value(current_path),
        "set input directory")(
        "output_format", po::value< std::string >()->default_value("xlsx"),
        "set output format")(
        "filter_file", po::value< std::string >()->default_value(current_path),
        "set filter file");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help"))
    {
        std::cout << desc << std::endl;
        return 1;
    }

    std::string input_directory = vm["input_directory"].as< std::string >();
    std::string output_format   = vm["output_format"].as< std::string >();
    std::string filter_file     = vm["filter_file"].as< std::string >();

    std::vector< std::string > pom_files = find_pom_files(input_directory);
    Dep_Vec                    all_dependencies;
    for (const auto& file : pom_files)
    {
        Dep_Vec extracted_deps = extract_dependencies(file);
        std::copy(extracted_deps.begin(), extracted_deps.end(),
                  std::back_inserter(all_dependencies));
        logger->debug("insert {} items from pom file to dependencies",
                      extracted_deps.size());
    }

    logger->info("there are {} dependencies", all_dependencies.size());

    std::sort(all_dependencies.begin(), all_dependencies.end());
    all_dependencies.erase(
        std::unique(all_dependencies.begin(), all_dependencies.end()),
        all_dependencies.end());

    logger->info("there are {} dependencies after unique",
                 all_dependencies.size());

    // Add your blacklist items here
    Filter_Vec                    filter_list_vec = import_filter();
    std::pair< Dep_Vec, Dep_Vec > filtered_dependencies_vec =
        filter_dependencies(all_dependencies, filter_list_vec);
    // LOG_INFO(logger, "print filtered dependencies");
    std::cout << std::endl;
    // print_dependencies(filtered_dependencies_vec.at(0));
    export_file(filtered_dependencies_vec, input_directory, "xlsx");

    return 0;
}
