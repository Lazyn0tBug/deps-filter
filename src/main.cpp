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
#include "file_utils.h"
#include "utils.h"

// Configure folly to enable INFO+ messages, and everything else to
// enable WARNING+.
//
// Set the default log handler to log asynchronously by default
// (except log messages with level WARNING and above synchronously)

FOLLY_INIT_LOGGING_CONFIG(
    ".=WARNING,folly=INFO; default:async=true,sync_level=WARNING");
std::shared_ptr< spdlog::async_logger > logger;

int main(int argc, char* argv[])
{
    namespace po             = boost::program_options;
    namespace fs             = std::filesystem;
    std::string current_path = fs::current_path().generic_string();
    XLOGF(WARN, "error messages before initLogging() will be logged to stderr");

    init_logger();
    // 使用当前路径为include的默认参数，
    // 使用csv为format的默认参数，
    // 使用当前路径下的filtered.xlsx为output的默认参数
    std::string default_mode(magic_enum::enum_name(CurrencyMode::folly_future));

    int                     opt;
    po::options_description desc("Allowed options");
    desc.add_options()
        ("help", "produce help message")
        ("include", po::value< std::string >()->default_value(current_path), "set input directory")
        ("format", po::value< std::string >()->default_value("xlsx"), "set output format")
        ("output", po::value< std::string >()->default_value(current_path), "set filter file")
        ("mode", po::value< std::string >()->default_value(default_mode), "set async mode");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help"))
    {
        std::cout << desc << std::endl;
        return 1;
    }

    std::string include = vm["include"].as< std::string >();
    std::string format  = vm["format"].as< std::string >();
    std::string output  = vm["output"].as< std::string >();
    auto        mode    = magic_enum::enum_cast< CurrencyMode >(
        vm["mode"].as< std::string >(), magic_enum::case_insensitive).value_or(CurrencyMode::folly_future);

    // collect all pom files
    Files_Vec pom_files = find_pom_files(include);
    // extract all dependencies from pom files
    Deps_Vec all_dependencies = extract_all_dependencies(pom_files, mode);

    // Add your blacklist items here
    Filters_Vec filter_list_vec = import_filter();
    // filter dependencies, partition_copy to two dependencies: new_deps and confirmed_deps
    std::pair< Deps_Vec, Deps_Vec > filtered_dependencies_vec =
        filter_dependencies(all_dependencies, filter_list_vec);

    std::cout << std::endl;
    // logger->info("exporting files");
    // print_dependencies(filtered_dependencies_vec.at(0));
    export_file(filtered_dependencies_vec, include, "xlsx");

    return 0;
}
