/*
 * =====================================================================================
 *
 *       Filename:  dep_types.h
 *
 *    Description:  Shared types, logger and small helpers of deps_filter.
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

#include <compare>
#include <filesystem>
#include <memory>
#include <optional>
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

extern std::shared_ptr< spdlog::logger > logger;

/*
 * How the pom files are processed. `sequential` is the reference the
 * concurrent backends are compared against: every backend must give the same
 * result for the same input. The folly backends exist only when the program
 * is built with DEPS_FILTER_WITH_FOLLY.
 */
enum class ConcurrencyMode
{
    sequential,
    boost_thread_pool,
#ifdef DEPS_FILTER_WITH_FOLLY
    folly_thread_pool,
    folly_future,
#endif
}; /* ----------  end of enum ConcurrencyMode  ---------- */

struct ConcurrencyModeName
{
        ConcurrencyMode  mode;
        std::string_view name;
};

inline constexpr ConcurrencyModeName concurrency_mode_names[] = {
    {       ConcurrencyMode::sequential,        "sequential"},
    {ConcurrencyMode::boost_thread_pool, "boost_thread_pool"},
#ifdef DEPS_FILTER_WITH_FOLLY
    {ConcurrencyMode::folly_thread_pool, "folly_thread_pool"},
    {     ConcurrencyMode::folly_future,      "folly_future"},
#endif
};

inline std::string_view to_string(ConcurrencyMode mode)
{
    for (const auto& entry : concurrency_mode_names)
    {
        if (entry.mode == mode)
        {
            return entry.name;
        }
    }
    return "unknown";
}

/*
 * Strict parse: an unknown or not-built mode is an error, never a silent
 * fallback to another backend.
 */
inline std::optional< ConcurrencyMode > parse_concurrency_mode(
    std::string_view text)
{
    for (const auto& entry : concurrency_mode_names)
    {
        if (entry.name == text)
        {
            return entry.mode;
        }
    }
    return std::nullopt;
}

inline std::string concurrency_mode_list()
{
    std::string list;
    for (const auto& entry : concurrency_mode_names)
    {
        if (!list.empty())
        {
            list += ", ";
        }
        list += entry.name;
    }
    return list;
}

/*
 * A path as UTF-8 text, for logs and reports. path::string() converts to the
 * ANSI code page on Windows and garbles (or throws on) non-ASCII names.
 */
inline std::string to_utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  init_logger
 *  Description:  console + rotating file sinks behind one async logger.
 *                Call shutdown_logger() before exit so queued messages are
 *                written.
 * =====================================================================================
 */
inline void init_logger(const std::filesystem::path& log_file,
                        spdlog::level::level_enum    level)
{
    spdlog::init_thread_pool(8192, 1);
    auto stdout_sink =
        std::make_shared< spdlog::sinks::stdout_color_sink_mt >();
    auto rotating_sink =
        std::make_shared< spdlog::sinks::rotating_file_sink_mt >(
#ifdef SPDLOG_WCHAR_FILENAMES
            log_file.wstring(),
#else
            log_file.string(),
#endif
            1024 * 1024, 3);
    std::vector< spdlog::sink_ptr > sinks {stdout_sink, rotating_sink};
    logger = std::make_shared< spdlog::async_logger >(
        "deps_filter", sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e %z] [%^%l%$] [thread %t] %v");
    logger->set_level(level);
    // warnings and errors reach the file even if the process dies right after
    logger->flush_on(spdlog::level::warn);
    spdlog::register_logger(logger);
} /* -----  end of function init_logger  ----- */

inline void shutdown_logger()
{
    if (logger)
    {
        logger->flush();
    }
    spdlog::shutdown();
}

struct Dependency
{
        std::string group_id;
        std::string artifact_id;

        // coordinates keep the case written in the pom; matching against
        // filter rules is case-insensitive (see utils.h)
        auto operator<=>(const Dependency&) const = default;
        bool operator==(const Dependency&) const  = default;

        std::string to_string() const
        {
            return group_id + ':' + artifact_id;
        }
};

using Deps_Vec    = std::vector< Dependency >;
using Filters_Vec = std::vector< std::string >;
using Files_Vec   = std::vector< std::filesystem::path >;

/*
 * What reading one pom file produced. A file that could not be read keeps
 * its error so the run can report it instead of silently dropping it.
 */
struct FileResult
{
        std::filesystem::path file;
        Deps_Vec              dependencies;
        std::string           error;  // empty when the file was read

        bool ok() const
        {
            return error.empty();
        }
};

using FileResults_Vec = std::vector< FileResult >;

struct FilteredDependencies
{
        Deps_Vec new_deps;        // not covered by any filter rule
        Deps_Vec confirmed_deps;  // covered by a filter rule
};

#endif /* ----- #ifndef DEP_TYPES_INC  ----- */
