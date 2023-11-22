/*
 * =====================================================================================
 *
 *       Filename:  dep_types.h
 *
 *    Description:
 *
 *        Version:  1.0
 *        Created:  2023/11/19 17:16:41
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef DEP_TYPES_INC
#define DEP_TYPES_INC

#include "spdlog/sinks/stdout_color_sinks.h"

#include <boost/algorithm/string.hpp>
#include <boost/tokenizer.hpp>
#include <fmt/core.h>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <vector>

extern std::shared_ptr< spdlog::logger > logger =
    spdlog::stdout_color_mt("deps-filter-logger");

#define QUILL_ROOT_LOGGER_ONLY

struct Dependency
{
        std::string group_id;
        std::string artifact_id;

        // std::string version;
        bool operator==(const Dependency& other) const
        {
            return group_id == other.group_id &&
                   artifact_id == other.artifact_id;
        }

        bool operator!=(const Dependency& other) const
        {
            return !(*this == other);
        }

        bool operator<(const Dependency& other) const
        {
            if (group_id != other.group_id)
            {
                return group_id < other.group_id;
            }
            return artifact_id < other.artifact_id;
        }

        const std::string to_string() const
        {
            return fmt::format("Group ID: {}, Artifact ID: {}", group_id,
                               artifact_id);
        }
};

inline bool eq_dependency(Dependency dep1, Dependency dep2)
{
    return dep1.group_id.compare(dep2.group_id) == 0 &&
           dep1.artifact_id.compare(dep2.artifact_id) == 0;
}

using Dep_Vec       = std::vector< Dependency >;
using Filter_Vec    = std::vector< std::string >;
using SheetData_Vec = std::vector< Filter_Vec >;

#endif /* ----- #ifndef DEP_TYPES_INC  ----- */
