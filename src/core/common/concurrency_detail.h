// Internal: shared by the backends in concurrency.cpp and folly_backend.cpp.
#pragma once

#include "core/common/concurrency.h"

#include <cstddef>
#include <exception>
#include <vector>

namespace deps_filter::detail
{
/* One slot per index; a task only ever writes its own slot. */
using TaskErrors = std::vector< std::exception_ptr >;

/* Run task(index), store what it throws in errors[index]. */
inline void run_guarded(const IndexedTask& task, std::size_t index,
                        TaskErrors& errors) noexcept
{
    try
    {
        task(index);
    } catch (...)
    {
        errors[index] = std::current_exception();
    }
}

#ifdef DEPS_FILTER_WITH_FOLLY
void run_folly_thread_pool(std::size_t count, std::size_t jobs,
                           const IndexedTask& task, TaskErrors& errors);
void run_folly_future(std::size_t count, std::size_t jobs,
                      const IndexedTask& task, TaskErrors& errors);
#endif
}  // namespace deps_filter::detail
