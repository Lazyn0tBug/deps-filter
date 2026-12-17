/*
 * =====================================================================================
 *
 *       Filename:  file_utils.h
 *
 *    Description:  Finding pom files, reading filter.ini, writing reports.
 *
 *        Version:  1.0
 *        Created:  2023/12/12 0:10:48
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#ifndef FILE_UTILS_INC
#define FILE_UTILS_INC

#include "dep_types.h"
#include "utils.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include <xlnt/xlnt.hpp>

/* Directories that hold build output, VCS data or IDE state. Their pom
 * copies (target/, .flattened-pom.xml and the like) are not sources and used
 * to show up as duplicates. */
inline bool is_skipped_directory(const std::filesystem::path& dir)
{
    static constexpr std::array< std::string_view, 7 > skipped = {
        "target", "node_modules", ".git", ".svn", ".hg", ".idea", ".gradle"};
    const std::string name = to_utf8(dir.filename());
    return std::ranges::find(skipped, std::string_view(name)) != skipped.end();
}

/* Any *.xml (any case) whose name contains "pom" (pom.xml, pom-dev.xml, ...), as
 * before, except generated flattened poms. */
inline bool is_pom_file(const std::filesystem::path& file)
{
    const std::string name = to_lower(to_utf8(file.filename()));
    return name.ends_with(".xml") && name.find("pom") != std::string::npos &&
           !name.starts_with(".flattened");
}

/* What a directory walk found, and what it could not look at. */
struct PomDiscovery
{
        Files_Vec                  files;
        std::vector< std::string > errors;
};

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  find_pom_files
 *  Description:  walk input_directory recursively. Directories that cannot
 *                be opened are skipped (skip_permission_denied); any other
 *                error stops the walk and is returned in `errors`, so the
 *                caller can report the result as incomplete. The file list
 *                is sorted, so every run and every backend sees the same
 *                order. Throws std::runtime_error when input_directory itself
 *                cannot be walked.
 * =====================================================================================
 */
inline PomDiscovery find_pom_files(const std::filesystem::path& input_directory)
{
    namespace fs = std::filesystem;

    std::error_code ec;
    if (!fs::is_directory(input_directory, ec))
    {
        throw std::runtime_error("input directory " + to_utf8(input_directory) +
                                 " does not exist or is not a directory");
    }

    PomDiscovery discovery;
    auto         it = fs::recursive_directory_iterator(
        input_directory, fs::directory_options::skip_permission_denied, ec);
    if (ec)
    {
        throw std::runtime_error("cannot read directory " +
                                 to_utf8(input_directory) + ": " +
                                 ec.message());
    }

    const auto end = fs::recursive_directory_iterator();
    while (it != end)
    {
        const fs::directory_entry& entry = *it;
        std::error_code            type_ec;
        if (entry.is_directory(type_ec))
        {
            if (is_skipped_directory(entry.path()))
            {
                logger->debug("skip directory {}", to_utf8(entry.path()));
                it.disable_recursion_pending();
            }
        } else if (type_ec)
        {
            logger->warn("cannot get the type of {}: {}", to_utf8(entry.path()),
                         type_ec.message());
        } else if (entry.is_regular_file(type_ec) && is_pom_file(entry.path()))
        {
            logger->debug("found pom file {}", to_utf8(entry.path()));
            discovery.files.push_back(entry.path());
        }

        const fs::path current = entry.path();
        it.increment(ec);
        if (ec)
        {
            // the iterator state after a failed increment is unspecified, so
            // stop instead of risking an endless loop on the same entry
            discovery.errors.push_back("directory walk stopped after " +
                                       to_utf8(current) + ": " + ec.message());
            logger->error("{}", discovery.errors.back());
            break;
        }
    }

    std::ranges::sort(discovery.files);
    logger->info("found {} pom files under {}", discovery.files.size(),
                 to_utf8(input_directory));
    return discovery;
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  import_filter
 *  Description:  read filter rules, one per line; blank lines and lines
 *                starting with '#' are ignored, whitespace (also '\r') is
 *                trimmed. A missing or unreadable file is an error: an empty
 *                rule set would silently turn every dependency into a "new"
 *                one.
 * =====================================================================================
 */
inline Filters_Vec import_filter(const std::filesystem::path& filter_file)
{
    std::ifstream fin(filter_file);
    if (!fin)
    {
        throw std::runtime_error("cannot open filter file " +
                                 to_utf8(filter_file));
    }

    Filters_Vec result;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(fin, line))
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
        result.push_back(to_lower(std::move(rule)));
    }
    if (fin.bad())
    {
        throw std::runtime_error("error while reading filter file " +
                                 to_utf8(filter_file));
    }

    if (result.empty())
    {
        logger->warn("filter file {} has no rules; every dependency will be "
                     "reported as new",
                     to_utf8(filter_file));
    }
    logger->info("loaded {} filter rules from {}", result.size(),
                 to_utf8(filter_file));
    return result;
}

/* Characters Windows does not allow in a file name, plus control
 * characters, become '_'. */
inline std::string sanitize_file_name(std::string name)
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
    // Windows drops trailing dots and spaces
    while (!name.empty() && (name.back() == '.' || name.back() == ' '))
    {
        name.pop_back();
    }
    return name.empty() ? std::string("project") : name;
}

/* The project name is the last component of the input directory
 * ("D:\code\shop" -> "shop"); for a drive root it falls back to "project". */
inline std::string project_name_of(const std::filesystem::path& input_directory)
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

inline std::filesystem::path report_path(
    const std::filesystem::path& output_directory,
    const std::filesystem::path& input_directory, std::string_view format)
{
    const std::string file_name = "统一技术栈使用情况说明-" +
                                  project_name_of(input_directory) + "." +
                                  std::string(format);
    // u8 conversion: the name is UTF-8, which a narrow std::string path
    // would read in the ANSI code page on Windows
    const std::u8string u8_name(file_name.begin(), file_name.end());
    return output_directory / std::filesystem::path(u8_name);
}

inline void write_sheet(xlnt::worksheet                        sheet,
                        const std::vector< std::string_view >& header,
                        const Deps_Vec&                        dependencies)
{
    for (std::size_t col = 0; col < header.size(); ++col)
    {
        sheet
            .cell(xlnt::cell_reference(
                static_cast< xlnt::column_t::index_t >(col + 1), 1))
            .value(std::string(header[col]));
    }
    xlnt::row_t row = 2;
    for (const auto& dependency : dependencies)
    {
        sheet.cell(xlnt::cell_reference(1, row)).value(dependency.group_id);
        sheet.cell(xlnt::cell_reference(2, row)).value(dependency.artifact_id);
        ++row;
    }
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  export_xlsx_file
 *  Description:  sheet 1: new dependencies, with empty columns for the
 *                compliance note and the check result; sheet 2: confirmed
 *                dependencies. Throws on write failure.
 * =====================================================================================
 */
inline void export_xlsx_file(const FilteredDependencies&  filtered,
                             const std::filesystem::path& dest_file)
{
    xlnt::workbook wb;

    xlnt::worksheet new_sheet = wb.active_sheet();
    new_sheet.title("未知依赖列表说明");
    write_sheet(new_sheet,
                {"group_id", "artifact_id", "符合性说明", "检查结果"},
                filtered.new_deps);

    xlnt::worksheet confirmed_sheet = wb.create_sheet();
    confirmed_sheet.title("已确认依赖列表");
    write_sheet(confirmed_sheet, {"group_id", "artifact_id"},
                filtered.confirmed_deps);

    // open the stream ourselves: std::ofstream takes the wide path on
    // Windows, so non-ASCII directories work
    std::ofstream out(dest_file, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        throw std::runtime_error("cannot create report file " +
                                 to_utf8(dest_file));
    }
    wb.save(out);
    out.flush();
    if (!out)
    {
        throw std::runtime_error("error while writing report file " +
                                 to_utf8(dest_file));
    }
}

inline bool is_supported_format(std::string_view format)
{
    // csv was advertised but never written; it is rejected until it exists
    return format == "xlsx";
}

/*
 * ===  FUNCTION  ======================================================================
 *         Name:  export_file
 *  Description:  write the report into output_directory and return its path.
 *                Throws std::invalid_argument for an unsupported format and
 *                std::runtime_error when the file cannot be written.
 * =====================================================================================
 */
inline std::filesystem::path export_file(
    const FilteredDependencies&  filtered,
    const std::filesystem::path& input_directory,
    const std::filesystem::path& output_directory, std::string_view format)
{
    if (!is_supported_format(format))
    {
        throw std::invalid_argument("unsupported output format: " +
                                    std::string(format));
    }

    std::error_code ec;
    std::filesystem::create_directories(output_directory, ec);
    if (ec)
    {
        throw std::runtime_error("cannot create output directory " +
                                 to_utf8(output_directory) + ": " +
                                 ec.message());
    }

    const auto dest_file =
        report_path(output_directory, input_directory, format);
    logger->info("exporting {} new and {} confirmed dependencies to {}",
                 filtered.new_deps.size(), filtered.confirmed_deps.size(),
                 to_utf8(dest_file));
    export_xlsx_file(filtered, dest_file);
    logger->info("report written: {}", to_utf8(dest_file));
    return dest_file;
}

#endif /* ----- #ifndef FILE_UTILS_INC  ----- */
