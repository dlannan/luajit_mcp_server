#define SERVER_LUAJIT_EXPORTS
#include "server_luajit.h"

#include "mcp_server.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

// -----------------------------------------------------------------------------
// API snapshot
// -----------------------------------------------------------------------------

struct APISnapshot
{
    mcp::json engine_info = mcp::json::object();
    mcp::json extension_constraints = mcp::json::object();
    std::map<std::string, mcp::json> apis;

    bool has_engine_info = false;
    bool has_extension_constraints = false;

    void clear()
    {
        engine_info = mcp::json::object();
        extension_constraints = mcp::json::object();
        apis.clear();

        has_engine_info = false;
        has_extension_constraints = false;
    }
};

// -----------------------------------------------------------------------------
// Error handling
// -----------------------------------------------------------------------------

static thread_local std::string g_last_error;

static void set_error(const char* message)
{
    g_last_error = message ? message : "Unknown error";
}

static void set_error(const std::string& message)
{
    g_last_error = message;
}

static void clear_error()
{
    g_last_error.clear();
}

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------

static mcp::server::configuration make_config(
    const char* host,
    int port,
    const char* name,
    const char* version)
{
    mcp::server::configuration config;

    config.host = (host && *host) ? host : "127.0.0.1";
    config.port = port;
    config.name = (name && *name) ? name : "LuaJIT MCP Server";
    config.version = (version && *version) ? version : "1.0.0";

    return config;
}

// -----------------------------------------------------------------------------
// Server wrapper and native tool registry
// -----------------------------------------------------------------------------

struct RegisteredTool
{
    mcp::json definition;

    // Returns the MCP content array for the tool result.
    std::function<mcp::json(
        const mcp::json&,
        const std::string&)> handler;
};

struct MCP_ServerImpl
{
    mcp::server server;

    std::mutex snapshot_mutex;
    APISnapshot staging_snapshot;
    APISnapshot active_snapshot;
    bool snapshot_in_progress = false;

    std::mutex tools_mutex;
    std::map<std::string, RegisteredTool> tools;

    std::atomic<bool> stopping{ false };

    MCP_ServerImpl(
        const char* host,
        int port,
        const char* name,
        const char* version)
        : server(make_config(host, port, name, version))
    {
    }
};

// The original cpp-mcp integration used static protocol handlers and one
// active server instance. Keep that arrangement: tools/list and tools/call
// are registered once on the server, and find the instance through this
// pointer when a request arrives.
static std::atomic<MCP_ServerImpl*> g_server{ nullptr };

// -----------------------------------------------------------------------------
// Native tool implementation
// -----------------------------------------------------------------------------

static mcp::json get_engine_info(
    MCP_ServerImpl* impl,
    const mcp::json&,
    const std::string&)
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

static void register_engine_info_tool(MCP_ServerImpl* impl)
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

// -----------------------------------------------------------------------------
// Snapshot-backed API tools
// -----------------------------------------------------------------------------

static mcp::json list_apis(
    MCP_ServerImpl* impl,
    const mcp::json& params,
    const std::string&)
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

static mcp::json get_api(
    MCP_ServerImpl* impl,
    const mcp::json& params,
    const std::string&)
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

static void register_snapshot_api_tools(MCP_ServerImpl* impl)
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
                {"api_type", {"type", "string", "description", "API group, such as engine, ffi or fsm."}},
                {"name", {"type", "string", "description", "Exact API name."}}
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
// MCP protocol handlers
// -----------------------------------------------------------------------------

static mcp::json MCP_CALL handle_tools_list(
    const mcp::json&,
    const std::string&)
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

static mcp::json MCP_CALL handle_tools_call(
    const mcp::json& params,
    const std::string& session_id)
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

// -----------------------------------------------------------------------------
// Public C API
// -----------------------------------------------------------------------------

extern "C" {

MCP_Server MCP_CALL mcp_create(
    const char* host,
    int port,
    const char* name,
    const char* version)
{
    clear_error();

    try
    {
        if (port < 1 || port > 65535)
        {
            set_error("Invalid port number");
            return nullptr;
        }

        std::unique_ptr<MCP_ServerImpl> impl(
            new MCP_ServerImpl(host, port, name, version)
        );

        // Restore the original, explicit protocol registration.
        impl->server.set_capabilities({
            {"tools", mcp::json::object()}
        });

        impl->server.register_method(
            "tools/list",
            &handle_tools_list
        );

        impl->server.register_method(
            "tools/call",
            &handle_tools_call
        );

        // Register native tools in our own registry. tools/list and
        // tools/call expose and execute this registry.
        register_engine_info_tool(impl.get());
        register_snapshot_api_tools(impl.get());

        MCP_ServerImpl* expected = nullptr;

        if (!g_server.compare_exchange_strong(expected, impl.get()))
        {
            set_error("An MCP server already exists");
            return nullptr;
        }

        return impl.release();
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error creating MCP server");
    }

    return nullptr;
}

int MCP_CALL mcp_start(MCP_Server handle)
{
    clear_error();

    if (!handle)
    {
        set_error("Invalid server handle");
        return 0;
    }

    try
    {
        MCP_ServerImpl* srv = static_cast<MCP_ServerImpl*>(handle);

        if (srv->server.is_running())
            return 1;

        srv->stopping.store(false);

        if (!srv->server.start(false))
        {
            set_error("Failed to start MCP server");
            return 0;
        }

        return 1;
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error starting MCP server");
    }

    return 0;
}

void MCP_CALL mcp_stop(MCP_Server handle)
{
    clear_error();

    if (!handle)
        return;

    try
    {
        MCP_ServerImpl* srv = static_cast<MCP_ServerImpl*>(handle);

        srv->stopping.store(true);
        srv->server.stop();
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error stopping MCP server");
    }
}

void MCP_CALL mcp_destroy(MCP_Server handle)
{
    clear_error();

    if (!handle)
        return;

    MCP_ServerImpl* srv = static_cast<MCP_ServerImpl*>(handle);

    try
    {
        srv->stopping.store(true);
        srv->server.stop();

        MCP_ServerImpl* expected = srv;
        g_server.compare_exchange_strong(expected, nullptr);

        delete srv;
    }
    catch (const std::exception& e)
    {
        set_error(e.what());
    }
    catch (...)
    {
        set_error("Unknown error destroying MCP server");
    }
}

int MCP_CALL mcp_is_running(MCP_Server handle)
{
    if (!handle)
        return 0;

    try
    {
        MCP_ServerImpl* srv = static_cast<MCP_ServerImpl*>(handle);
        return srv->server.is_running() ? 1 : 0;
    }
    catch (...)
    {
        return 0;
    }
}

const char* MCP_CALL mcp_last_error(void)
{
    return g_last_error.c_str();
}

void MCP_CALL mcp_clear_error(void)
{
    clear_error();
}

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

} // extern "C"
