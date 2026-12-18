#include "app/options.h"

#include "core/common/text.h"

#include <CLI/CLI.hpp>
#include <array>
#include <string_view>
#include <thread>
#include <vector>

namespace deps_filter::app
{
namespace
{
std::size_t default_jobs()
{
    const unsigned int hardware = std::thread::hardware_concurrency();
    return hardware == 0 ? 4 : hardware;  // 0 means "unknown"
}

std::vector< std::string > mode_names()
{
    std::vector< std::string > names;
    for (std::string_view name : concurrency_mode_names())
    {
        names.emplace_back(name);
    }
    return names;
}

/* An upper bound that still catches typos like -j 40000 before they start
 * that many threads. */
constexpr std::size_t max_jobs = 1024;

constexpr std::array< std::string_view, 7 > log_level_names = {
    "trace", "debug", "info", "warn", "err", "critical", "off"};
}  // namespace

std::string version_text()
{
    std::string text = "deps_filter " DEPS_FILTER_VERSION;
#ifdef DEPS_FILTER_WITH_FOLLY
    text += " (with folly modes)";
#endif
    return text;
}

std::optional< Options > parse_options(int argc, char* argv[], int& exit_code)
{
    CLI::App app {"Collect the Maven dependencies declared in the pom files "
                  "under a directory and split them by filter rules.",
                  "deps_filter"};
    // On Windows this replaces argv with the UTF-8 form of the wide command
    // line, so non-ANSI paths survive; elsewhere argv is returned as is.
    argv = app.ensure_utf8(argv);
    app.set_version_flag("--version", version_text());

    std::string include;
    std::string output;
    std::string filter    = "filter.ini";
    std::string format    = "xlsx";
    std::string mode      = std::string(to_string(default_concurrency_mode));
    std::string log_file  = "filter.log";
    std::string log_level = "info";
    std::size_t jobs      = default_jobs();

    app.add_option("-i,--include", include,
                   "directory searched recursively for pom files "
                   "(default: the current directory)")
        ->type_name("DIR");
    app.add_option("-o,--output", output,
                   "directory the report is written to "
                   "(default: the include directory)")
        ->type_name("DIR");
    app.add_option("-f,--filter", filter,
                   "filter rule file, one rule per line, '#' starts a comment")
        ->type_name("FILE")
        ->capture_default_str();
    app.add_option("--format", format, "report format")
        ->type_name("FORMAT")
        ->check(CLI::IsMember({"xlsx"}, CLI::ignore_case))
        ->capture_default_str();
    app.add_option("--mode", mode, "how pom files are read")
        ->type_name("MODE")
        ->check(CLI::IsMember(mode_names(), CLI::ignore_case))
        ->capture_default_str();
    app.add_option("-j,--jobs", jobs, "worker threads for the concurrent modes")
        ->type_name("N")
        ->check(CLI::Range(std::size_t {1}, max_jobs))
        ->capture_default_str();
    CLI::Option* log_file_option =
        app.add_option("--log-file", log_file,
                       "log file (rotated at 1 MiB, 3 files kept); if the "
                       "default one cannot be opened, the log goes to the "
                       "console only")
            ->type_name("FILE")
            ->capture_default_str();
    app.add_option("--log-level", log_level, "log level")
        ->type_name("LEVEL")
        ->check(
            CLI::IsMember(std::vector< std::string >(log_level_names.begin(),
                                                     log_level_names.end()),
                          CLI::ignore_case))
        ->capture_default_str();

    try
    {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e)
    {
        // --help is reported as a "parse error" with exit code 0; it prints
        // the help to stdout, real errors go to stderr
        const int cli_code = app.exit(e);
        exit_code          = cli_code == 0 ? exit_ok : exit_usage;
        return std::nullopt;
    }

    Options options;
    // the current directory is taken as a path, never round-tripped through
    // a narrow string, so a non-ASCII working directory survives on Windows
    options.include = include.empty() ? std::filesystem::current_path()
                                      : path_from_utf8(include);
    options.output  = output.empty() ? options.include : path_from_utf8(output);
    options.filter  = path_from_utf8(filter);
    options.log_file       = path_from_utf8(log_file);
    options.log_file_given = log_file_option->count() > 0;
    options.format   = ascii_lower(format);
    options.jobs     = jobs;

    // the validators above have accepted both, so these cannot fail
    options.mode      = parse_concurrency_mode(ascii_lower(mode)).value();
    options.log_level = spdlog::level::from_str(ascii_lower(log_level));
    return options;
}
}  // namespace deps_filter::app
