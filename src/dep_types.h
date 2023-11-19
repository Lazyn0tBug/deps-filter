/*
 * =====================================================================================
 *
 *       Filename:  dep_types.h
 *
 *    Description:  
 *
 *        Version:  1.0
 *        Created:  2023/11/19 17:16:41
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef  DEP_TYPES_INC
#define  DEP_TYPES_INC

#include <vector>
#include <fmt/core.h>
#include <string>
#include <span>

struct Dependency
{
  std::string group_id;
  std::string artifact_id;
  // std::string version;

  const std::string to_string() const
  {
    return fmt::format("Group ID: {}, Artifact ID: {}", group_id, artifact_id);
  }
};

using Dep_Vec = std::vector<Dependency>;
using Filter_Vec = std::vector<std::string>;
using SheetData_Vec = std::vector<Filter_Vec>;

#endif   /* ----- #ifndef DEP_TYPES_INC  ----- */
