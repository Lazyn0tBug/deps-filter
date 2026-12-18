#include "core/maven/pom_finder.h"

#include "core/common/text.h"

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
    const std::string name = ascii_lower(to_utf8(file.filename()));
    return name.ends_with(".xml") && name.find("pom") != std::string::npos &&
           !name.starts_with(".flattened");
}

namespace
{
/* Look at one directory entry: queue a directory, keep a pom file, record
 * what cannot be looked at. */
void visit(const fs::directory_entry& entry, std::vector< fs::path >& pending,
           PomDiscovery& discovery)
{
    const fs::path& path = entry.path();
    std::error_code ec;
    // the entry itself, not what a link leads to
    const fs::file_status own = entry.symlink_status(ec);
    if (ec)
    {
        discovery.errors.push_back(fmt::format(
            "{}: cannot get the file type: {}", to_utf8(path), ec.message()));
        return;
    }

    if (fs::is_directory(own))
    {
        if (is_skipped_directory(path))
        {
            spdlog::debug("skip directory {}", to_utf8(path));
        } else
        {
            pending.push_back(path);
        }
        return;
    }
    if (!is_pom_file(path))
    {
        return;
    }
    if (fs::is_regular_file(own))
    {
        spdlog::debug("found pom file {}", to_utf8(path));
        discovery.files.push_back(path);
        return;
    }

    // a link (or a Windows junction) named like a pom: read it if it leads
    // to a file; a link to a directory is not followed
    const fs::file_status target = entry.status(ec);
    if (ec || !fs::exists(target))
    {
        discovery.errors.push_back(fmt::format(
            "{}: link to a pom file that cannot be reached{}{}",
            to_utf8(path), ec ? ": " : "", ec ? ec.message() : ""));
    } else if (fs::is_regular_file(target))
    {
        spdlog::debug("found pom file {} (link)", to_utf8(path));
        discovery.files.push_back(path);
    } else
    {
        spdlog::debug("skip {}: named like a pom, not a file", to_utf8(path));
    }
}
}  // namespace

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
    // depth-first with an explicit stack: no recursion depth limit, and an
    // error in one directory ends only that directory
    std::vector< fs::path > pending {input_directory};
    while (!pending.empty())
    {
        const fs::path dir = std::move(pending.back());
        pending.pop_back();

        fs::directory_iterator it(dir, ec);
        if (ec)
        {
            if (dir == input_directory)
            {
                throw std::runtime_error(
                    fmt::format("cannot open input directory {}: {}",
                                to_utf8(dir), ec.message()));
            }
            discovery.errors.push_back(fmt::format(
                "{}: cannot open directory: {}", to_utf8(dir), ec.message()));
            continue;
        }
        // the state of an iterator after a failed increment is not portable,
        // so test ec before using it again
        for (const fs::directory_iterator end; !ec && it != end;
             it.increment(ec))
        {
            visit(*it, pending, discovery);
        }
        if (ec)
        {
            // the rest of this directory is not listed; the other
            // directories still are
            discovery.errors.push_back(
                fmt::format("{}: directory listing stopped: {}", to_utf8(dir),
                            ec.message()));
        }
    }

    std::ranges::sort(discovery.files);
    std::ranges::sort(discovery.errors);
    for (const auto& error : discovery.errors)
    {
        spdlog::error("not searched: {}", error);
    }
    spdlog::info("found {} pom files under {}", discovery.files.size(),
                 to_utf8(input_directory));
    return discovery;
}
}  // namespace deps_filter
