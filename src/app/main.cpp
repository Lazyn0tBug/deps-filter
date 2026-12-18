// Command line entry of deps_filter.

#include "app/options.h"
#include "core/common/logging.h"
#include "core/common/text.h"
#include "core/scan.h"

#include <exception>
#include <iostream>
#include <spdlog/spdlog.h>

#ifdef _WIN32
#    include <windows.h>
#endif

namespace deps_filter::app
{
namespace
{
#ifdef _WIN32
/* Console output in UTF-8 for the run. The code page belongs to the console,
 * not to the process, so it is put back on exit; otherwise the cmd window
 * keeps UTF-8 after deps_filter ends. */
class Utf8Console
{
    public:
        Utf8Console() : previous_ {GetConsoleOutputCP()}
        {
            if (previous_ != 0)  // 0: no console attached
            {
                SetConsoleOutputCP(CP_UTF8);
            }
        }
        ~Utf8Console()
        {
            if (previous_ != 0)
            {
                SetConsoleOutputCP(previous_);
            }
        }
        Utf8Console(const Utf8Console&)            = delete;
        Utf8Console& operator=(const Utf8Console&) = delete;

    private:
        UINT previous_;
};
#endif

/* Set up logging. A log file the user named must open, or the run stops;
 * the default one may fail (say, a read-only current directory), and the
 * log then goes to the console alone. Returns false if there is no logger. */
bool set_up_logging(const Options& options)
{
    try
    {
        start_logging(options.log_file, options.log_level);
        return true;
    } catch (const std::exception& e)
    {
        if (options.log_file_given)
        {
            std::cerr << "error: cannot open log file "
                      << to_utf8(options.log_file) << ": " << e.what()
                      << '\n';
            return false;
        }
        try
        {
            start_logging({}, options.log_level);
        } catch (const std::exception& console_error)
        {
            std::cerr << "error: cannot set up logging: "
                      << console_error.what() << '\n';
            return false;
        }
        spdlog::warn("cannot open the default log file {}: {}; logging to "
                     "the console only",
                     to_utf8(options.log_file), e.what());
        return true;
    }
}

/* What the command line asks of the scan. */
ScanRequest scan_request(const Options& options)
{
    return {.include = options.include,
            .filter  = options.filter,
            .output  = options.output,
            .format  = options.format,
            .mode    = options.mode,
            .jobs    = options.jobs};
}

int run(const Options& options)
{
    spdlog::info("{} started: include={}, output={}, filter={}, format={}, "
                 "mode={}, jobs={}, log level={}",
                 version_text(), to_utf8(options.include),
                 to_utf8(options.output), to_utf8(options.filter),
                 options.format, to_string(options.mode), options.jobs,
                 spdlog::level::to_string_view(options.log_level));

    const ProjectScan scan = scan_project(scan_request(options));
    log_scan_summary(scan);
    log_scan_outcome(scan);
    return scan.complete() ? exit_ok : exit_partial_input;
}
}  // namespace
}  // namespace deps_filter::app

int main(int argc, char* argv[])
{
    using namespace deps_filter;
    using namespace deps_filter::app;

#ifdef _WIN32
    // log and console output are UTF-8 until main returns
    const Utf8Console utf8_console;
#endif

    int  exit_code = exit_ok;
    auto options   = parse_options(argc, argv, exit_code);
    if (!options)
    {
        return exit_code;
    }

    if (!set_up_logging(*options))
    {
        return exit_failure;
    }

    try
    {
        exit_code = run(*options);
    } catch (const std::exception& e)
    {
        spdlog::critical("{}", e.what());
        exit_code = exit_failure;
    } catch (...)
    {
        spdlog::critical("unknown error");
        exit_code = exit_failure;
    }

    stop_logging();
    return exit_code;
}
