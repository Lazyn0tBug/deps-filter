#include "core/common/concurrency.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <doctest/doctest.h>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace deps_filter;

TEST_CASE("mode names parse back to the same mode")
{
    const auto names = concurrency_mode_names();
    REQUIRE_FALSE(names.empty());
    for (const auto name : names)
    {
        const auto mode = parse_concurrency_mode(name);
        REQUIRE(mode.has_value());
        CHECK(to_string(*mode) == name);
    }
    CHECK_FALSE(parse_concurrency_mode("boost_thread_pool").has_value());
    CHECK_FALSE(parse_concurrency_mode("").has_value());
    // parsing is strict; the command line lower-cases before parsing
    CHECK_FALSE(parse_concurrency_mode("SEQUENTIAL").has_value());
}

TEST_CASE("parallel_for_each_index calls every index exactly once, in "
          "every mode")
{
    for (const auto name : concurrency_mode_names())
    {
        const ConcurrencyMode mode = *parse_concurrency_mode(name);
        for (const std::size_t jobs : {1U, 2U, 7U, 64U})
        {
            for (const std::size_t count : {0U, 1U, 5U, 1000U})
            {
                CAPTURE(name);
                CAPTURE(jobs);
                CAPTURE(count);
                std::vector< std::atomic< int > > calls(count);
                std::vector< std::size_t >        written(count, 0);
                parallel_for_each_index(mode, count, jobs,
                                        [&](std::size_t i)
                                        {
                                            ++calls[i];
                                            // own slot only
                                            written[i] = i * 2;
                                        });
                for (std::size_t i = 0; i < count; ++i)
                {
                    CHECK(calls[i] == 1);
                    CHECK(written[i] == i * 2);
                }
            }
        }
    }
}

TEST_CASE("parallel_for_each_index never runs more than `jobs` tasks at once")
{
    for (const auto name : concurrency_mode_names())
    {
        const ConcurrencyMode mode = *parse_concurrency_mode(name);
        for (const std::size_t jobs : {1U, 3U})
        {
            CAPTURE(name);
            CAPTURE(jobs);
            std::atomic< int > running {0};
            std::atomic< int > peak {0};
            parallel_for_each_index(
                mode, 60, jobs,
                [&](std::size_t)
                {
                    const int now  = ++running;
                    int       seen = peak.load();
                    while (now > seen && !peak.compare_exchange_weak(seen, now))
                    {}
                    std::this_thread::sleep_for(std::chrono::microseconds(200));
                    --running;
                });
            CHECK(peak.load() >= 1);
            CHECK(peak.load() <= static_cast< int >(jobs));
        }
    }
}

TEST_CASE("parallel_for_each_index rethrows the lowest failing index "
          "after all ran")
{
    for (const auto name : concurrency_mode_names())
    {
        const ConcurrencyMode mode = *parse_concurrency_mode(name);
        for (const std::size_t jobs : {1U, 4U})
        {
            CAPTURE(name);
            CAPTURE(jobs);
            std::vector< std::atomic< int > > calls(100);
            std::string                       message;
            try
            {
                parallel_for_each_index(mode, calls.size(), jobs,
                                        [&](std::size_t i)
                                        {
                                            ++calls[i];
                                            if (i == 70 || i == 30 || i == 99)
                                            {
                                                throw std::runtime_error(
                                                    "bad " + std::to_string(i));
                                            }
                                        });
            } catch (const std::runtime_error& e)
            {
                message = e.what();
            }
            CHECK(message == "bad 30");
            CHECK(std::ranges::all_of(calls, [](const auto& c)
                                      { return c == 1; }));
        }
    }
}

TEST_CASE("parallel_for_each_index rejects zero jobs")
{
    for (const auto name : concurrency_mode_names())
    {
        CAPTURE(name);
        CHECK_THROWS_AS(parallel_for_each_index(*parse_concurrency_mode(name),
                                                3, 0, [](std::size_t) {}),
                        std::invalid_argument);
    }
}
