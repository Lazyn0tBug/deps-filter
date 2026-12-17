#include "core/concurrency.h"

namespace deps_filter
{
namespace
{
struct ModeName
{
        ConcurrencyMode  mode;
        std::string_view name;
};

constexpr ModeName mode_names[] = {
    {       ConcurrencyMode::sequential,        "sequential"},
    {ConcurrencyMode::boost_thread_pool, "boost_thread_pool"},
#ifdef DEPS_FILTER_WITH_FOLLY
    {ConcurrencyMode::folly_thread_pool, "folly_thread_pool"},
    {     ConcurrencyMode::folly_future,      "folly_future"},
#endif
};
}  // namespace

std::string_view to_string(ConcurrencyMode mode)
{
    for (const auto& entry : mode_names)
    {
        if (entry.mode == mode)
        {
            return entry.name;
        }
    }
    return "unknown";
}

std::optional< ConcurrencyMode > parse_concurrency_mode(std::string_view text)
{
    for (const auto& entry : mode_names)
    {
        if (entry.name == text)
        {
            return entry.mode;
        }
    }
    return std::nullopt;
}

std::vector< std::string_view > concurrency_mode_names()
{
    std::vector< std::string_view > names;
    for (const auto& entry : mode_names)
    {
        names.push_back(entry.name);
    }
    return names;
}
}  // namespace deps_filter
