#include "core/scan.h"

#include "core/common/text.h"
#include "core/report/report.h"

#include <chrono>
#include <spdlog/spdlog.h>

namespace deps_filter
{
namespace
{
/* Milliseconds since construction or the previous lap(). */
class Stopwatch
{
    public:
        long long lap()
        {
            const auto now = std::chrono::steady_clock::now();
            const auto ms =
                std::chrono::duration_cast< std::chrono::milliseconds >(now -
                                                                        last_);
            last_ = now;
            return static_cast< long long >(ms.count());
        }

    private:
        std::chrono::steady_clock::time_point last_ {
            std::chrono::steady_clock::now()};
};

/* How many failed files the closing list names before it stops. */
constexpr std::size_t max_listed_failures = 20;
}  // namespace

ProjectScan scan_project(const ScanRequest& request)
{
    ProjectScan scan;
    Stopwatch   total;
    Stopwatch   clock;

    // read the rules first: a bad filter file should fail before any work
    scan.rules      = load_filter_rules(request.filter);
    scan.discovery  = find_pom_files(request.include);
    scan.times.walk = clock.lap();
    if (scan.discovery.files.empty())
    {
        spdlog::warn("no pom files found under {}", to_utf8(request.include));
    }

    scan.poms = parse_poms(scan.discovery.files, request.mode, request.jobs);
    // parents and ${...} need every pom, so this comes after the parallel
    // read, on this thread
    scan.inheritance = resolve_maven_inheritance(scan.poms);
    scan.times.read  = clock.lap();
    // one warning/error line per problem, in file order, after the parallel
    // read: the log is the same whatever the mode and job count
    log_pom_diagnostics(scan.poms);
    scan.outcomes = count_pom_outcomes(scan.poms);

    scan.coordinates    = unique_coordinates(scan.poms);
    scan.own_modules    = remove_own_modules(scan.coordinates, scan.poms);
    scan.origins        = origins_by_coordinate(scan.poms);
    scan.classification = classify(scan.coordinates, scan.rules);
    scan.audit          = audit_rules(scan.rules, scan.coordinates);
    scan.times.classify = clock.lap();

    scan.report       = write_report(scan.classification, scan.origins,
                                     request.include, request.output, request.format);
    scan.times.report = clock.lap();
    scan.times.total  = total.lap();
    return scan;
}

void log_scan_summary(const ProjectScan& scan)
{
    const PomReadSummary& read     = scan.outcomes;
    const ResolveSummary& resolved = scan.inheritance;
    const StageTimes&     times    = scan.times;
    spdlog::info("summary: {} pom files: {} read cleanly, {} read with "
                 "warnings ({} warnings in all), {} skipped as not a pom, "
                 "{} failed; {} places not searched",
                 read.files, read.clean, read.with_warnings, read.warnings,
                 read.not_a_pom, read.failed, scan.discovery.errors.size());
    spdlog::info("summary: parents: {} found among the poms read, {} "
                 "outside them; ${{...}}: {} entries expanded, {} left as "
                 "written",
                 resolved.local_parents, resolved.external_parents,
                 resolved.expanded_entries, resolved.unexpanded_entries);
    spdlog::info("summary: {} unique dependencies: {} new, {} confirmed; "
                 "{} modules of this project left out",
                 scan.coordinates.size(), scan.classification.unknown.size(),
                 scan.classification.confirmed.size(), scan.own_modules.size());
    spdlog::info("summary: {} filter rules: {} decided no dependency, {} "
                 "dependencies would be decided the other way if case were "
                 "ignored",
                 scan.rules.size(), scan.audit.unused, scan.audit.case_only);
    spdlog::info("summary: {} ms in all: rules and directory walk {} ms, "
                 "reading and resolving {} ms, merging and filtering {} ms, "
                 "report {} ms",
                 times.total, times.walk, times.read, times.classify,
                 times.report);
}

void log_scan_outcome(const ProjectScan& scan)
{
    if (scan.complete())
    {
        spdlog::info("report {} is complete", to_utf8(scan.report));
        return;
    }

    // repeat what is missing at the end, where it is seen; the full reasons
    // are above, at the files themselves
    std::size_t listed = 0;
    std::size_t failed = 0;
    for (const PomFile& pom : scan.poms)
    {
        if (!pom.failed())
        {
            continue;
        }
        ++failed;
        if (listed < max_listed_failures)
        {
            ++listed;
            spdlog::warn("not in the report: {} ({})", to_utf8(pom.file),
                         pom.error);
        }
    }
    if (failed > listed)
    {
        spdlog::warn("not in the report: {} more pom files, see the errors "
                     "above",
                     failed - listed);
    }
    for (const auto& error : scan.discovery.errors)
    {
        spdlog::warn("not searched: {}", error);
    }
    spdlog::warn("report {} is incomplete: {} pom files could not be read, "
                 "{} places not searched",
                 to_utf8(scan.report), scan.outcomes.failed,
                 scan.discovery.errors.size());
}
}  // namespace deps_filter
