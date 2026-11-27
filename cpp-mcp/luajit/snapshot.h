#ifndef MCP_SNAPSHOT_H
#define MCP_SNAPSHOT_H

#include "server_luajit.h"

// -----------------------------------------------------------------------------
// API snapshot
// -----------------------------------------------------------------------------

#ifdef __cplusplus
extern "C" {
#endif

// ------------------------------------------------------------
// API snapshot management
// ------------------------------------------------------------

MCP_API int MCP_CALL mcp_begin_api_snapshot( MCP_Server server );
MCP_API int MCP_CALL mcp_set_engine_info(MCP_Server server, const char* engine_info_json );
MCP_API int MCP_CALL mcp_add_apis( MCP_Server server, const char* api_type, const char* apis_json );
MCP_API int MCP_CALL mcp_set_extension_constraints( MCP_Server server, const char* constraints_json );
MCP_API int MCP_CALL mcp_commit_api_snapshot( MCP_Server server );
MCP_API void MCP_CALL mcp_abort_api_snapshot( MCP_Server server );

MCP_API int MCP_CALL mcp_add_sources( MCP_Server server, const char* sources_json );

#ifdef __cplusplus
}
#endif

void register_snapshot_api_tools(MCP_ServerImpl* impl);

mcp::json list_apis( MCP_ServerImpl* impl, const mcp::json& params, const std::string&);
mcp::json get_api( MCP_ServerImpl* impl,const mcp::json& params, const std::string&);

#endif