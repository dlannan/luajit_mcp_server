
#ifndef MCP_PROTOCOL_H
#define MCP_PROTOCOL_H

#include "server_luajit.h"

mcp::json MCP_CALL handle_tools_list( const mcp::json&, const std::string&);
mcp::json MCP_CALL handle_tools_call( const mcp::json& params, const std::string& session_id);

#endif