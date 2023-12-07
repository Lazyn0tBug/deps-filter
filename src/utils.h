/*
 * =====================================================================================
 *
 *       Filename:  utils.h
 *
 *    Description:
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
#include <cctype>
#include <filesystem>
#include <fmt/core.h>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

typedef boost::tokenizer< boost::char_separator< char > > tokenizer;

std::string to_upper(std::string source)
{
    std::transform(source.begin(), source.end(), source.begin(),
                   [](unsigned char c)
                   {
                       return std::toupper(c);
                   }  // correct
    );
    return source;
}

std::string to_lower(std::string source)
{
    std::transform(source.begin(), source.end(), source.begin(),
                   [](unsigned char c)
                   {
                       return std::tolower(c);
                   }  // correct
    );
    return source;
}

std::vector< std::string > import_filter()
{
    std::vector< std::string > result;
    std::ifstream              fin("filter.ini");
    if (fin)
    {
        std::string line;
        while (std::getline(fin, line))
        {
            // 过滤掉空行和注释行

            if (line.empty() || line[0] == '#')
            {
                continue;
            }
            result.push_back(to_lower(line));
        }
    }
    return result;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  combine_vec
 *  Description:  
 * =====================================================================================
 */
Dep_Vec combine_vec(Dep_Vec src, Dep_Vec dest)
{
    std::ranges::move(src, std::back_inserter(dest));
    // std::copy(src.begin(), src.end(), std::back_inserter(dest));
    // std::ranges::sort(dest,
    //                   [&](Dependency a, Dependency b)
    //                   {
    //                       return a > b;
    //                   });
    std::sort(std::execution::par_unseq, dest.begin(), dest.end());
    dest.erase(std::ranges::unique(dest).begin(), dest.end());
    return dest;
} /* -----  end of function combine_vec  ----- */

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  extract_seq
 *  Description:  
 * =====================================================================================
 */
std::set< std::string > extract_seq(const std::string& deps)
{
    std::set< std::string > seq_vec;
    boost::split(seq_vec, deps, boost::is_any_of("- "));
    return seq_vec;
}

/* 
 * ===  FUNCTION  ======================================================================
 *         Name:  compare_artifact
 *  Description:  
 * =====================================================================================
 */
bool compare_artifact(const std::string& deps, const std::string& filter)
{
    std::set< std::string >    deps_artifact_set   = extract_seq(deps);
    std::set< std::string >    filter_artifact_set = extract_seq(filter);
    std::vector< std::string > v_intersection;

    std::ranges::set_intersection(deps_artifact_set, filter_artifact_set,
                                  std::back_inserter(v_intersection));
    return !v_intersection.empty();
}

#endif /* ----- #ifndef UTILS_INC  ----- */
