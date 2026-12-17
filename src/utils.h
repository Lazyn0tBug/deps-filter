/*
 * =====================================================================================
 *
 *       Filename:  utils.h
 *
 *    Description:  String helpers and the artifact matching rule.
 *
 *        Version:  1.0
 *        Created:  2023/11/19 9:27:53
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef UTILS_INC
#define UTILS_INC

#include "dep_types.h"

#include <algorithm>
#include <boost/algorithm/string.hpp>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <vector>

/* ASCII-only case mapping: Maven coordinates are ASCII, and std::tolower
 * on a negative char is undefined behaviour. */
inline std::string to_lower(std::string source)
{
    std::ranges::transform(source, source.begin(),
                           [](unsigned char c)
                           {
                               return static_cast< char >(
                                   (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
                           });
    return source;
}

/* Strip spaces, tabs, CR and LF on both ends. A filter.ini saved on Windows
 * and read on Linux keeps its '\r' otherwise. */
inline std::string trim(std::string_view text)
{
    constexpr std::string_view blanks = " \t\r\n\f\v";
    const auto                 first  = text.find_first_not_of(blanks);
    if (first == std::string_view::npos)
    {
        return {};
    }
    const auto last = text.find_last_not_of(blanks);
    return std::string(text.substr(first, last - first + 1));
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  merge_dependencies
 *  Description:  concatenate the dependencies of all files that were read and
 *                return them sorted and without duplicates. Called once,
 *                after all workers have finished.
 * =====================================================================================
 */
inline Deps_Vec merge_dependencies(const FileResults_Vec& results)
{
    Deps_Vec all;
    for (const auto& result : results)
    {
        all.insert(all.end(), result.dependencies.begin(),
                   result.dependencies.end());
    }
    std::ranges::sort(all);
    const auto [first, last] = std::ranges::unique(all);
    all.erase(first, last);
    return all;
} /* -----  end of function merge_dependencies  ----- */

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_seq
 *  Description:  split an artifact id into lower-case words at '-' and ' '.
 *                Empty words (from "a--b", a trailing '-' or a blank rule)
 *                are dropped; an empty word used to match every artifact
 *                that also produced one.
 * =====================================================================================
 */
inline std::set< std::string > extract_seq(const std::string& text)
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

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  compare_artifact
 *  Description:  true when the artifact id and the filter rule share a word.
 *                This rule is known to be too loose (commons-lang3 also
 *                matches commons-io); it is kept unchanged here and will be
 *                replaced by groupId:artifactId rules in a later step.
 * =====================================================================================
 */
inline bool compare_artifact(const std::string& artifact_id,
                             const std::string& filter)
{
    const std::set< std::string > artifact_words = extract_seq(artifact_id);
    const std::set< std::string > filter_words   = extract_seq(filter);
    std::vector< std::string >    common;
    std::ranges::set_intersection(artifact_words, filter_words,
                                  std::back_inserter(common));
    return !common.empty();
}

#endif /* ----- #ifndef UTILS_INC  ----- */
