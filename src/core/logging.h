// Logging set-up. All code logs through spdlog's default logger
// (spdlog::info(...) etc.); start_logging() replaces it.
#pragma once

#include <filesystem>
#include <spdlog/common.h>

namespace deps_filter
{
/* Console + rotating file (1 MiB, 3 files) behind one async logger, made the
 * default logger; an empty log_file gives the console alone. Missing parent
 * directories of log_file are created. Warnings and errors are flushed at
 * once. Throws spdlog::spdlog_ex when the log file cannot be opened; the
 * default logger is then left as it was. */
void start_logging(const std::filesystem::path& log_file,
                   spdlog::level::level_enum    level);

/* Write out queued messages and stop the logging thread. Call before exit. */
void stop_logging();
}  // namespace deps_filter
