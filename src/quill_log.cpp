/*
 * =====================================================================================
 *
 *       Filename:  quill_log.cpp
 *
 *    Description:  
 *
 *        Version:  1.0
 *        Created:  2023/11/19 21:30:12
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#include "quill/Quill.h"
#include <vector>
#include <algorithm>
#include <iostream>

struct Dependency
{
  std::string group_id;
  std::string artifact_id;
  // std::string version;

  bool operator==(const Dependency& other) const
  {
    return group_id == other.group_id && artifact_id == other.artifact_id;
  }

  bool operator!=(const Dependency& other) const
  {
      return !(*this==other);
  }
bool operator<(const Dependency& other) const
  {
    if (group_id != other.group_id) {
      return group_id < other.group_id;
    }
    return artifact_id < other.artifact_id;
  }
};

/**
 * Example on how to create a new stdout handler with console colours or
 * customise the console colours.
 */

int main()
{
  // Enable console colours on the default constructed handler to stdout before calling quill:start()
  quill::Config cfg;
  cfg.enable_console_colours = true;
  quill::configure(cfg);

  // Start the logging backend thread
  quill::start();

  quill::Logger* logger = quill::get_logger();

  // Change the LogLevel to print everything
  logger->set_log_level(quill::LogLevel::TraceL3);

  // We also use backtrace
  logger->init_backtrace(2, quill::LogLevel::Critical);
  LOG_BACKTRACE(logger, "Backtrace log {}", 1);
  LOG_BACKTRACE(logger, "Backtrace log {}", 2);

  LOG_TRACE_L3(logger, "This is a log trace l3 example {}", 1);
  LOG_TRACE_L2(logger, "This is a log trace l2 example {} {}", 2, 2.3);
  LOG_TRACE_L1(logger, "This is a log trace l1 example {}", 3);
  LOG_DEBUG(logger, "This is a log debug example {}", 4);
  LOG_INFO(logger, "This is a log info example {}", 5);
  LOG_WARNING(logger, "This is a log warning example {}", 6);
  LOG_ERROR(logger, "This is a log error example {}", 7);
  LOG_CRITICAL(logger, "This is a log critical example {}", 8);

  Dependency dep1 = {"com.ctsi", "project-base"};
  Dependency dep2 = {"com.baomidou", "mybatis-plus-generator"};
  Dependency dep3 = {"com.ctsi", "project-base"};

  LOG_INFO(logger, "dep1 {} dep2", dep1==dep2);
  LOG_INFO(logger, "dep1 {} dep3", dep1==dep3);
  LOG_INFO(logger, "dep2 {} dep3", dep2==dep3);

  std::vector<Dependency> dependencies;
    dependencies.push_back(dep1);
    dependencies.push_back(dep2);
    dependencies.push_back(dep3);

std::sort(dependencies.begin(), dependencies.end());
  dependencies.erase(std::unique(dependencies.begin(), dependencies.end()), dependencies.end());

    std::cout << dependencies.size() << std::endl;
}
