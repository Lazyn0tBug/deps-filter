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

#include "pugixml.hpp"
#include "spdlog/async.h"
#include "spdlog/sinks/rotating_file_sink.h"
#include "spdlog/sinks/stdout_color_sinks.h"

#include <boost/algorithm/string.hpp>
#include <boost/asio.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/thread_pool.hpp>
#include <boost/program_options.hpp>
#include <boost/tokenizer.hpp>
#include <coroutine>
#include <folly/executors/CPUThreadPoolExecutor.h>
#include <folly/futures/Future.h>
#include <folly/Executor.h>
#include <format>
#include <future>
#include <execution>
// #include <folly/init/Init.h>
#include <algorithm>
#include <filesystem>
#include <folly/logging/Init.h>
#include <folly/logging/xlog.h>
#include <fstream>
#include <functional>
#include <iostream>
#include <queue>
#include <rapidcsv.h>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>
#include <xlnt/xlnt.hpp>

extern std::shared_ptr< spdlog::async_logger > logger;

// #define QUILL_ROOT_LOGGER_ONLY

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  init_logger
 *  Description:  
 * =====================================================================================
 */
void init_logger()
{
    spdlog::init_thread_pool(8192, 2);
    auto stdout_sink =
        std::make_shared< spdlog::sinks::stdout_color_sink_mt >();
    auto rotating_sink =
        std::make_shared< spdlog::sinks::rotating_file_sink_mt >(
            "./filter.log", 1024 * 1024, 3);
    std::vector< spdlog::sink_ptr > sinks {stdout_sink, rotating_sink};
    logger = std::make_shared< spdlog::async_logger >(
        "deps_filter_log", sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);
    // change log pattern
    logger->set_pattern("[%H:%M:%S %z] [%n] [%^%l%$] [thread %t] %v");
    spdlog::register_logger(logger);
} /* -----  end of function init_logger  ----- */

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

        bool operator>(const Dependency& other) const
        {
            return !(*this < other);
        }

        const std::string to_string() const
        {
            return std::format("Group ID: {}, Artifact ID: {}", group_id,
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
