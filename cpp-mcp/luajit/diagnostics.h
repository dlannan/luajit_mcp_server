

#ifndef MCP_DIAGNOSTICS_H
#define MCP_DIAGNOSTICS_H

#include "server_luajit.h"

// ------------------------------------------------------------
// Error information
// ------------------------------------------------------------

void set_error(const char* message);
void set_error(const std::string& message);
void clear_error();


#ifdef __cplusplus
extern "C" {
#endif

MCP_API const char* MCP_CALL mcp_last_error(void);
MCP_API void MCP_CALL mcp_clear_error(void);

#ifdef __cplusplus
}
#endif

#endif