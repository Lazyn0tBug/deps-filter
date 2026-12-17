#include "core/pom_finder.h"

#include "core/text.h"

#include <algorithm>
#include <array>
#include <fmt/format.h>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace deps_filter
{
namespace fs = std::filesystem;

bool is_skipped_directory(const fs::path& dir)
{
    static constexpr std::array< std::string_view, 7 > skipped = {
        "target", "node_modules", ".git", ".svn", ".hg", ".idea", ".gradle"};
    const std::string name = to_utf8(dir.filename());
    return std::ranges::find(skipped, std::string_view(name)) != skipped.end();
}

bool is_pom_file(const fs::path& file)
{
    const std::string name = to_lower(to_utf8(file.filename()));
    return name.ends_with(".xml") && name.find("pom") != std::string::npos &&
           !name.starts_with(".flattened");
}

PomDiscovery find_pom_files(const fs::path& input_directory)
{
    std::error_code ec;
    if (!fs::is_directory(input_directory, ec))
    {
        throw std::runtime_error(
            fmt::format("input directory {} does not exist or is not a "
                        "directory",
                        to_utf8(input_directory)));
    }

    PomDiscovery discovery;
    auto         it = fs::recursive_directory_iterator(
        input_directory, fs::directory_options::skip_permission_denied, ec);
    if (ec)
    {
        throw std::runtime_error(fmt::format("cannot read directory {}: {}",
                                             to_utf8(input_directory),
                                             ec.message()));
    }

    const auto end = fs::recursive_directory_iterator();
    while (it != end)
    {
        const fs::directory_entry& entry = *it;
        std::error_code            type_ec;
        if (entry.is_directory(type_ec))
        {
            if (is_skipped_directory(entry.path()))
            {
                spdlog::debug("skip directory {}", to_utf8(entry.path()));
                it.disable_recursion_pending();
            }
        } else if (type_ec)
        {
            spdlog::warn("cannot get the type of {}: {}", to_utf8(entry.path()),
                         type_ec.message());
        } else if (entry.is_regular_file(type_ec) && is_pom_file(entry.path()))
        {
            spdlog::debug("found pom file {}", to_utf8(entry.path()));
            discovery.files.push_back(entry.path());
        }

        const fs::path current = entry.path();
        it.increment(ec);
        if (ec)
        {
            // the iterator state after a failed increment is unspecified, so
            // stop instead of risking an endless loop on the same entry
            discovery.errors.push_back(
                fmt::format("directory walk stopped after {}: {}",
                            to_utf8(current), ec.message()));
            spdlog::error("{}", discovery.errors.back());
            break;
        }
    }

    std::ranges::sort(discovery.files);
    spdlog::info("found {} pom files under {}", discovery.files.size(),
                 to_utf8(input_directory));
    return discovery;
}
}  // namespace deps_filter
