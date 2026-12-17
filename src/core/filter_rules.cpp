#include "core/filter_rules.h"

#include "core/text.h"

#include <algorithm>
#include <fmt/format.h>
#include <fstream>
#include <iterator>
#include <map>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <tuple>

namespace deps_filter
{
namespace
{
/* Characters Maven allows in a groupId or artifactId, plus the wildcard. */
bool is_pattern_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' ||
           c == '*';
}

void check_part(std::string_view part, std::string_view what)
{
    if (part.empty())
    {
        throw std::invalid_argument(fmt::format("empty {}", what));
    }
    const auto bad = std::ranges::find_if_not(part, is_pattern_char);
    if (bad != part.end())
    {
        const auto byte = static_cast< unsigned char >(*bad);
        throw std::invalid_argument(
            byte >= 0x20 && byte < 0x7F
                ? fmt::format("'{}' cannot be in the {}", *bad, what)
                : fmt::format("byte 0x{:02X} cannot be in the {}", byte, what));
    }
}
}  // namespace

std::string FilterRule::to_string() const
{
    return (exclude ? "!" : "") + group + ':' + artifact;
}

FilterRule parse_filter_rule(std::string_view text, std::size_t line)
{
    FilterRule rule;
    rule.line = line;
    if (text.starts_with('!'))
    {
        rule.exclude = true;
        text.remove_prefix(1);
    }

    const std::size_t colon = text.find(':');
    if (colon == std::string_view::npos)
    {
        throw std::invalid_argument(fmt::format(
            "'{}' is not groupId:artifactId; rules no longer match words of "
            "the artifactId: write for example "
            "org.springframework:spring-core for one artifact, or "
            "org.springframework*:* for a group and its subgroups",
            text));
    }
    if (text.find(':', colon + 1) != std::string_view::npos)
    {
        throw std::invalid_argument(
            fmt::format("'{}' has more than one ':'; a rule is "
                        "groupId:artifactId, versions are not supported",
                        text));
    }
    const std::string_view group    = text.substr(0, colon);
    const std::string_view artifact = text.substr(colon + 1);
    check_part(group, "groupId");
    check_part(artifact, "artifactId");
    rule.group    = group;
    rule.artifact = artifact;
    return rule;
}

FilterRules load_filter_rules(const std::filesystem::path& filter_file)
{
    const std::string name = to_utf8(filter_file);
    std::ifstream     in(filter_file);
    if (!in)
    {
        throw std::runtime_error(
            fmt::format("cannot open filter file {}", name));
    }

    FilterRules rules;
    std::size_t invalid = 0;
    // (exclude, group, artifact) -> first line, to find repeated rules
    std::map< std::tuple< bool, std::string, std::string >, std::size_t >
                seen;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(in, line))
    {
        ++line_number;
        std::string text = trim(line);
        if (line_number == 1 && text.starts_with("\xEF\xBB\xBF"))
        {
            text = trim(std::string_view(text).substr(3));  // UTF-8 BOM
        }
        // '#' starts a comment, also after a rule: it cannot be in a
        // coordinate
        if (const auto hash = text.find('#'); hash != std::string::npos)
        {
            text = trim(std::string_view(text).substr(0, hash));
        }
        if (text.empty())
        {
            continue;
        }
        try
        {
            FilterRule rule = parse_filter_rule(text, line_number);
            const auto [first, inserted] = seen.try_emplace(
                {rule.exclude, rule.group, rule.artifact}, line_number);
            if (!inserted)
            {
                spdlog::warn("{}:{}: rule {} repeats line {}", name,
                             line_number, rule.to_string(), first->second);
            }
            rules.push_back(std::move(rule));
        } catch (const std::invalid_argument& e)
        {
            ++invalid;
            spdlog::error("{}:{}: {}", name, line_number, e.what());
        }
    }
    if (in.bad())
    {
        throw std::runtime_error(
            fmt::format("error while reading filter file {}", name));
    }
    if (invalid > 0)
    {
        throw std::runtime_error(fmt::format(
            "filter file {} has {} invalid rules (see the errors above)", name,
            invalid));
    }

    if (rules.empty())
    {
        spdlog::warn("filter file {} has no rules; every dependency will be "
                     "reported as new",
                     name);
    }
    spdlog::info("loaded {} filter rules ({} exclusions) from {}",
                 rules.size(),
                 std::ranges::count_if(rules, &FilterRule::exclude), name);
    return rules;
}

bool glob_match(std::string_view pattern, std::string_view text)
{
    // Greedy match with backtracking to the last '*': linear in practice,
    // O(pattern * text) at worst, with no recursion.
    std::size_t p = 0, t = 0;
    std::size_t star = std::string_view::npos, star_text = 0;
    while (t < text.size())
    {
        if (p < pattern.size() && pattern[p] == '*')
        {
            star      = p++;
            star_text = t;
        } else if (p < pattern.size() && pattern[p] == text[t])
        {
            ++p;
            ++t;
        } else if (star != std::string_view::npos)
        {
            p = star + 1;
            t = ++star_text;
        } else
        {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*')
    {
        ++p;
    }
    return p == pattern.size();
}

bool rule_matches(const FilterRule& rule, const Dependency& dependency)
{
    return glob_match(rule.group, dependency.group_id) &&
           glob_match(rule.artifact, dependency.artifact_id);
}

const FilterRule* deciding_rule(const FilterRules& rules,
                                const Dependency&  dependency)
{
    const auto last = std::ranges::find_if(
        rules.rbegin(), rules.rend(), [&dependency](const FilterRule& rule)
        { return rule_matches(rule, dependency); });
    return last == rules.rend() ? nullptr : &*last;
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
            const FilterRule* rule = deciding_rule(rules, dep);
            return rule == nullptr || rule->exclude;
        });
    spdlog::info("{} new dependencies, {} confirmed by filter rules",
                 result.new_deps.size(), result.confirmed_deps.size());
    return result;
}
}  // namespace deps_filter
