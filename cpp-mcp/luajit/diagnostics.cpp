
#define SERVER_LUAJIT_EXPORTS

#include "diagnostics.h"

// -----------------------------------------------------------------------------
// Error handling
// -----------------------------------------------------------------------------

static thread_local std::string g_last_error;

void set_error(const char* message)
{
    g_last_error = message ? message : "Unknown error";
}

void set_error(const std::string& message)
{
    g_last_error = message;
}

void clear_error()
{
    g_last_error.clear();
}

extern "C" {

const char* MCP_CALL mcp_last_error(void)
{
    return g_last_error.c_str();
}

void MCP_CALL mcp_clear_error(void)
{
    clear_error();
}

}