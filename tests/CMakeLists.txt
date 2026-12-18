# Unit tests of deps_filter_core (doctest), run by CTest.
find_package(doctest CONFIG REQUIRED)

add_executable(deps_filter_tests
    main.cpp
    test_support.cpp
    test_concurrency.cpp
    test_filter_rules.cpp
    test_classification.cpp
    test_pom_finder.cpp
    test_pom_parser.cpp
    test_pom_resolver.cpp
    test_report.cpp
    test_scan.cpp
    test_text.cpp)
# xlnt only to read the written report back
target_link_libraries(deps_filter_tests PRIVATE
    deps_filter_core
    doctest::doctest
    xlnt::xlnt)
deps_filter_set_warnings(deps_filter_tests)

add_test(NAME unit_tests COMMAND deps_filter_tests)

# Command line tests: run the deps_filter executable on the trees under
# data/ and check its exit code, its log and the report it writes.
#
#   deps_filter_cli_test(<name> EXIT <code> [REPORT ON|OFF] [LOG]
#                        ARGS <arg>... [EXPECT <regex>...] [REJECT <regex>...])
#
# With LOG the run gets --log-file <out>/run.log and the patterns are
# matched against that file; otherwise against stdout and stderr. Patterns
# must not contain '|'; a path separator is matched as [/\\], since Windows
# logs backslashes.
set(DEPS_FILTER_TEST_DATA "${CMAKE_CURRENT_SOURCE_DIR}/data")
function(deps_filter_cli_test name)
    cmake_parse_arguments(PARSE_ARGV 1 T "LOG" "EXIT;REPORT" "ARGS;EXPECT;REJECT")
    set(out_dir "${CMAKE_CURRENT_BINARY_DIR}/cli/${name}")
    set(args ${T_ARGS})
    set(log "")
    if(T_LOG)
        set(log "${out_dir}/run.log")
        list(APPEND args --log-file "${log}")
    endif()
    list(JOIN args "|" args)
    list(JOIN T_EXPECT "|" expect)
    list(JOIN T_REJECT "|" reject)
    set(report_arg "")
    if(DEFINED T_REPORT)
        set(report_arg "-DREPORT=${T_REPORT}")
    endif()
    add_test(NAME cli_${name}
        COMMAND ${CMAKE_COMMAND}
            "-DEXE=$<TARGET_FILE:deps_filter>"
            "-DARGS=${args}"
            "-DEXIT=${T_EXIT}"
            "-DOUT_DIR=${out_dir}"
            "-DLOG=${log}"
            "-DEXPECT=${expect}"
            "-DREJECT=${reject}"
            ${report_arg}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cli_test.cmake")
endfunction()

set(_data "${DEPS_FILTER_TEST_DATA}")
set(_filter "${_data}/filter.ini")

# usage: help and version exit 0, a bad command line exits 2
deps_filter_cli_test(help EXIT 0 ARGS --help EXPECT "--include" "--log-level")
deps_filter_cli_test(version EXIT 0 ARGS --version
    EXPECT "^deps_filter [0-9]+\\.[0-9]+\\.[0-9]+")
deps_filter_cli_test(unknown_option EXIT 2 ARGS --no-such-option)
deps_filter_cli_test(bad_mode EXIT 2 ARGS --mode nope)
deps_filter_cli_test(zero_jobs EXIT 2 ARGS -j 0)
deps_filter_cli_test(too_many_jobs EXIT 2 ARGS -j 1025)
deps_filter_cli_test(csv_format EXIT 2 ARGS --format csv)
deps_filter_cli_test(bad_log_level EXIT 2 ARGS --log-level loud)

# failure: nothing to work with, exit 1 and no report
deps_filter_cli_test(missing_filter EXIT 1 REPORT OFF LOG
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/missing_filter"
         -f "${_data}/no-such-filter.ini"
    EXPECT "cannot open filter file")
deps_filter_cli_test(missing_input EXIT 1 REPORT OFF LOG
    ARGS -i "${_data}/no-such-dir" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/missing_input"
         -f "${_filter}"
    EXPECT "does not exist or is not a directory")
# a log file the user named must open: here its parent is a file
deps_filter_cli_test(bad_log_file EXIT 1 REPORT OFF
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/bad_log_file"
         -f "${_filter}" --log-file "${_filter}/run.log"
    EXPECT "cannot open log file")

# a rule file in the old word format is rejected line by line
deps_filter_cli_test(old_filter_format EXIT 1 REPORT OFF LOG
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/old_filter_format"
         -f "${_data}/old-filter.ini"
    EXPECT "old-filter\\.ini:2: 'spring' is not groupId:artifactId"
           "old-filter\\.ini:3: 'spring-boot' is not groupId:artifactId"
           "has 2 invalid rules")

# a rule that differs from the pom only in case: warned about, the run
# still succeeds and the dependency stays new
deps_filter_cli_test(rule_case_mismatch EXIT 0 REPORT ON LOG
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/rule_case_mismatch"
         -f "${_data}/case-filter.ini"
    EXPECT "\\[warning\\] .*org\\.springframework:spring-core is new, but rule org\\.Springframework:\\* on line 1 would confirm it if case were ignored"
           "summary: 3 unique dependencies: 3 new, 0 confirmed"
           "summary: 1 filter rules: 1 decided no dependency, 1 dependencies would be decided the other way")

# a clean tree under a non-ASCII path: exit 0, complete report
deps_filter_cli_test(clean EXIT 0 REPORT ON LOG
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/clean"
         -f "${_filter}"
    EXPECT "summary: 2 pom files: 2 read cleanly"
           "summary: 3 unique dependencies: 2 new, 1 confirmed"
           "summary: 1 filter rules: 0 decided no dependency, 0 dependencies would be decided the other way"
           "说明-项目\\.xlsx is complete"
    REJECT "\\[warning\\]" "\\[error\\]")
# option values are case-insensitive
deps_filter_cli_test(clean_upper_case EXIT 0 REPORT ON LOG
    ARGS -i "${_data}/项目" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/clean_upper_case"
         -f "${_filter}" --mode SEQUENTIAL --format XLSX --log-level INFO
    EXPECT "mode=sequential")

# a multi-module tree with an outside parent, properties and a profile:
# the properties are expanded through the parent, one that is defined
# nowhere is warned about and left as written, a module used by another
# module is left out of the report, the run succeeds
deps_filter_cli_test(maven_tree EXIT 0 REPORT ON LOG
    ARGS -i "${_data}/maven" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/maven_tree"
         -f "${_filter}"
    EXPECT "pom\\.xml: parent org\\.springframework\\.boot:spring-boot-starter-parent:3\\.2\\.0 is not among the poms read"
           "\\[warning\\] .*web[/\\\\]pom\\.xml: .*:mystery in dependencies: property undefined\\.group is not defined \\(an outside parent may define it\\)"
           "summary: 3 pom files: 2 read cleanly, 1 read with warnings"
           "summary: parents: 2 found among the poms read, 1 outside them.*4 entries expanded, 1 left as written"
           "com\\.example\\.shop:shop-core is a module of this project \\([^)]*core[/\\\\]pom\\.xml\\)"
           "summary: 4 unique dependencies: 2 new, 2 confirmed. 1 modules of this project left out"
    REJECT "\\[error\\]")

# a tree with a broken pom, a non-pom XML and a warning: exit 3, the report
# is written and the log says what is missing, the same in every mode
set(_modes sequential thread_pool)
if(DEPS_FILTER_WITH_FOLLY)
    list(APPEND _modes folly_thread_pool folly_future)
endif()
foreach(_mode IN LISTS _modes)
    deps_filter_cli_test(partial_${_mode} EXIT 3 REPORT ON LOG
        ARGS -i "${_data}/partial" -o "${CMAKE_CURRENT_BINARY_DIR}/cli/partial_${_mode}"
             -f "${_filter}" --mode ${_mode} -j 4
        EXPECT "summary: 3 pom files: 0 read cleanly, 1 read with warnings \\(1 warnings in all\\), 1 skipped as not a pom, 1 failed"
               "good[/\\\\]pom\\.xml: <dependency> in dependencies without artifactId"
               "checkstyle-pom-rules\\.xml: skipped, not a Maven pom: root element is <settings>"
               "\\[error\\]"
               "broken[/\\\\]pom\\.xml: cannot read: XML parse error"
               "not in the report: [^(]*broken[/\\\\]pom\\.xml \\("
               "is incomplete: 1 pom files could not be read, 0 places not searched"
               "rule org\\.springframework\\*:\\* on line 2 decided no dependency")
endforeach()
