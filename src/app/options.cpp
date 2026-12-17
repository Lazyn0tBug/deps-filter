#include "app/options.h"

#include "core/report.h"
#include "core/text.h"

#include <boost/program_options.hpp>
#include <iostream>
#include <thread>

namespace deps_filter::app
{
namespace
{
/* Command line arguments are UTF-8 on Linux/macOS. On Windows main()'s
 * narrow argv is in the ANSI code page, which the path constructor from
 * std::string also uses, so the round trip is lossless as long as the name
 * is representable there. Full Unicode argv on Windows comes with CLI11. */
std::filesystem::path to_path(const std::string& text)
{
    return std::filesystem::path(text);
}

std::size_t default_jobs()
{
    const unsigned int hardware = std::thread::hardware_concurrency();
    return hardware == 0 ? 4 : hardware;  // 0 means "unknown"
}
}  // namespace

std::optional< Options > parse_options(int argc, char* argv[], int& exit_code)
{
    namespace po = boost::program_options;

    po::options_description desc("Allowed options");
    // clang-format off
    desc.add_options()
        ("help,h", "show this help and exit")
        ("include,i", po::value< std::string >(),
            "directory searched recursively for pom files (default: the current directory)")
        ("output,o", po::value< std::string >(),
            "directory the report is written to (default: the include directory)")
        ("filter,f", po::value< std::string >()->default_value("filter.ini"),
            "filter rule file, one rule per line, '#' starts a comment")
        ("format", po::value< std::string >()->default_value("xlsx"),
            "report format; supported: xlsx")
        ("mode", po::value< std::string >()->default_value(
                     std::string(to_string(ConcurrencyMode::boost_thread_pool))),
            ("how pom files are read: " + concurrency_mode_list()).c_str())
        ("jobs,j", po::value< std::size_t >()->default_value(default_jobs()),
            "worker threads for the concurrent modes (>= 1)")
        ("log-file", po::value< std::string >()->default_value("filter.log"),
            "log file (rotated at 1 MiB, 3 files kept)")
        ("log-level", po::value< std::string >()->default_value("info"),
            "trace, debug, info, warn, err, critical or off");
    // clang-format on

    po::variables_map vm;
    try
    {
        po::store(po::parse_command_line(argc, argv, desc), vm);
        po::notify(vm);
    } catch (const po::error& e)
    {
        std::cerr << "error: " << e.what() << "\n\n" << desc << '\n';
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (vm.count("help"))
    {
        std::cout << desc << '\n';
        exit_code = exit_ok;
        return std::nullopt;
    }

    Options options;
    // the current directory is taken as a path, not round-tripped through a
    // narrow string, so a non-ASCII working directory survives on Windows
    options.include  = vm.count("include")
                           ? to_path(vm["include"].as< std::string >())
                           : std::filesystem::current_path();
    options.output   = vm.count("output")
                           ? to_path(vm["output"].as< std::string >())
                           : options.include;
    options.filter   = to_path(vm["filter"].as< std::string >());
    options.log_file = to_path(vm["log-file"].as< std::string >());
    options.format   = to_lower(vm["format"].as< std::string >());
    options.jobs     = vm["jobs"].as< std::size_t >();

    const std::string mode_text = to_lower(vm["mode"].as< std::string >());
    const auto        mode      = parse_concurrency_mode(mode_text);
    if (!mode)
    {
        std::cerr << "error: unknown or not built mode '" << mode_text
                  << "'; available: " << concurrency_mode_list() << '\n';
        exit_code = exit_usage;
        return std::nullopt;
    }
    options.mode = *mode;

    const std::string level_text =
        to_lower(vm["log-level"].as< std::string >());
    options.log_level = spdlog::level::from_str(level_text);
    // from_str() returns `off` for anything it does not know
    if (options.log_level == spdlog::level::off && level_text != "off")
    {
        std::cerr << "error: unknown log level '" << level_text << "'\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (options.jobs == 0)
    {
        std::cerr << "error: --jobs must be at least 1\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (!is_supported_format(options.format))
    {
        std::cerr << "error: unsupported format '" << options.format
                  << "'; supported: xlsx\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    return options;
}
}  // namespace deps_filter::app
