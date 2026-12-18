#include "test_support.h"

#include "core/common/text.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace deps_filter::test
{
namespace fs = std::filesystem;

TempDir::TempDir()
{
    static std::atomic< unsigned > counter {0};
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        const fs::path candidate =
            fs::temp_directory_path() /
            ("deps_filter_test_" + std::to_string(stamp) + "_" +
             std::to_string(counter++));
        std::error_code ec;
        if (fs::create_directory(candidate, ec))
        {
            path_ = candidate;
            return;
        }
    }
    throw std::runtime_error("cannot create a temporary directory");
}

TempDir::~TempDir()
{
    std::error_code ec;
    // a test may have taken permissions away; give them back first
    for (auto it = fs::recursive_directory_iterator(
             path_, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    {
        std::error_code perm_ec;
        fs::permissions(it->path(), fs::perms::owner_all,
                        fs::perm_options::add | fs::perm_options::nofollow,
                        perm_ec);
    }
    fs::remove_all(path_, ec);
}

fs::path TempDir::operator/(std::string_view relative) const
{
    return path_ / path_from_utf8(relative);
}

void write_file(const fs::path& file, std::string_view content)
{
    if (file.has_parent_path())
    {
        fs::create_directories(file.parent_path());
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast< std::streamsize >(content.size()));
    if (!out)
    {
        throw std::runtime_error("cannot write " + to_utf8(file));
    }
}

std::string pom_with(std::initializer_list< std::string_view > coordinates)
{
    std::string pom = "<project><dependencies>";
    for (std::string_view coordinate : coordinates)
    {
        const auto colon = coordinate.find(':');
        pom += "<dependency><groupId>";
        pom += coordinate.substr(0, colon);
        pom += "</groupId><artifactId>";
        pom += coordinate.substr(colon + 1);
        pom += "</artifactId></dependency>";
    }
    pom += "</dependencies></project>";
    return pom;
}
}  // namespace deps_filter::test
