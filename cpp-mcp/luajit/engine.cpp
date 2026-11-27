
#define SERVER_LUAJIT_EXPORTS

#include "engine.h"

// -----------------------------------------------------------------------------
// Native tool implementation
// -----------------------------------------------------------------------------

mcp::json get_engine_info( MCP_ServerImpl* impl, const mcp::json&, const std::string&)
{
    mcp::json info;

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);

        if (!impl->active_snapshot.has_engine_info)
        {
            return mcp::json::array({
                {
                    {"type", "text"},
                    {"text", "Engine metadata has not been registered."}
                }
            });
        }

        // Copy while locked. The lock is released before formatting the
        // response or returning to the MCP transport.
        info = impl->active_snapshot.engine_info;
    }

    return mcp::json::array({
        {
            {"type", "text"},
            {"text", info.dump(2)}
        }
    });
}

void register_engine_info_tool(MCP_ServerImpl* impl)
{
    mcp::tool tool = mcp::tool_builder("get_engine_info")
        .with_description(
            "Returns information about the currently loaded game engine, "
            "including its name, version and metadata."
        )
        .build();

    RegisteredTool entry;
    entry.definition = tool.to_json();
    entry.handler = [impl](
        const mcp::json& params,
        const std::string& session_id)
    {
        return get_engine_info(impl, params, session_id);
    };

    std::lock_guard<std::mutex> lock(impl->tools_mutex);
    impl->tools.emplace("get_engine_info", std::move(entry));
}