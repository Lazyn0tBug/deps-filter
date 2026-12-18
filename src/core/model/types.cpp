#include "core/model/types.h"

namespace deps_filter
{
std::string_view to_string(PomSection section)
{
    switch (section)
    {
    case PomSection::dependencies:
        return "dependencies";
    case PomSection::dependency_management:
        return "dependencyManagement";
    case PomSection::plugins:
        return "plugins";
    case PomSection::plugin_management:
        return "pluginManagement";
    }
    return "unknown";
}

std::string DeclaredGav::to_string() const
{
    std::string text = group_id + ':' + artifact_id;
    if (!version.empty())
    {
        text += ':' + version;
    }
    return text;
}

std::string Origin::to_string() const
{
    std::string text;
    if (!profile.empty())
    {
        text = "profile:" + profile + '/';
    }
    text += deps_filter::to_string(section);
    return text;
}
}  // namespace deps_filter
