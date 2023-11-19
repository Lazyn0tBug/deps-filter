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

#include "pugixml.hpp"
#include "quill/Quill.h"
#include "utils.h"
#include <boost/program_options.hpp>
#include <rapidcsv.h>
#include <spdlog/spdlog.h>
#include <xlnt/xlnt.hpp>

// static quill::Handler handler;

std::vector<std::string>
find_pom_files(const std::string& input_directory)
{
  std::vector<std::string> pom_files;
  for (const auto& entry :
       std::filesystem::directory_iterator(input_directory)) {
    if (entry.path().filename() == "pom.xml") {
      pom_files.push_back(entry.path().string());
    }
  }
  return pom_files;
}

std::vector<Dependency>
extract_dependencies(const std::string& file_path)
{
  std::vector<Dependency> dependencies;
  pugi::xml_document doc;
  if (doc.load_file(file_path.c_str())) {
    for (pugi::xml_node dependency :
         doc.child("project").child("dependencies").children("dependency")) {
      Dependency dep;
      dep.group_id = dependency.child_value("groupId");
      dep.artifact_id = dependency.child_value("artifactId");
      // dep.version = dependency.child_value("version");
      dependencies.push_back(dep);
    }
  }
  return dependencies;
}

// std::unordered_set<std::tuple<std::string, std::string, std::string>>
// read_filter_list(const std::string& file_path) {
//     std::unordered_set<std::tuple<std::string, std::string, std::string>>
//     filter_set; xlnt::workbook wb; wb.load(file_path); auto ws =
//     wb.active_sheet();

//     for (auto row : ws.rows(false)) {
//         std::string group_id = row[0].to_string();
//         std::string artifact_id = row[1].to_string();
//         std::string version = row[2].to_string();
//         filter_set.insert(std::make_tuple(group_id, artifact_id, version));
//     }

//     return filter_set;
// }

std::vector<Dependency>
filter_dependencies(const std::vector<Dependency>& all_dependencies,
                    const std::vector<std::string>& deps_list)
{
    std::vector<Dependency> new_deps;
    std::copy_if(all_dependencies.begin(), all_dependencies.end(), std::back_inserter(new_deps), [&deps_list](const Dependency& dep) {
        return !std::any_of(deps_list.begin(), deps_list.end(), [&dep](const std::string& filter_dep) {
            return dep.artifact_id.find(filter_dep) != std::string::npos;
        });
    });
  return new_deps;
}

void
export_file(const std::vector<Dependency>& dependencies,
            const std::string& directory,
            const std::string& format = "xlsx")
{
  std::string dest_filename = directory + "/dependencies." + format;
  if (format == "csv") {
      std::cout << "csv export is not finished. \n Please wait." << std::endl;
    // rapidcsv::Document doc(dest_filename, rapidcsv::LabelParams(-1, -1));
    // for (size_t i = 0; i < dependencies.size(); ++i) {
    //   doc.SetRow<std::string>(
    //     { dependencies[i].group_id, dependencies[i].artifact_id }, i);
    // }
  } else if (format == "xlsx") {
    std::vector<std::vector<std::string>> sheetdata;
    std::vector<std::string> banner = {"group_id", "artifact_id"};
    sheetdata.push_back(banner);
    for (auto& dependency : dependencies) {
      std::vector<std::string> rowsData;
      rowsData.push_back(dependency.group_id);
      rowsData.push_back(dependency.artifact_id);
      sheetdata.push_back(rowsData);
    }
    xlnt::workbook wb;
    xlnt::worksheet ws = wb.active_sheet();
    ws.title("未知依赖列表");
    for (int fOut = 0; fOut < sheetdata.size(); fOut++) {
      for (int fIn = 0; fIn < sheetdata.at(fOut).size(); fIn++) {
        ws.cell(xlnt::cell_reference(fIn + 1, fOut + 1))
          .value(sheetdata.at(fOut).at(fIn));
      }
    }
    // for (size_t i = 0; i < dependencies.size(); ++i) {
    //     ws.cell(xlnt::cell_reference(i + 1,
    //     1)).value(dependencies[i].group_id); ws.cell(xlnt::cell_reference(i +
    //     1, 2)).value(dependencies[i].artifact_id);
    //     // ws.cell(i + 1, 3, dependencies[i].version);
    // }
    wb.save(dest_filename);
  } else {
    throw std::invalid_argument("Unsupported file format");
  }
}

int
main(int argc, char* argv[])
{
  // quill::Config cfg;
  //   cfg.enable_console_colours = true;
  //   quill::configure(cfg);
  // // Start the logging backend thread
  //   quill::start();

  //   quill::Logger* logger = quill::get_logger();

  //   // Change the LogLevel to print everything
  //   logger->set_log_level(quill::LogLevel::TraceL3);

  namespace po = boost::program_options;
  namespace fs = std::filesystem;
  std::string current_path = fs::current_path().generic_string();

  // 使用当前路径为input_directory的默认参数，

  // 使用csv为output_format的默认参数，

  // 使用当前路径下的filtered.xlsx为filter_file的默认参数

  int opt;
  po::options_description desc("Allowed options");
  desc.add_options()("help", "produce help message")(
    "input_directory",
    po::value<std::string>()->default_value(current_path),
    "set input directory")("output_format",
                           po::value<std::string>()->default_value("xlsx"),
                           "set output format")(
    "filter_file",
    po::value<std::string>()->default_value(current_path),
    "set filter file");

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
    all_dependencies.insert(
      all_dependencies.end(), extracted_deps.begin(), extracted_deps.end());
  }
  // LOG_INFO(logger, "print all dependencies");
  // print_dependencies(all_dependencies);
  std::vector<std::string> filter_list =
    import_filter(); // Add your blacklist items here
  std::vector<Dependency> filtered_dependencies =
    filter_dependencies(all_dependencies, filter_list);
  // LOG_INFO(logger, "print filtered dependencies");
  std::cout << std::endl;
  print_dependencies(filtered_dependencies);
  export_file(filtered_dependencies, input_directory, "xlsx");

  return 0;
}
