// How the pom files are processed: the concurrency backends.
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace deps_filter
{
/*
 * `sequential` is the reference the concurrent backends are compared
 * against: every backend must give the same result for the same input.
 * `thread_pool` uses only the standard library. The folly backends exist
 * only when built with DEPS_FILTER_WITH_FOLLY, as a comparison.
 */
enum class ConcurrencyMode
{
    sequential,
    thread_pool,
#ifdef DEPS_FILTER_WITH_FOLLY
    folly_thread_pool,
    folly_future,
#endif
};

inline constexpr ConcurrencyMode default_concurrency_mode =
    ConcurrencyMode::thread_pool;

std::string_view to_string(ConcurrencyMode mode);

/* Strict parse: an unknown or not-built mode is an error, never a silent
 * fallback to another backend. */
std::optional< ConcurrencyMode > parse_concurrency_mode(std::string_view text);

/* Names of every mode built into this program, for the command line. */
std::vector< std::string_view > concurrency_mode_names();

using IndexedTask = std::function< void(std::size_t index) >;

/*
 * Call task(i) exactly once for every i in [0, count), with at most `jobs`
 * calls running at the same time (`sequential` runs them one by one on the
 * calling thread), and return when all calls have finished.
 *
 * Tasks for different indexes may run concurrently, so a task should only
 * write to state owned by its index. Everything a task wrote happens-before
 * parallel_for_each_index() returns.
 *
 * A task that throws does not stop the others. After all have finished,
 * the exception of the lowest failing index is rethrown, so the outcome
 * does not depend on scheduling.
 */
void parallel_for_each_index(ConcurrencyMode mode, std::size_t count,
                             std::size_t jobs, const IndexedTask& task);
}  // namespace deps_filter
