// How the pom files are processed.
#pragma once

#include <optional>
#include <string_view>
#include <vector>

namespace deps_filter
{
/*
 * `sequential` is the reference the concurrent backends are compared
 * against: every backend must give the same result for the same input. The
 * folly backends exist only when built with DEPS_FILTER_WITH_FOLLY.
 */
enum class ConcurrencyMode
{
    sequential,
    boost_thread_pool,
#ifdef DEPS_FILTER_WITH_FOLLY
    folly_thread_pool,
    folly_future,
#endif
};

inline constexpr ConcurrencyMode default_concurrency_mode =
    ConcurrencyMode::boost_thread_pool;

std::string_view to_string(ConcurrencyMode mode);

/* Strict parse: an unknown or not-built mode is an error, never a silent
 * fallback to another backend. */
std::optional< ConcurrencyMode > parse_concurrency_mode(std::string_view text);

/* Names of every mode built into this program, for the command line. */
std::vector< std::string_view > concurrency_mode_names();
}  // namespace deps_filter
