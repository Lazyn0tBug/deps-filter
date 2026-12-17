// Writing the report.
#pragma once

#include "core/types.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace deps_filter
{
/* Characters Windows does not allow in a file name, and control characters,
 * become '_'; trailing dots and spaces are dropped. Never returns "". */
std::string sanitize_file_name(std::string name);

/* Last component of the input directory ("D:\code\shop" -> "shop"); for a
 * drive root, "project". */
std::string project_name_of(const std::filesystem::path& input_directory);

/* <output_directory>/统一技术栈使用情况说明-<project>.<format> */
std::filesystem::path report_path(const std::filesystem::path& output_directory,
                                  const std::filesystem::path& input_directory,
                                  std::string_view             format);

bool is_supported_format(std::string_view format);

/*
 * Write the report into output_directory, creating it when needed, and
 * return its path. `origins` gives the 来源 column (where each dependency
 * was declared); a dependency it lacks gets an empty cell. Throws std::invalid_argument for an unsupported format
 * and std::runtime_error when the file cannot be written.
 */
std::filesystem::path write_report(
    const FilteredDependencies&  filtered, const OriginIndex& origins,
    const std::filesystem::path& input_directory,
    const std::filesystem::path& output_directory, std::string_view format);
}  // namespace deps_filter
