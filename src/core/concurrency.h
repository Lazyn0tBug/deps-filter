// How the pom files are processed.
#pragma once

#include <optional>
#include <string>
#include <string_view>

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

std::string_view to_string(ConcurrencyMode mode);

/* Strict parse: an unknown or not-built mode is an error, never a silent
 * fallback to another backend. */
std::optional< ConcurrencyMode > parse_concurrency_mode(std::string_view text);

/* "sequential, boost_thread_pool, ..." for help and error messages. */
std::string concurrency_mode_list();
}  // namespace deps_filter
