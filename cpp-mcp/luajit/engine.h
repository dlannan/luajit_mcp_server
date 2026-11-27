#ifndef MCP_ENGINE_H
#define MCP_ENGINE_H

#include "server_luajit.h"

// ------------------------------------------------------------
// Engine information
// ------------------------------------------------------------

mcp::json get_engine_info( MCP_ServerImpl* impl, const mcp::json&, const std::string&);
void register_engine_info_tool(MCP_ServerImpl* impl);

#endif