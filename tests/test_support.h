// Helpers shared by the unit tests.
#pragma once

#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>

namespace deps_filter::test
{
/* A new empty directory under the system temp directory, removed with all
 * its content when the object goes out of scope. */
class TempDir
{
    public:
        TempDir();
        ~TempDir();
        TempDir(const TempDir&)            = delete;
        TempDir& operator=(const TempDir&) = delete;

        const std::filesystem::path& path() const
        {
            return path_;
        }
        /* path() / relative, relative given in UTF-8. */
        std::filesystem::path operator/(std::string_view relative) const;

    private:
        std::filesystem::path path_;
};

/* Write `content` to `file` (binary, so no newline translation), creating
 * the parent directories. Throws on failure. */
void write_file(const std::filesystem::path& file, std::string_view content);

/* A pom with one <dependency> per "groupId:artifactId" argument. */
std::string pom_with(std::initializer_list< std::string_view > coordinates);
}  // namespace deps_filter::test
