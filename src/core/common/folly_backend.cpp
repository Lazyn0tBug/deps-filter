// The folly backends, kept as a comparison for the standard-library
// thread_pool. Compiled only with DEPS_FILTER_WITH_FOLLY; this is the only
// file that includes folly.

#include "core/common/concurrency_detail.h"

#include <folly/executors/CPUThreadPoolExecutor.h>
#include <folly/futures/Future.h>
#include <folly/logging/Init.h>
#include <utility>

// folly only logs its own internals; deps_filter logs through spdlog
FOLLY_INIT_LOGGING_CONFIG(".=WARNING,folly=WARNING");

namespace deps_filter::detail
{
void run_folly_thread_pool(std::size_t count, std::size_t jobs,
                           const IndexedTask& task, TaskErrors& errors)
{
    folly::CPUThreadPoolExecutor pool(jobs);
    for (std::size_t i = 0; i < count; ++i)
    {
        pool.add(
            [&task, &errors, i]
            {
                run_guarded(task, i, errors);
            });
    }
    pool.join();
}

void run_folly_future(std::size_t count, std::size_t jobs,
                      const IndexedTask& task, TaskErrors& errors)
{
    folly::CPUThreadPoolExecutor                    pool(jobs);
    std::vector< folly::SemiFuture< folly::Unit > > futures;
    futures.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        // the task's own exception becomes the future's exception here,
        // instead of being caught inside, to exercise folly's error path
        futures.push_back(folly::via(&pool,
                                     [&task, i]
                                     {
                                         task(i);
                                     })
                              .semi());
    }

    // collectAll keeps every Try: one failed task never drops the others
    std::vector< folly::Try< folly::Unit > > tries =
        folly::collectAll(std::move(futures)).get();
    for (std::size_t i = 0; i < tries.size(); ++i)
    {
        if (tries[i].hasException())
        {
            errors[i] = tries[i].exception().to_exception_ptr();
        }
    }
}
}  // namespace deps_filter::detail
