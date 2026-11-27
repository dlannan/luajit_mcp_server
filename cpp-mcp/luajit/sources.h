#ifndef MCP_SOURCES_H
#define MCP_SOURCES_H

#include "server_luajit.h"

// -----------------------------------------------------------------------------
// Source catalogue
// -----------------------------------------------------------------------------

#ifdef __cplusplus
extern "C" {
#endif

// ------------------------------------------------------------
// Source registration
// ------------------------------------------------------------

MCP_API int MCP_CALL mcp_add_sources(MCP_Server server, const char* sources_json );

#ifdef __cplusplus
}
#endif

// ------------------------------------------------------------
// Source catalogue tools
// ------------------------------------------------------------

void register_source_tools(MCP_ServerImpl* impl);

mcp::json list_sources( MCP_ServerImpl* impl, const mcp::json& params, const std::string& session_id );
mcp::json get_source( MCP_ServerImpl* impl, const mcp::json& params, const std::string& session_id );
mcp::json search_sources( MCP_ServerImpl* impl, const mcp::json& params, const std::string& session_id );

#endif