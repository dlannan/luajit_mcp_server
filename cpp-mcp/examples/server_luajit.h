
#ifndef SERVER_LUAJIT_H
#define SERVER_LUAJIT_H

#include <stddef.h>

#ifdef SERVER_LUAJIT_EXPORTS
    #define MCP_API __declspec(dllexport)
#else
    #define MCP_API __declspec(dllimport)
#endif

#define MCP_CALL __cdecl

#ifdef __cplusplus
extern "C" {
#endif

typedef void* MCP_Server;

// ------------------------------------------------------------
// Server lifecycle
// ------------------------------------------------------------

MCP_API MCP_Server MCP_CALL mcp_create(
    const char* host,
    int port,
    const char* name,
    const char* version
);

MCP_API int MCP_CALL mcp_start(MCP_Server server);
MCP_API void MCP_CALL mcp_stop(MCP_Server server);
MCP_API void MCP_CALL mcp_destroy(MCP_Server server);
MCP_API int MCP_CALL mcp_is_running(MCP_Server server);

// ------------------------------------------------------------
// API snapshot management
// ------------------------------------------------------------

MCP_API int MCP_CALL mcp_begin_api_snapshot(
    MCP_Server server
);

MCP_API int MCP_CALL mcp_set_engine_info(
    MCP_Server server,
    const char* engine_info_json
);

MCP_API int MCP_CALL mcp_add_apis(
    MCP_Server server,
    const char* api_type,
    const char* apis_json
);

MCP_API int MCP_CALL mcp_set_extension_constraints(
    MCP_Server server,
    const char* constraints_json
);

MCP_API int MCP_CALL mcp_commit_api_snapshot(
    MCP_Server server
);

MCP_API void MCP_CALL mcp_abort_api_snapshot(
    MCP_Server server
);

// ------------------------------------------------------------
// Error information
// ------------------------------------------------------------

MCP_API const char* MCP_CALL mcp_last_error(void);
MCP_API void MCP_CALL mcp_clear_error(void);

#ifdef __cplusplus
}
#endif

#endif
