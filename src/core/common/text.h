// Small string and path helpers.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace deps_filter
{
/* ASCII-only lower case: Maven coordinates are ASCII, and std::tolower on a
 * negative char is undefined behaviour. */
std::string ascii_lower(std::string text);

/* Strip spaces, tabs, CR and LF on both ends. A filter.ini saved on Windows
 * and read on Linux keeps its '\r' otherwise. */
std::string trim(std::string_view text);

/* A path as UTF-8 text, for logs and reports. path::string() converts to the
 * ANSI code page on Windows and garbles (or throws on) non-ASCII names. */
std::string to_utf8(const std::filesystem::path& path);

/* A path from UTF-8 text. path(std::string) reads the text in the ANSI code
 * page on Windows. */
std::filesystem::path path_from_utf8(std::string_view text);
}  // namespace deps_filter
