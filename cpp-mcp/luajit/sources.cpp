
#define SERVER_LUAJIT_EXPORTS

#include "sources.h"
#include "diagnostics.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <set>
#include <vector>

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

namespace
{
    mcp::json make_text_result(const mcp::json& data)
    {
        return mcp::json::array({
            {
                {"type", "text"},
                {"text", data.dump(2)}
            }
        });
    }

    std::string to_lower(const std::string& value)
    {
        std::string result = value;

        std::transform(
            result.begin(),
            result.end(),
            result.begin(),
            [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            }
        );

        return result;
    }

    std::vector<std::string> split_lines(const std::string& source)
    {
        std::vector<std::string> lines;
        std::istringstream stream(source);
        std::string line;

        while (std::getline(stream, line))
            lines.push_back(line);

        return lines;
    }

    bool read_line_number(
        const mcp::json& params,
        const char* name,
        size_t& value
    )
    {
        if (!params.contains(name))
            return true;

        const auto& item = params[name];

        if (item.is_number_unsigned())
        {
            value = item.get<size_t>();
            return value > 0;
        }

        if (item.is_number_integer())
        {
            const auto number = item.get<long long>();

            if (number < 1)
                return false;

            value = static_cast<size_t>(number);
            return true;
        }

        return false;
    }
}


void register_source_tools(MCP_ServerImpl* impl)
{
    RegisteredTool list_sources_tool;
    list_sources_tool.definition = {
        {"name", "list_sources"},
        {"description", "Lists registered source files, optionally filtered by category."},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"category", {
                    {"type", "string"},
                    {"description", "Optional source category filter."}
                }}
            }},
            {"additionalProperties", false}
        }}
    };
    list_sources_tool.handler = [impl](const mcp::json& params, const std::string& session_id)
    {
        return list_sources(impl, params, session_id);
    };

    RegisteredTool get_source_tool;
    get_source_tool.definition = {
        {"name", "get_source"},
        {"description", "Returns the source text for a registered source file, optionally restricted to a line range."},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"path", {
                    {"type", "string"},
                    {"description", "The registered source path to retrieve."}
                }},
                {"start_line", {
                    {"type", "integer"},
                    {"description", "Optional first line to retrieve (1-based)."}
                }},
                {"end_line", {
                    {"type", "integer"},
                    {"description", "Optional last line to retrieve (1-based)."}
                }}
            }},
            {"required", mcp::json::array({"path"})},
            {"additionalProperties", false}
        }}
    };
    get_source_tool.handler = [impl](const mcp::json& params, const std::string& session_id)
    {
        return get_source(impl, params, session_id);
    };

    RegisteredTool search_sources_tool;
    search_sources_tool.definition = {
        {"name", "search_sources"},
        {"description", "Searches registered source files for matching text."},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"query", {
                    {"type", "string"},
                    {"description", "The text to search for."}
                }},
                {"category", {
                    {"type", "string"},
                    {"description", "Optional source category filter."}
                }}
            }},
            {"required", mcp::json::array({"query"})},
            {"additionalProperties", false}
        }}
    };
    search_sources_tool.handler = [impl](const mcp::json& params, const std::string& session_id)
    {
        return search_sources(impl, params, session_id);
    };

    std::lock_guard<std::mutex> lock(impl->tools_mutex);

    impl->tools.emplace("list_sources", std::move(list_sources_tool));
    impl->tools.emplace("get_source", std::move(get_source_tool));
    impl->tools.emplace("search_sources", std::move(search_sources_tool));
}


// -----------------------------------------------------------------------------
// Source registration
// -----------------------------------------------------------------------------

extern "C"
{

int MCP_CALL mcp_add_sources( MCP_Server server, const char* sources_json )
{
    clear_error();

    if (!server)
    {
        set_error("Invalid server handle");
        return 0;
    }

    if (!sources_json)
    {
        set_error("Missing sources JSON");
        return 0;
    }

    auto* impl = static_cast<MCP_ServerImpl*>(server);

    mcp::json entries;

    try
    {
        entries = mcp::json::parse(sources_json);
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
        return 0;
    }

    if (!entries.is_array())
    {
        set_error("Sources must be a JSON array");
        return 0;
    }

    std::map<std::string, SourceEntry> pending;

    for (const auto& entry : entries)
    {
        if (!entry.is_object() ||
            !entry.contains("path") || !entry["path"].is_string() ||
            !entry.contains("source") || !entry["source"].is_string())
        {
            set_error("Each source must contain string fields 'path' and 'source'");
            return 0;
        }

        SourceEntry source;

        source.path = entry["path"].get<std::string>();
        source.source = entry["source"].get<std::string>();

        if (source.path.empty())
        {
            set_error("Source path cannot be empty");
            return 0;
        }

        // Optional metadata fields.

        const char* optional_fields[] = {
            "category",
            "description",
            "language"
        };

        for (const char* field : optional_fields)
        {
            if (entry.contains(field) && !entry[field].is_string())
            {
                set_error(std::string("Source field '") + field + "' must be a string");
                return 0;
            }
        }

        if (entry.contains("category"))
            source.category = entry["category"].get<std::string>();

        if (entry.contains("description"))
            source.description = entry["description"].get<std::string>();

        if (entry.contains("language"))
            source.language = entry["language"].get<std::string>();

        if (!pending.emplace(source.path, std::move(source)).second)
        {
            set_error("Duplicate source path in registration: " + source.path);
            return 0;
        }
    }

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);

        if (!impl->snapshot_in_progress)
        {
            set_error("No API snapshot is currently in progress");
            return 0;
        }

        // Check for conflicts before modifying staging.

        for (const auto& entry : pending)
        {
            if (impl->staging_snapshot.sources.find(entry.first) !=
                impl->staging_snapshot.sources.end())
            {
                set_error("Source already registered: " + entry.first);
                return 0;
            }
        }

        impl->staging_snapshot.sources.insert(
            pending.begin(),
            pending.end()
        );
    }

    return 1;
}

} // extern "C"

// -----------------------------------------------------------------------------
// List sources
// -----------------------------------------------------------------------------

mcp::json list_sources( MCP_ServerImpl* impl, const mcp::json& params, const std::string& )
{
    std::string category;

    if (params.contains("category"))
    {
        if (!params["category"].is_string())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "category must be a string"
            );
        }

        category = params["category"].get<std::string>();
    }

    mcp::json result = mcp::json::object();
    mcp::json sources = mcp::json::array();

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);

        for (const auto& entry : impl->active_snapshot.sources)
        {
            const auto& source = entry.second;

            if (!category.empty() && source.category != category)
                continue;

            sources.push_back({
                {"path", source.path},
                {"category", source.category},
                {"description", source.description},
                {"language", source.language}
            });
        }
    }

    result["count"] = sources.size();
    result["sources"] = std::move(sources);

    return make_text_result(result);
}

// -----------------------------------------------------------------------------
// Get source
// -----------------------------------------------------------------------------

mcp::json get_source( MCP_ServerImpl* impl, const mcp::json& params, const std::string& )
{
    if (!params.contains("path") || !params["path"].is_string())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "path must be supplied as a string"
        );
    }

    const std::string path = params["path"].get<std::string>();

    size_t start_line = 1;
    size_t end_line = 0;

    if (!read_line_number(params, "start_line", start_line) ||
        !read_line_number(params, "end_line", end_line))
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Line numbers must be positive integers"
        );
    }

    SourceEntry source;

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);

        const auto it = impl->active_snapshot.sources.find(path);

        if (it == impl->active_snapshot.sources.end())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "Unknown source: " + path
            );
        }

        source = it->second;
    }

    const auto lines = split_lines(source.source);

    const size_t line_count = lines.size();

    if (end_line == 0)
        end_line = line_count;

    if (line_count > 0 &&
        (start_line > line_count || end_line > line_count || start_line > end_line))
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Invalid source line range"
        );
    }

    if (line_count == 0 && (start_line != 1 || end_line != 0))
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Source contains no lines"
        );
    }

    std::string content;

    if (line_count > 0)
    {
        for (size_t i = start_line - 1; i < end_line; ++i)
        {
            if (!content.empty())
                content += '\n';

            content += lines[i];
        }
    }

    mcp::json result = {
        {"path", source.path},
        {"category", source.category},
        {"description", source.description},
        {"language", source.language},
        {"start_line", line_count ? start_line : 0},
        {"end_line", end_line},
        {"source", content}
    };

    return make_text_result(result);
}

// -----------------------------------------------------------------------------
// Search sources
// -----------------------------------------------------------------------------

mcp::json search_sources( MCP_ServerImpl* impl, const mcp::json& params, const std::string& )
{
    if (!params.contains("query") || !params["query"].is_string())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "query must be supplied as a string"
        );
    }

    const std::string query = params["query"].get<std::string>();

    if (query.empty())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "query cannot be empty"
        );
    }

    std::string category;

    if (params.contains("category"))
    {
        if (!params["category"].is_string())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "category must be a string"
            );
        }

        category = params["category"].get<std::string>();
    }

    const std::string search = to_lower(query);

    // Copy the snapshot so searching does not hold the snapshot lock.

    std::map<std::string, SourceEntry> sources_copy;

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);
        sources_copy = impl->active_snapshot.sources;
    }

    mcp::json matches = mcp::json::array();

    for (const auto& entry : sources_copy)
    {
        const auto& source = entry.second;

        if (!category.empty() && source.category != category)
            continue;

        const auto lines = split_lines(source.source);

        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (to_lower(lines[i]).find(search) == std::string::npos)
                continue;

            matches.push_back({
                {"path", source.path},
                {"category", source.category},
                {"line", i + 1},
                {"text", lines[i]}
            });
        }
    }

    mcp::json result = {
        {"query", query},
        {"count", matches.size()},
        {"matches", std::move(matches)}
    };

    return make_text_result(result);
}
