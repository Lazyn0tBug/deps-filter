#include "core/common/text.h"

#include <algorithm>

namespace deps_filter
{
std::string ascii_lower(std::string text)
{
    std::ranges::transform(text, text.begin(),
                           [](unsigned char c)
                           {
                               return static_cast< char >(
                                   (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
                           });
    return text;
}

std::string trim(std::string_view text)
{
    constexpr std::string_view blanks = " \t\r\n\f\v";
    const auto                 first  = text.find_first_not_of(blanks);
    if (first == std::string_view::npos)
    {
        return {};
    }
    const auto last = text.find_last_not_of(blanks);
    return std::string(text.substr(first, last - first + 1));
}

std::string to_utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path path_from_utf8(std::string_view text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
}  // namespace deps_filter
