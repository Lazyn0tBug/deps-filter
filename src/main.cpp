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

#include <rapidcsv.h>
#include <xlnt/xlnt.hpp>
#include "pugixml.hpp"
#include <spdlog/spdlog.h>
#include "quill/Quill.h"
#include <boost/program_options.hpp>
#include "utils.h"

std::vector<std::string> find_pom_files(const std::string& input_directory) {
    std::vector<std::string> pom_files;
    for (const auto& entry : std::filesystem::directory_iterator(input_directory)) {
        if (entry.path().filename() == "pom.xml") {
            pom_files.push_back(entry.path().string());
        }
    }
    return pom_files;
}

std::vector<Dependency> extract_dependencies(const std::string& file_path) {
    std::vector<Dependency> dependencies;
    pugi::xml_document doc;
    if (doc.load_file(file_path.c_str())) {
        for (pugi::xml_node dependency : doc.child("project").child("dependencies").children("dependency")) {
            Dependency dep;
            dep.group_id = dependency.child_value("groupId");
            dep.artifact_id = dependency.child_value("artifactId");
            // dep.version = dependency.child_value("version");
            dependencies.push_back(dep);
        }
    }
    return dependencies;
}


// std::unordered_set<std::tuple<std::string, std::string, std::string>> read_filter_list(const std::string& file_path) {
//     std::unordered_set<std::tuple<std::string, std::string, std::string>> filter_set;
//     xlnt::workbook wb;
//     wb.load(file_path);
//     auto ws = wb.active_sheet();

//     for (auto row : ws.rows(false)) {
//         std::string group_id = row[0].to_string();
//         std::string artifact_id = row[1].to_string();
//         std::string version = row[2].to_string();
//         filter_set.insert(std::make_tuple(group_id, artifact_id, version));
//     }

//     return filter_set;
// }

std::vector<Dependency> filter_dependencies(const std::vector<Dependency>& all_dependencies, const std::unordered_set<std::string>& deps_list) {
  std::vector<Dependency> result;
  for (const Dependency& dep : all_dependencies) {
    if (deps_list.find(dep.artifact_id) == deps_list.end()) {
      result.push_back(dep);
    }
  }
  return result;
}

void export_file(const std::vector<Dependency>& dependencies, const std::string& directory, const std::string& format) {
    if (format == "csv") {
        // rapidcsv::Document doc(directory + "/dependencies.csv", rapidcsv::LabelParams(-1, -1));
        // for (size_t i = 0; i < dependencies.size(); ++i) {
        //     doc.SetRow<std::string>({dependencies[i].group_id, dependencies[i].artifact_id}, i);
        // }
    } else if (format == "xlsx") {
        xlnt::workbook wb;
        xlnt::worksheet ws = wb.active_sheet();
        for (size_t i = 0; i < dependencies.size(); ++i) {
            ws.cell(xlnt::cell_reference(i + 1, 1)).value(dependencies[i].group_id);
            ws.cell(xlnt::cell_reference(i + 1, 2)).value(dependencies[i].artifact_id);
            // ws.cell(i + 1, 3, dependencies[i].version);
        }
        wb.save(directory + "/dependencies.xlsx");
    } else {
        throw std::invalid_argument("Unsupported file format");
    }
}

int main(int argc, char* argv[]) {
    namespace po = boost::program_options;
    namespace fs = std::filesystem;
    std::string current_path = fs::current_path().generic_string();

    // 使用当前路径为input_directory的默认参数，
    // 使用csv为output_format的默认参数，
    // 使用当前路径下的filtered.xlsx为filter_file的默认参数
    int opt;
    po::options_description desc("Allowed options");
    desc.add_options()
        ("help", "produce help message")
        ("input_directory", po::value<std::string>()->default_value(current_path), "set input directory")
        ("output_format", po::value<std::string>()->default_value("xlsx"), "set output format")
        ("filter_file", po::value<std::string>()->default_value(current_path), "set filter file");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help")) {
        std::cout << desc << std::endl;
        return 1;
    }

    std::string input_directory = vm["input_directory"].as<std::string>();
    std::string output_format = vm["output_format"].as<std::string>();
    std::string filter_file = vm["filter_file"].as<std::string>();

    std::vector<std::string> pom_files = find_pom_files(input_directory);
    std::vector<Dependency> all_dependencies;
    for (const auto& file : pom_files) {
        std::vector<Dependency> extracted_deps = extract_dependencies(file);
        all_dependencies.insert(all_dependencies.end(), extracted_deps.begin(), extracted_deps.end());
    }
    print_dependencies(all_dependencies);
    std::unordered_set<std::string> filter_list = import_filter(); // Add your blacklist items here
    std::vector<Dependency> filtered_dependencies = filter_dependencies(all_dependencies, filter_list);
    print_dependencies(filtered_dependencies);
    export_file(filtered_dependencies, input_directory, "xlsx");

    return 0;
}

