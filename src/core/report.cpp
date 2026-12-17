#include "core/report.h"

#include "core/text.h"

#include <cstddef>
#include <fmt/format.h>
#include <fstream>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <system_error>
#include <vector>
#include <xlnt/xlnt.hpp>

namespace deps_filter
{
namespace
{
void write_header(xlnt::worksheet                        sheet,
                  const std::vector< std::string_view >& header)
{
    for (std::size_t col = 0; col < header.size(); ++col)
    {
        sheet
            .cell(xlnt::cell_reference(
                static_cast< xlnt::column_t::index_t >(col + 1), 1))
            .value(std::string(header[col]));
    }
}

void write_coordinate(xlnt::worksheet sheet, xlnt::row_t row,
                      const Dependency& dependency)
{
    sheet.cell(xlnt::cell_reference(1, row)).value(dependency.group_id);
    sheet.cell(xlnt::cell_reference(2, row)).value(dependency.artifact_id);
}

/* "dependencies, profile:dev/plugins": every place the dependency was
 * declared. */
std::string origins_text(const OriginIndex& origins,
                         const Dependency&  dependency)
{
    std::string text;
    const auto  found = origins.find(dependency);
    if (found == origins.end())
    {
        return text;
    }
    for (const Origin& origin : found->second)
    {
        if (!text.empty())
        {
            text += ", ";
        }
        text += origin.to_string();
    }
    return text;
}

/* The 来源 cell; left out when nothing is known. */
void write_origins(xlnt::worksheet sheet, xlnt::column_t::index_t column,
                   xlnt::row_t row, const OriginIndex& origins,
                   const Dependency& dependency)
{
    const std::string text = origins_text(origins, dependency);
    if (!text.empty())
    {
        sheet.cell(xlnt::cell_reference(column, row)).value(text);
    }
}

/* Sheet 1: new dependencies, with empty columns for the compliance note and
 * the check result, then where they were declared; sheet 2: confirmed
 * dependencies, the rule that confirmed each, and where they were declared.
 * The source column comes last so the columns filled in by hand stay next
 * to the coordinate. */
void write_xlsx(const FilteredDependencies&  filtered,
                const OriginIndex&           origins,
                const std::filesystem::path& dest_file)
{
    xlnt::workbook wb;

    xlnt::worksheet new_sheet = wb.active_sheet();
    new_sheet.title("未知依赖列表说明");
    write_header(new_sheet, {"group_id", "artifact_id", "符合性说明",
                             "检查结果", "来源"});
    xlnt::row_t row = 2;
    for (const Dependency& dependency : filtered.new_deps)
    {
        write_coordinate(new_sheet, row, dependency);
        write_origins(new_sheet, 5, row, origins, dependency);
        ++row;
    }

    xlnt::worksheet confirmed_sheet = wb.create_sheet();
    confirmed_sheet.title("已确认依赖列表");
    write_header(confirmed_sheet,
                 {"group_id", "artifact_id", "匹配规则", "来源"});
    row = 2;
    for (const ConfirmedDependency& confirmed : filtered.confirmed_deps)
    {
        write_coordinate(confirmed_sheet, row, confirmed.dependency);
        confirmed_sheet.cell(xlnt::cell_reference(3, row))
            .value(confirmed.rule);
        write_origins(confirmed_sheet, 4, row, origins, confirmed.dependency);
        ++row;
    }

    // open the stream ourselves: std::ofstream takes the wide path on
    // Windows, so non-ASCII directories work
    std::ofstream out(dest_file, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        throw std::runtime_error(
            fmt::format("cannot create report file {}", to_utf8(dest_file)));
    }
    wb.save(out);
    out.flush();
    if (!out)
    {
        throw std::runtime_error(fmt::format(
            "error while writing report file {}", to_utf8(dest_file)));
    }
}
}  // namespace

std::string sanitize_file_name(std::string name)
{
    constexpr std::string_view forbidden = "<>:\"/\\|?*";
    for (char& c : name)
    {
        if (static_cast< unsigned char >(c) < 0x20 ||
            forbidden.find(c) != std::string_view::npos)
        {
            c = '_';
        }
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' '))
    {
        name.pop_back();
    }
    return name.empty() ? std::string("project") : name;
}

std::string project_name_of(const std::filesystem::path& input_directory)
{
    std::error_code ec;
    auto absolute = std::filesystem::weakly_canonical(input_directory, ec);
    if (ec)
    {
        absolute = std::filesystem::absolute(input_directory);
    }
    // "D:\code\shop\" has an empty filename(); look at the parent instead
    if (!absolute.has_filename())
    {
        absolute = absolute.parent_path();
    }
    return sanitize_file_name(to_utf8(absolute.filename()));
}

std::filesystem::path report_path(const std::filesystem::path& output_directory,
                                  const std::filesystem::path& input_directory,
                                  std::string_view             format)
{
    const std::string file_name =
        fmt::format("统一技术栈使用情况说明-{}.{}",
                    project_name_of(input_directory), format);
    return output_directory / path_from_utf8(file_name);
}

bool is_supported_format(std::string_view format)
{
    // csv was advertised but never written; it is rejected until it exists
    return format == "xlsx";
}

std::filesystem::path write_report(
    const FilteredDependencies&  filtered, const OriginIndex& origins,
    const std::filesystem::path& input_directory,
    const std::filesystem::path& output_directory, std::string_view format)
{
    if (!is_supported_format(format))
    {
        throw std::invalid_argument(
            fmt::format("unsupported output format: {}", format));
    }

    std::error_code ec;
    std::filesystem::create_directories(output_directory, ec);
    if (ec)
    {
        throw std::runtime_error(
            fmt::format("cannot create output directory {}: {}",
                        to_utf8(output_directory), ec.message()));
    }

    const auto dest_file =
        report_path(output_directory, input_directory, format);
    spdlog::info("exporting {} new and {} confirmed dependencies to {}",
                 filtered.new_deps.size(), filtered.confirmed_deps.size(),
                 to_utf8(dest_file));
    write_xlsx(filtered, origins, dest_file);
    spdlog::info("report written: {}", to_utf8(dest_file));
    return dest_file;
}
}  // namespace deps_filter
