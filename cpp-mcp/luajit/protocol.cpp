#define SERVER_LUAJIT_EXPORTS

#include "protocol.h"

extern std::atomic<MCP_ServerImpl*> g_server;

// -----------------------------------------------------------------------------
// MCP protocol handlers
// -----------------------------------------------------------------------------

mcp::json MCP_CALL handle_tools_list( const mcp::json&, const std::string&)
{
    MCP_ServerImpl* handle = g_server.load();

    if (!handle || handle->stopping.load())
    {
        throw mcp::mcp_exception(
            mcp::error_code::internal_error,
            "MCP server unavailable"
        );
    }

    mcp::json list = mcp::json::array();

    {
        std::lock_guard<std::mutex> lock(handle->tools_mutex);

        for (const auto& entry : handle->tools)
            list.push_back(entry.second.definition);
    }

    return {
        {"tools", list}
    };
}

mcp::json MCP_CALL handle_tools_call( const mcp::json& params, const std::string& session_id)
{
    MCP_ServerImpl* handle = g_server.load();

    if (!handle || handle->stopping.load())
    {
        throw mcp::mcp_exception(
            mcp::error_code::internal_error,
            "MCP server unavailable"
        );
    }

    if (!params.contains("name") || !params["name"].is_string())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Missing tool name"
        );
    }

    const std::string tool_name = params["name"].get<std::string>();

    mcp::json arguments = params.contains("arguments")
        ? params["arguments"]
        : mcp::json::object();

    // Retain compatibility with the original wrapper, which accepted
    // JSON-encoded arguments as a string as well as an object.
    if (arguments.is_string())
    {
        try
        {
            arguments = mcp::json::parse(
                arguments.get<std::string>()
            );
        }
        catch (...)
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "Invalid tool arguments"
            );
        }
    }

    if (!arguments.is_object())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Tool arguments must be an object"
        );
    }

    std::function<mcp::json(
        const mcp::json&,
        const std::string&)> handler;

    {
        std::lock_guard<std::mutex> lock(handle->tools_mutex);

        const auto it = handle->tools.find(tool_name);

        if (it == handle->tools.end())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "Unknown tool: " + tool_name
            );
        }

        handler = it->second.handler;
    }

    if (!handler)
    {
        throw mcp::mcp_exception(
            mcp::error_code::internal_error,
            "Tool handler is not installed: " + tool_name
        );
    }

    // Native C++ execution. No LuaJIT callback, pending-call queue,
    // condition variable, or polling is involved.
    mcp::json content = handler(arguments, session_id);

    if (!content.is_array())
    {
        throw mcp::mcp_exception(
            mcp::error_code::internal_error,
            "Tool handler must return a JSON content array"
        );
    }

    return {
        {"isError", false},
        {"content", std::move(content)}
    };
}