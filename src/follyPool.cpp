/*
 * =====================================================================================
 *
 *       Filename:  follyPool.cpp
 *
 *    Description:  
 *
 *        Version:  1.0
 *        Created:  2023/11/29 1:13:11
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#include "spdlog/sinks/stdout_color_sinks.h"

#include <array>
#include <exception>
#include <filesystem>
#include <folly/MPMCQueue.h>
#include <folly/concurrency/ConcurrentHashMap.h>
#include <folly/concurrency/UnboundedQueue.h>
#include <folly/executors/CPUThreadPoolExecutor.h>
#include <folly/futures/Future.h>
#include <folly/logging/Init.h>
#include <folly/logging/xlog.h>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <ranges>
#include <spdlog/spdlog.h>
#include <string>
#include <typeinfo>
#include <vector>

extern std::shared_ptr< spdlog::logger > logger =
    spdlog::stdout_color_mt("deps-filter-logger");

template < typename T, bool MayBlock >
using UMPSC = folly::UMPSCQueue< T, MayBlock >;

int current = 0;

int UniqueNumber()
{
    return ++current;
}

folly::ConcurrentHashMap< int64_t, int64_t > ahm(128);

UMPSC< std::pair< int64_t, int64_t >, false > umpsc_queue;

FOLLY_INIT_LOGGING_CONFIG(
    ".=WARNING,folly=INFO; default:async=true,sync_level=WARNING");

unsigned int rand_sample()
{
    return 0;
}

std::pair< int, int > processFile(int num)  // std::mutex& mapMutex)
{
    // Obtain file size
    // unsigned int fileSize = static_cast<unsigned int>(std::filesystem::file_size(filename));
    std::random_device              rd;
    std::mt19937                    gen(rd());
    std::uniform_int_distribution<> distrib(1, 999);
    unsigned int                    rand = distrib(gen);

    XLOGF(INFO, "ExampleObject({}) constructed at {}", num, rand);
    // Add to the map with lock_guard for thread safety
    // std::lock_guard< std::mutex > lock(mapMutex);
    // ahm.insert(std::make_pair(num, rand));
    // umpsc_queue.enqueue(std::make_pair(num, rand));
    return std::make_pair(num, rand);
}

int processNum()
{
    std::random_device              rd;
    std::mt19937                    gen(rd());
    std::uniform_int_distribution<> distrib(1, 999);

    return distrib(gen);
}

int main()
{
    logger->set_pattern("[%H:%M:%S %z] [%n] [%^---%L---%$] [thread %t] %v");
    // auto config = folly::parseLogConfig("INFO:default:x; default=stream:stream=stderr; x=file:path=./x.log`");
    // Create a vector of file names
    std::vector< int > fileList(9);
    std::generate_n(fileList.begin(), 9, UniqueNumber);
    // auto fileList=std::ranges::to<std::vector>(std::ranges::iota_view(0, 8));

    // Create a map to store file name and size
    std::map< int, unsigned int > fileMap;
    std::mutex                    mapMutex;  // Mutex for protecting the map

    // Create a thread pool with Folly ThreadPoolExecutor
    folly::CPUThreadPoolExecutor threadPool(4);  // for example, using 4 threads
    std::vector< folly::SemiFuture< std::pair< int, int > > > futures;

    for (const auto& file : fileList)
    {
        futures.push_back(folly::makeSemiFuture()
                              .via(&threadPool)
                              .thenTry(
                                  [&](auto)
                                  {
                                  throw std::runtime_error("oh no");
                                      return processFile(file);
                                  }).thenError(folly::tag_t<std::runtime_error>{}, [](auto const& e)));
    }

  ///   makeFuture()
  ///     .thenTry([] {
  ///       throw std::runtime_error("oh no!");
  ///       return 42;
  ///     })
  ///     .thenError(folly::tag_t<std::runtime_error>{}, [] (auto const& e) {
  ///       LOG(INFO) << "std::runtime_error: " << e.what();
  ///       return -1; // or makeFuture<int>(-1) or makeSemiFuture<int>(-1)

    folly::collectAll(futures)
        .via(&threadPool)
        .thenValue(
            [&](std::vector< folly::Try< std::pair< int, int > > >&&
                   try_dependencies)
            {
                for (auto dependency : try_dependencies)
                {
                    if (dependency.hasException())
                    {
                        std::cout << "exception" << std::endl;
                    } else
                    {
    std::lock_guard< std::mutex > lock(mapMutex);
                        ahm.insert(dependency.value());
                        std::cout << "dependency's type is " << typeid(dependency).name() << std::endl;
                    }
                }
                        std::cout << "try_dependencies's type is " << typeid(try_dependencies).name() << std::endl;
            }).wait();
    // futures.push_back(folly::SemiFuture().via(thread_pool).thenValue([&](auto) {
    // futures.push_back(folly::makeSemiFuture());
    // Process each file using the thread pool
    // for (const auto& file : fileList)
    // {
    //     threadPool.add(
    //         [&file, &mapMutex]
    //         {
    //             processFile(file, mapMutex);
    //         });
    // }

    // // Wait for all tasks to complete
    // threadPool.join();

    // Print the file name and size from the map
    for (const auto [key, value] : ahm)
    {
        std::cout << "File: " << key << ", Size: " << value << " bytes"
                  << std::endl;
        XLOGF(INFO, "File is {}, Size is {} bytes", key, value);
    }
    logger->debug("extract {} dependencies", ahm.size());

    return 0;
}

// https://zhuanlan.zhihu.com/p/553311880
// https://engineering.fb.com/2015/06/19/developer-tools/futures-for-c-11-at-facebook/
//       https://instagram-engineering.com/c-futures-at-instagram-9628ff634f49
// https://developers.facebook.com/blog/post/2021/09/16/async-stack-traces-folly-Introduction/
// https://codereview.stackexchange.com/questions/203838/collecting-follyfutures-with-an-associated-value
// https://developers.facebook.com/search/?q=folly
// https://www.cnblogs.com/lenmom/p/9359268.html
// https://my.oschina.net/fileoptions/blog/881798
// https://www.coder.work/article/30227
