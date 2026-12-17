#include "core/filter_rules.h"

#include "core/text.h"

#include <algorithm>
#include <boost/algorithm/string.hpp>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <string_view>

namespace deps_filter
{
FilterRules load_filter_rules(const std::filesystem::path& filter_file)
{
    std::ifstream in(filter_file);
    if (!in)
    {
        throw std::runtime_error("cannot open filter file " +
                                 to_utf8(filter_file));
    }

    FilterRules rules;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(in, line))
    {
        ++line_number;
        std::string rule = trim(line);
        if (line_number == 1 && rule.starts_with("\xEF\xBB\xBF"))
        {
            rule = trim(std::string_view(rule).substr(3));  // UTF-8 BOM
        }
        if (rule.empty() || rule.front() == '#')
        {
            continue;
        }
        rules.push_back(to_lower(std::move(rule)));
    }
    if (in.bad())
    {
        throw std::runtime_error("error while reading filter file " +
                                 to_utf8(filter_file));
    }

    if (rules.empty())
    {
        spdlog::warn("filter file {} has no rules; every dependency will be "
                     "reported as new",
                     to_utf8(filter_file));
    }
    spdlog::info("loaded {} filter rules from {}", rules.size(),
                 to_utf8(filter_file));
    return rules;
}

std::set< std::string > split_words(const std::string& text)
{
    std::vector< std::string > words;
    boost::split(words, text, boost::is_any_of("- "), boost::token_compress_on);
    std::set< std::string > result;
    for (auto& word : words)
    {
        if (!word.empty())
        {
            result.insert(to_lower(std::move(word)));
        }
    }
    return result;
}

bool matches_rule(const std::string& artifact_id, const std::string& rule)
{
    const std::set< std::string > artifact_words = split_words(artifact_id);
    const std::set< std::string > rule_words     = split_words(rule);
    std::vector< std::string >    common;
    std::ranges::set_intersection(artifact_words, rule_words,
                                  std::back_inserter(common));
    return !common.empty();
}

FilteredDependencies filter_dependencies(const DependencyList& dependencies,
                                         const FilterRules&    rules)
{
    FilteredDependencies result;
    std::ranges::partition_copy(
        dependencies, std::back_inserter(result.new_deps),
        std::back_inserter(result.confirmed_deps),
        [&rules](const Dependency& dep)
        {
            return !std::ranges::any_of(rules,
                                        [&dep](const std::string& rule)
                                        {
                                            return matches_rule(dep.artifact_id,
                                                                rule);
                                        });
        });
    spdlog::info("{} new dependencies, {} confirmed by filter rules",
                 result.new_deps.size(), result.confirmed_deps.size());
    return result;
}
}  // namespace deps_filter
