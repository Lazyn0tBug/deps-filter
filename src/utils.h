/*
 * =====================================================================================
 *
 *       Filename:  utils.h
 *
 *    Description:
 *
 *        Version:  1.0
 *        Created:  2023/11/19 9:27:53
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fmt/core.h>
#include <fstream>
#include <iostream>
#include <unordered_set>
#include <vector>
#include <string>

struct Dependency
{
  std::string group_id;
  std::string artifact_id;
  // std::string version;

  const std::string to_string() const
  {
    return fmt::format("Group ID: {}, Artifact ID: {}", group_id, artifact_id);
  }
};

const void
print_dependency(const Dependency& dependency)
{
  fmt::memory_buffer out;
  fmt::format_to(out, "{\n}\n", dependency.to_string());
  fmt::print("{}", out.data());
}

void
print_dependencies(const std::vector<Dependency>& dependencies)
{
  fmt::memory_buffer out;
  for (const auto& dep : dependencies) {
    fmt::format_to(out, "{}\n", dep.to_string());
  }
  fmt::print("{}", out.data());
}

std::string
to_upper(std::string source)
{
  std::transform(source.begin(),
                 source.end(),
                 source.begin(),
                 [](unsigned char c) { return std::toupper(c); } // correct
  );
  return source;
}

std::string
to_lower(std::string source)
{
  std::transform(source.begin(),
                 source.end(),
                 source.begin(),
                 [](unsigned char c) { return std::tolower(c); } // correct
  );
  return source;
}

std::unordered_set<std::string>
import_filter()
{
  std::unordered_set<std::string> result;
  std::ifstream fin("filter.ini");
  if (fin) {
    std::string line;
    while (std::getline(fin, line)) {
      // 过滤掉空行和注释行
      if (line.empty() || line[0] == '#') {
        continue;
      }
      result.insert(to_lower(line));
    }
  }
  return result;
}
