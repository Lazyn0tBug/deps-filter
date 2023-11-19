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

#include "dep_types.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fmt/core.h>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>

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
