// One run of deps_filter over a source tree, stage by stage.
#pragma once

#include "core/common/concurrency.h"
#include "core/maven/pom_finder.h"
#include "core/maven/pom_parser.h"
#include "core/maven/pom_resolver.h"
#include "core/model/types.h"
#include "core/rules/classification.h"
#include "core/rules/filter_rules.h"

#include <cstddef>
#include <filesystem>
#include <string>

namespace deps_filter
{
/* What to scan and where the report goes. */
struct ScanRequest
{
        std::filesystem::path include;  // the source tree to search
        std::filesystem::path filter;   // the filter rules file
        std::filesystem::path output;   // the report directory
        std::string           format {"xlsx"};
        ConcurrencyMode       mode {ConcurrencyMode::sequential};
        std::size_t           jobs {1};
};

/* Milliseconds each stage took. */
struct StageTimes
{
        long long walk {};      // loading the rules and the directory walk
        long long read {};      // reading and resolving the poms
        long long classify {};  // merging, classifying and auditing
        long long report {};    // writing the report
        long long total {};
};

/*
 * Everything a scan found, stage by stage. Kept whole so the caller can
 * log a summary, and tests can check any stage, without running it again.
 */
struct ProjectScan
{
        FilterRules    rules;
        PomDiscovery   discovery;
        PomFileList    poms;  // in discovery order, resolved
        ResolveSummary inheritance;
        PomReadSummary outcomes;
        // unique coordinates over all poms, the project's own modules taken
        // out; what the rules classify
        CoordinateList        coordinates;
        CoordinateList        own_modules;  // taken out of coordinates
        OriginIndex           origins;
        Classification        classification;
        RuleAudit             audit;
        std::filesystem::path report;
        StageTimes            times;

        /* No pom failed and every directory was searched: the report holds
         * every dependency of the tree. */
        bool complete() const
        {
            return outcomes.failed == 0 && discovery.errors.empty();
        }
};

/*
 * Run every stage in order: load the rules, find the poms, parse them (in
 * parallel by request.mode), resolve Maven inheritance, log what each pom
 * reported, merge and classify the coordinates, audit the rules, and write
 * the report. Each stage logs as it goes, so the log reads the same as the
 * stages run. Throws what a stage throws: a bad rules file, an unwritable
 * report.
 */
ProjectScan scan_project(const ScanRequest& request);

/* The "summary:" lines: counts per stage and the time each took. */
void log_scan_summary(const ProjectScan& scan);

/* The closing lines: whether the report is complete, and if not, which
 * files and places are missing from it. */
void log_scan_outcome(const ProjectScan& scan);
}  // namespace deps_filter
