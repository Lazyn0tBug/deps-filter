// Entry point of the unit tests: doctest's main, with the library's logging
// silenced so the test output shows only the tests.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include <spdlog/spdlog.h>

int main(int argc, char** argv)
{
    spdlog::set_level(spdlog::level::off);
    return doctest::Context(argc, argv).run();
}
