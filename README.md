# deps_filter

Collects the Maven dependencies and plugins declared in every pom file under a
directory and splits them, by the rules in `filter.ini`, into dependencies the
unified technology stack already covers ("confirmed") and new ones that need a
compliance note. The result is an xlsx report.

## Build

Dependencies come from vcpkg (manifest mode, `vcpkg.json`); set `VCPKG_ROOT`.
They are pugixml, spdlog, fmt, CLI11 and xlnt; folly only with the `folly`
feature. A C++20 compiler is required: Visual Studio 2022 on Windows; on Linux it
is built with GCC 13 and Clang 18.

```sh
# Windows, Visual Studio 2022
cmake --preset windows-msvc
cmake --build --preset windows-msvc-release

# Windows, with the folly comparison backends
cmake --preset windows-msvc-folly
cmake --build --preset windows-msvc-folly-release

# Linux / macOS
cmake --preset unix-release
cmake --build --preset unix-release
```

CMake options: `DEPS_FILTER_WITH_FOLLY` (default OFF) adds the
`folly_thread_pool` and `folly_future` modes; `DEPS_FILTER_WARNINGS_AS_ERRORS`
(default OFF); `DEPS_FILTER_BUILD_TESTS` (default ON when deps_filter is the
top-level project).

## Tests

The unit tests use doctest, which vcpkg installs through the `tests`
feature, on by default. Next to them, the `cli_*` tests run the built
`deps_filter` on the projects under `tests/data/` and check its exit code,
its log and the report it writes (`tests/cli_test.cmake`). All of them run
with CTest:

```sh
ctest --preset windows-msvc-release   # or unix-release
```

To build without the tests (and without doctest), configure with
`-DDEPS_FILTER_BUILD_TESTS=OFF -DVCPKG_MANIFEST_NO_DEFAULT_FEATURES=ON`.
The test that takes a directory's permissions away runs only on Linux and
macOS, and only as a non-root user.

### Continuous integration

`.github/workflows/ci.yml` builds and runs the tests on Windows (MSVC),
Linux (GCC and Clang, warnings as errors) and macOS (Apple Clang), and
runs them again on Linux under AddressSanitizer with UBSan and under
ThreadSanitizer. The build with the folly backends takes long, so it runs
only when started by hand (Actions, Run workflow) or once a week.

## Usage

```sh
deps_filter --include D:\code\shop --filter filter.ini --output D:\reports
```

| option | default | meaning |
| --- | --- | --- |
| `-i, --include` | current directory | directory searched recursively for pom files |
| `-o, --output` | the include directory | directory the report is written to |
| `-f, --filter` | `filter.ini` | rule file, see [Filter rules](#filter-rules) |
| `--format` | `xlsx` | report format (only xlsx for now) |
| `--mode` | `thread_pool` | `sequential`, `thread_pool` (standard library), and with folly `folly_thread_pool`, `folly_future` |
| `-j, --jobs` | hardware threads | worker threads for the concurrent modes, 1 to 1024 |
| `--log-file` | `filter.log` | log file, rotated at 1 MiB, 3 files kept; missing directories are created |
| `--log-level` | `info` | `trace` … `critical`, `off` |
| `--version` | | print the version and exit |

`--format`, `--mode` and `--log-level` values are case-insensitive. On
Windows the command line is read as Unicode, so paths in any language work
regardless of the system code page.

The report is `统一技术栈使用情况说明-<project>.xlsx`, `<project>` being the
last component of the include directory. Its first sheet lists the new
dependencies with empty `符合性说明` and `检查结果` columns to fill in; the
second lists the confirmed ones, each with the rule that confirmed it
(`匹配规则`). The last column of both, `来源`, says where each dependency
was declared, over all poms: `dependencies`, `dependencyManagement`,
`plugins`, `pluginManagement`, or `profile:<id>/<section>` inside a
profile. Every profile is read, active or not, since which one is active
is only known when Maven runs; a `dependencyManagement`-only entry may
never be used. Directories `target`, `node_modules`,
`.git`, `.svn`, `.hg`, `.idea`, `.gradle` are not searched.

### Parents and properties

Coordinates are read the way Maven would read them, from the poms under
the include directory alone: no local repository (`~/.m2`) and no network,
so the same tree gives the same report on every machine.

- **Parent.** Looked for first at `<relativePath>` (default `../pom.xml`; a
  directory means its `pom.xml`) and taken when that pom has the parent's
  groupId:artifactId; otherwise among all poms read, by groupId:artifactId,
  the one with the parent's version first. A parent that is not among them,
  such as `spring-boot-starter-parent`, is logged at info: what it defines
  is unknown. A module without its own groupId takes the parent's.
- **Properties.** `<properties>` are inherited down the parents, a child's
  value winning. `${...}` in a groupId or artifactId is expanded with
  `project.groupId`, `project.artifactId`, `project.version` (also the old
  `pom.*` names), `project.parent.*` and `parent.*`, then the properties of
  the profile the entry is in, then the inherited properties. Values that
  refer to other properties are expanded too. `env.*`, system properties
  and `settings.xml` are not read.
- **What cannot be expanded** stays as written, with a warning naming the
  file, the entry and the property, and a hint when an outside parent may
  define it. No rule can match `${`, so such a dependency stays new: it is
  checked by hand rather than confirmed by mistake. Properties that refer
  to each other in a loop, and parents that lead back to a pom, are warned
  about too.

- **The project's own modules.** A dependency that is one of the poms
  read (after inheriting and expanding its groupId), such as a web module
  using the core module, is not third-party code: it is left out of the
  report, with an info line naming its pom.

The summary counts the parents found in the tree and outside it, the
entries whose `${...}` were expanded or left as written, and the modules
left out. Versions are not
in the report or the rules yet.

### Filter rules

A dependency in the report is *confirmed* when a rule in the filter file
allows it, and *new* otherwise. One rule per line; `#` starts a comment,
also after a rule, and blank lines are ignored.

```ini
org.springframework.boot:spring-boot-starter-web   # one artifact
org.springframework.boot:*                         # a whole group
org.springframework*:*                             # a group and its subgroups
org.apache.commons:*
!org.apache.commons:commons-collections*           # take some back out
```

- A rule is `groupId:artifactId`. In either part `*` stands for any run of
  characters, none included; every other character stands for itself.
- A rule starting with `!` is an exclusion. The last rule that matches a
  dependency decides it, as in `.gitignore`: confirmed if that rule is not an
  exclusion, new if it is or if no rule matches.
- Matching is case-sensitive, as Maven coordinates are.
- A `<plugin>` without a `<groupId>` has Maven's default
  `org.apache.maven.plugins`.
- Every line that is not a valid rule is logged with its line number and the
  run stops with exit code `1` before any pom is read. That includes the
  word rules of earlier versions (`spring`, `spring-boot`), which matched
  any artifactId sharing a word and so allowed far too much; they cannot be
  converted automatically, since they say nothing about the groupId. A rule
  that repeats an earlier one is logged as a warning.
- After filtering, each rule that decided no dependency is logged (info: it
  matched nothing here, or a later rule always overrode it), and each
  dependency that would be decided the other way if case were ignored is
  logged as a warning, since that is usually a typo in the rule file. The
  summary gives both counts.

Exit codes: `0` report written and every pom read; `1` failure, no report;
`2` bad command line; `3` report written but incomplete: some pom files could not be read, or some
place under the include directory could not be searched: a directory that
cannot be opened (no permission, say), an entry whose type cannot be read, a
link named like a pom that leads nowhere (see the log). Such a place is
logged and the walk goes on with the rest. Links to directories are not
followed.

A file whose name looks like a pom but whose root element is not `<project>`
(say `checkstyle-pom-rules.xml`) is skipped with a warning and does not make
the report incomplete. Warnings and errors about pom files are logged in file
order once all files are read, so the log is the same for every `--mode` and
`-j`. The run ends with a summary: files read cleanly, with warnings, skipped,
failed; unique, new and confirmed dependencies; and, if the report is
incomplete, the files missing from it. It also gives the time spent in each
phase.

A log file named with `--log-file` must open, or the run stops with exit
code 1. If the default `filter.log` cannot be opened (a read-only current
directory, say), the run goes on and logs to the console only, with a
warning.

## Source layout

| path | content |
| --- | --- |
| `src/core/common/` | shared plumbing that knows nothing about Maven |
| `src/core/common/text.*` | ASCII case mapping, trimming, UTF-8 path conversion |
| `src/core/common/logging.*` | async console + rotating file logger (spdlog default logger) |
| `src/core/common/concurrency.*` | `--mode` names and the backends (`parallel_for_each_index`) |
| `src/core/common/folly_backend.cpp` | the folly backends, only with `DEPS_FILTER_WITH_FOLLY` |
| `src/core/model/types.*` | `Coordinate`, `Declaration`, `Origin`, `PomModel`, `PomFile`, `Classification` |
| `src/core/maven/pom_finder.*` | directory walk, which files count as poms |
| `src/core/maven/pom_parser.*` | parsing one pom, parsing all of them, unique coordinates |
| `src/core/maven/pom_resolver.*` | parents and `${...}` properties over the poms parsed |
| `src/core/rules/filter_rules.*` | `filter.ini` and matching one coordinate |
| `src/core/rules/classification.*` | `classify` (unknown / confirmed) and the rule audit |
| `src/core/report/report.*` | report file name and the xlsx writer |
| `src/core/scan.*` | `scan_project`: every stage of one run in order, and the summary lines |
| `src/app/` | command line and `main`: options, logging, then `scan_project` |
| `tests/` | doctest unit tests of the core library; `cli_test.cmake` and `data/` for the command-line tests |
| `.github/` | CI workflow and the action that sets up vcpkg |

Everything in `src/core` is built as the static library `deps_filter_core`
in namespace `deps_filter`; the executable only adds the command line.
