#include "core/common/concurrency.h"

#include "core/common/concurrency_detail.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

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
    {      ConcurrencyMode::thread_pool,       "thread_pool"},
#ifdef DEPS_FILTER_WITH_FOLLY
    {ConcurrencyMode::folly_thread_pool, "folly_thread_pool"},
    {     ConcurrencyMode::folly_future,      "folly_future"},
#endif
};

void run_sequential(std::size_t count, const IndexedTask& task,
                    detail::TaskErrors& errors)
{
    for (std::size_t i = 0; i < count; ++i)
    {
        detail::run_guarded(task, i, errors);
    }
}

/*
 * A std::thread that joins in its destructor, like std::jthread without
 * the stop token, which nothing here uses. std::jthread itself is not
 * usable everywhere yet: libc++ up to version 19, and so Apple's Xcode
 * toolchains, keep it behind -fexperimental-library.
 */
class JoiningThread
{
    public:
        template < typename Function >
        explicit JoiningThread(Function&& function)
            : thread_(std::forward< Function >(function))
        {}

        JoiningThread(JoiningThread&&) noexcept            = default;
        JoiningThread& operator=(JoiningThread&&) noexcept = delete;
        JoiningThread(const JoiningThread&)                = delete;
        JoiningThread& operator=(const JoiningThread&)     = delete;

        ~JoiningThread()
        {
            if (thread_.joinable())
            {
                thread_.join();
            }
        }

    private:
        std::thread thread_;
};

/*
 * A fixed set of worker threads taking indexes from one atomic counter:
 * no queue, no lock, no per-task allocation. Each index is handed out
 * exactly once by fetch_add. The JoiningThread destructors join every
 * worker before this function returns, which makes all task writes visible
 * to the caller.
 */
void run_thread_pool(std::size_t count, std::size_t jobs,
                     const IndexedTask& task, detail::TaskErrors& errors)
{
    std::atomic< std::size_t > next {0};
    const auto                 work = [&]
    {
        for (std::size_t i = next.fetch_add(1, std::memory_order_relaxed);
             i < count; i  = next.fetch_add(1, std::memory_order_relaxed))
        {
            detail::run_guarded(task, i, errors);
        }
    };

    const std::size_t workers = std::min(jobs, count);
    {
        std::vector< JoiningThread > threads;
        threads.reserve(workers);
        for (std::size_t w = 0; w < workers; ++w)
        {
            try
            {
                threads.emplace_back(work);
            } catch (const std::system_error& e)
            {
                // out of threads: carry on with the ones that started
                spdlog::warn("could start only {} of {} worker threads: {}",
                             threads.size(), workers, e.what());
                break;
            }
        }
        if (threads.empty())
        {
            work();  // not even one thread: do the work here
        }
    }  // joins all workers
}

void dispatch(ConcurrencyMode mode, std::size_t count, std::size_t jobs,
              const IndexedTask& task, detail::TaskErrors& errors)
{
    switch (mode)
    {
        case ConcurrencyMode::sequential:
            return run_sequential(count, task, errors);
        case ConcurrencyMode::thread_pool:
            return run_thread_pool(count, jobs, task, errors);
#ifdef DEPS_FILTER_WITH_FOLLY
        case ConcurrencyMode::folly_thread_pool:
            return detail::run_folly_thread_pool(count, jobs, task, errors);
        case ConcurrencyMode::folly_future:
            return detail::run_folly_future(count, jobs, task, errors);
#endif
    }
    throw std::logic_error("unhandled concurrency mode");
}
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

void parallel_for_each_index(ConcurrencyMode mode, std::size_t count,
                             std::size_t jobs, const IndexedTask& task)
{
    if (jobs == 0)
    {
        throw std::invalid_argument("run_indexed: jobs must be at least 1");
    }
    if (count == 0)
    {
        return;
    }

    detail::TaskErrors errors(count);
    dispatch(mode, count, jobs, task, errors);

    const auto failed = std::ranges::find_if(errors,
                                             [](const std::exception_ptr& e)
                                             {
                                                 return e != nullptr;
                                             });
    if (failed != errors.end())
    {
        std::rethrow_exception(*failed);
    }
}
}  // namespace deps_filter
