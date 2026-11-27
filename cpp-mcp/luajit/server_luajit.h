
#ifndef SERVER_LUAJIT_H
#define SERVER_LUAJIT_H

#include <stddef.h>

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

#ifdef SERVER_LUAJIT_EXPORTS
    #define MCP_API __declspec(dllexport)
#else
    #define MCP_API __declspec(dllimport)
#endif

#define MCP_CALL __cdecl

struct APISnapshot;

// -----------------------------------------------------------------------------
// Server wrapper and native tool registry
// -----------------------------------------------------------------------------
struct RegisteredTool
{
    mcp::json definition;

    // Returns the MCP content array for the tool result.
    std::function<mcp::json( const mcp::json&, const std::string&)> handler;
};

struct SourceEntry
{
    std::string path;
    std::string category;
    std::string description;
    std::string language;
    std::string source;
};

struct APISnapshot
{
    mcp::json engine_info = mcp::json::object();
    mcp::json extension_constraints = mcp::json::object();
    std::map<std::string, mcp::json> apis;

    bool has_engine_info = false;
    bool has_extension_constraints = false;

    std::map<std::string, SourceEntry> sources;

    void clear()
    {
        engine_info = mcp::json::object();
        extension_constraints = mcp::json::object();
        apis.clear();
        sources.clear();

        has_engine_info = false;
        has_extension_constraints = false;
    }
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
    MCP_ServerImpl( const char* host, int port, const char* name, const char* version);
};


#ifdef __cplusplus
extern "C" {
#endif

typedef void* MCP_Server;

// ------------------------------------------------------------
// Server lifecycle
// ------------------------------------------------------------

MCP_API MCP_Server MCP_CALL mcp_create( const char* host, int port, const char* name, const char* version );
MCP_API int MCP_CALL mcp_start(MCP_Server server);
MCP_API void MCP_CALL mcp_stop(MCP_Server server);
MCP_API void MCP_CALL mcp_destroy(MCP_Server server);
MCP_API int MCP_CALL mcp_is_running(MCP_Server server);

#ifdef __cplusplus
}
#endif

#endif
