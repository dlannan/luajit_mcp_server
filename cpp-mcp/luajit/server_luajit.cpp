#define SERVER_LUAJIT_EXPORTS

#include "server_luajit.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "diagnostics.h"
#include "protocol.h"
#include "snapshot.h"
#include "engine.h"
#include "sources.h"

// -----------------------------------------------------------------------------
// Configuration
// -----------------------------------------------------------------------------

mcp::server::configuration make_config( const char* host, int port, const char* name, const char* version)
{
    mcp::server::configuration config;

    config.host = (host && *host) ? host : "127.0.0.1";
    config.port = port;
    config.name = (name && *name) ? name : "LuaJIT MCP Server";
    config.version = (version && *version) ? version : "1.0.0";

    return config;
}

MCP_ServerImpl::MCP_ServerImpl( const char* host, int port, const char* name, const char* version)
    : server(make_config(host, port, name, version))
{
}


// The original cpp-mcp integration used static protocol handlers and one
// active server instance. Keep that arrangement: tools/list and tools/call
// are registered once on the server, and find the instance through this
// pointer when a request arrives.
std::atomic<MCP_ServerImpl*> g_server{ nullptr };

// -----------------------------------------------------------------------------
// Public C API
// -----------------------------------------------------------------------------

extern "C" {

MCP_Server MCP_CALL mcp_create( const char* host, int port, const char* name, const char* version)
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
        register_source_tools(impl.get());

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


} // extern "C"
