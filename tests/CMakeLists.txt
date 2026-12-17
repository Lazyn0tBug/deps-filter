# Unit tests of deps_filter_core (doctest), run by CTest.
find_package(doctest CONFIG REQUIRED)

add_executable(deps_filter_tests
    main.cpp
    test_support.cpp
    test_concurrency.cpp
    test_filter_rules.cpp
    test_pom_finder.cpp
    test_pom_reader.cpp
    test_report.cpp
    test_text.cpp)
# xlnt only to read the written report back
target_link_libraries(deps_filter_tests PRIVATE
    deps_filter_core
    doctest::doctest
    xlnt::xlnt)
deps_filter_set_warnings(deps_filter_tests)

add_test(NAME unit_tests COMMAND deps_filter_tests)
