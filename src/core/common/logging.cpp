#include "core/common/logging.h"

#include <memory>
#include <spdlog/async.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <vector>

namespace deps_filter
{
void start_logging(const std::filesystem::path& log_file,
                   spdlog::level::level_enum    level)
{
    std::vector< spdlog::sink_ptr > sinks {
        std::make_shared< spdlog::sinks::stdout_color_sink_mt >()};
    if (!log_file.empty())
    {
        // opens (and creates) the file now: a bad path throws here, before
        // anything is replaced
        sinks.push_back(
            std::make_shared< spdlog::sinks::rotating_file_sink_mt >(
#ifdef SPDLOG_WCHAR_FILENAMES
                log_file.wstring(),
#else
                log_file.string(),
#endif
                1024 * 1024, 3));
    }
    spdlog::init_thread_pool(8192, 1);
    auto logger = std::make_shared< spdlog::async_logger >(
        "deps_filter", sinks.begin(), sinks.end(), spdlog::thread_pool(),
        spdlog::async_overflow_policy::block);
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e %z] [%^%l%$] [thread %t] %v");
    logger->set_level(level);
    // warnings and errors reach the file even if the process dies right after
    logger->flush_on(spdlog::level::warn);
    spdlog::set_default_logger(std::move(logger));
}

void stop_logging()
{
    // Keep our own reference until the worker thread has been joined:
    // flush() on an async logger only queues the flush, and the worker still
    // uses the sinks (and their mutexes) while it runs. spdlog::shutdown()
    // drops the registry's references and joins the worker; the logger and
    // its sinks are then destroyed here, on this thread, strictly after the
    // worker is done with them.
    auto logger = spdlog::default_logger();
    if (logger)
    {
        logger->flush();
    }
    spdlog::shutdown();
    logger.reset();
}
}  // namespace deps_filter
