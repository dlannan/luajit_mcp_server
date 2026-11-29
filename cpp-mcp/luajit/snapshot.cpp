#define SERVER_LUAJIT_EXPORTS

#include "snapshot.h"
#include "diagnostics.h"

void register_snapshot_api_tools(MCP_ServerImpl* impl)
{
    RegisteredTool list_tool;
    list_tool.definition = {
        {"name", "list_apis"},
        {"description", "Lists the API groups and their registered API names. "
                        "Optionally filter by api_type. Does not return source text."},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"api_type", {
                    {"type", "string"},
                    {"description", "Optional API group to list, such as engine, ffi or fsm."}
                }}
            }},
            {"additionalProperties", false}
        }}
    };
    list_tool.handler = [impl](const mcp::json& params, const std::string& session_id)
    {
        return list_apis(impl, params, session_id);
    };

    RegisteredTool get_tool;
    get_tool.definition = {
        {"name", "get_api"},
        {"description", "Returns the complete registered definition for one API, "
                        "including its source text and metadata."},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"api_type", {
                    {"type", "string"}, 
                    {"description", "API group, such as engine, ffi or fsm."}
                }},
                {"name", {
                    {"type", "string"}, 
                    {"description", "Exact API name."}
                }}
            }},
            {"required", mcp::json::array({"api_type", "name"})},
            {"additionalProperties", false}
        }}
    };
    get_tool.handler = [impl](const mcp::json& params, const std::string& session_id)
    {
        return get_api(impl, params, session_id);
    };

    std::lock_guard<std::mutex> lock(impl->tools_mutex);
    impl->tools.emplace("list_apis", std::move(list_tool));
    impl->tools.emplace("get_api", std::move(get_tool));
}

// -----------------------------------------------------------------------------
// Snapshot-backed API tools
// -----------------------------------------------------------------------------

mcp::json list_apis( MCP_ServerImpl* impl, const mcp::json& params, const std::string&)
{
    std::string filter_type;

    if (params.contains("api_type"))
    {
        if (!params["api_type"].is_string())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "api_type must be a string"
            );
        }

        filter_type = params["api_type"].get<std::string>();
    }

    mcp::json api_groups = mcp::json::array();
    bool snapshot_loaded = false;

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);
        snapshot_loaded = impl->active_snapshot.has_engine_info;

        for (const auto& group : impl->active_snapshot.apis)
        {
            if (!filter_type.empty() && group.first != filter_type)
                continue;

            mcp::json entries = mcp::json::array();

            for (const auto& api : group.second)
            {
                mcp::json item = mcp::json::object();
                item["name"] = api.value("name", std::string());

                // Keep list_apis concise; get_api returns the full entry,
                // including its source text and any additional metadata.
                for (const char* field : {"segment", "version", "description"})
                {
                    const auto it = api.find(field);
                    if (it != api.end())
                        item[field] = *it;
                }

                entries.push_back(std::move(item));
            }

            api_groups.push_back({
                {"api_type", group.first},
                {"apis", std::move(entries)}
            });
        }
    }

    return mcp::json::array({
        {
            {"type", "text"},
            {"text", mcp::json({
                {"snapshot_loaded", snapshot_loaded},
                {"api_groups", std::move(api_groups)}
            }).dump(2)}
        }
    });
}

mcp::json get_api( MCP_ServerImpl* impl,const mcp::json& params, const std::string&)
{
    if (!params.contains("api_type") || !params["api_type"].is_string() ||
        !params.contains("name") || !params["name"].is_string())
    {
        throw mcp::mcp_exception(
            mcp::error_code::invalid_params,
            "Both api_type and name must be supplied as strings"
        );
    }

    const std::string api_type = params["api_type"].get<std::string>();
    const std::string name = params["name"].get<std::string>();
    mcp::json result;

    {
        std::lock_guard<std::mutex> lock(impl->snapshot_mutex);

        const auto group = impl->active_snapshot.apis.find(api_type);
        if (group == impl->active_snapshot.apis.end())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "Unknown API type: " + api_type
            );
        }

        const auto api = std::find_if(
            group->second.begin(),
            group->second.end(),
            [&name](const mcp::json& entry)
            {
                const auto it = entry.find("name");
                return it != entry.end() && it->is_string() &&
                    it->get<std::string>() == name;
            }
        );

        if (api == group->second.end())
        {
            throw mcp::mcp_exception(
                mcp::error_code::invalid_params,
                "Unknown API '" + name + "' in type '" + api_type + "'"
            );
        }

        result = *api;
    }

    return mcp::json::array({
        {
            {"type", "text"},
            {"text", result.dump(2)}
        }
    });
}

// -----------------------------------------------------------------------------
// Public C API
// -----------------------------------------------------------------------------

extern "C" {

// -----------------------------------------------------------------------------
// API snapshot management
// -----------------------------------------------------------------------------

int MCP_CALL mcp_begin_api_snapshot(MCP_Server handle)
{
    clear_error();

    if (!handle)
    {
        set_error("Invalid server handle");
        return 0;
    }

    auto* srv = static_cast<MCP_ServerImpl*>(handle);
    std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

    if (srv->snapshot_in_progress)
    {
        set_error("An API snapshot is already in progress");
        return 0;
    }

    srv->staging_snapshot.clear();
    srv->snapshot_in_progress = true;

    return 1;
}

int MCP_CALL mcp_set_engine_info(
    MCP_Server handle,
    const char* engine_info_json)
{
    clear_error();

    if (!handle || !engine_info_json)
    {
        set_error("Invalid server handle or engine info");
        return 0;
    }

    try
    {
        mcp::json data = mcp::json::parse(engine_info_json);

        if (!data.is_object())
        {
            set_error("Engine info must be a JSON object");
            return 0;
        }

        auto* srv = static_cast<MCP_ServerImpl*>(handle);
        std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

        if (!srv->snapshot_in_progress)
        {
            set_error("No API snapshot is in progress");
            return 0;
        }

        srv->staging_snapshot.engine_info = std::move(data);
        srv->staging_snapshot.has_engine_info = true;

        return 1;
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error parsing engine info");
    }

    return 0;
}

int MCP_CALL mcp_add_apis(
    MCP_Server handle,
    const char* api_type,
    const char* apis_json)
{
    clear_error();

    if (!handle || !api_type || !*api_type || !apis_json)
    {
        set_error("Invalid server handle or API arguments");
        return 0;
    }

    try
    {
        mcp::json data = mcp::json::parse(apis_json);

        if (!data.is_array())
        {
            set_error("API data must be a JSON array");
            return 0;
        }

        for (const auto& entry : data)
        {
            if (!entry.is_object())
            {
                set_error("Each API entry must be a JSON object");
                return 0;
            }
        }

        auto* srv = static_cast<MCP_ServerImpl*>(handle);
        std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

        if (!srv->snapshot_in_progress)
        {
            set_error("No API snapshot is in progress");
            return 0;
        }

        auto& target = srv->staging_snapshot.apis[api_type];

        if (!target.is_array())
            target = mcp::json::array();

        for (auto& entry : data)
            target.push_back(std::move(entry));

        return 1;
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error adding APIs");
    }

    return 0;
}

int MCP_CALL mcp_set_extension_constraints(
    MCP_Server handle,
    const char* constraints_json)
{
    clear_error();

    if (!handle || !constraints_json)
    {
        set_error("Invalid server handle or constraints");
        return 0;
    }

    try
    {
        mcp::json data = mcp::json::parse(constraints_json);

        if (!data.is_object())
        {
            set_error("Extension constraints must be a JSON object");
            return 0;
        }

        auto* srv = static_cast<MCP_ServerImpl*>(handle);
        std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

        if (!srv->snapshot_in_progress)
        {
            set_error("No API snapshot is in progress");
            return 0;
        }

        srv->staging_snapshot.extension_constraints = std::move(data);
        srv->staging_snapshot.has_extension_constraints = true;

        return 1;
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error setting extension constraints");
    }

    return 0;
}

int MCP_CALL mcp_commit_api_snapshot(MCP_Server handle)
{
    clear_error();

    if (!handle)
    {
        set_error("Invalid server handle");
        return 0;
    }

    auto* srv = static_cast<MCP_ServerImpl*>(handle);
    std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

    if (!srv->snapshot_in_progress)
    {
        set_error("No API snapshot is in progress");
        return 0;
    }

    if (!srv->staging_snapshot.has_engine_info)
    {
        set_error("Engine info has not been registered");
        return 0;
    }

    // Publish the completed snapshot in one swap. Readers only access
    // active_snapshot while holding snapshot_mutex.
    std::swap(
        srv->active_snapshot,
        srv->staging_snapshot
    );

    srv->staging_snapshot.clear();
    srv->snapshot_in_progress = false;

    return 1;
}

void MCP_CALL mcp_abort_api_snapshot(MCP_Server handle)
{
    clear_error();

    if (!handle)
        return;

    auto* srv = static_cast<MCP_ServerImpl*>(handle);
    std::lock_guard<std::mutex> lock(srv->snapshot_mutex);

    srv->staging_snapshot.clear();
    srv->snapshot_in_progress = false;
}

}