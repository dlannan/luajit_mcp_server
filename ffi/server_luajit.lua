local ffi  = require( "ffi" )

local server_luajit_filename = "server_luajit"

local libs = {
   OSX     = { x64 = server_luajit_filename.."_macos.so", arm64  = server_luajit_filename.."_macos_arm64.so" },
   Windows = { x64 = server_luajit_filename..".dll" },
   Linux   = { x64 = "./bin/linux/lib"..server_luajit_filename..".so", arm = "./bin/linux/lib"..server_luajit_filename..".so" },
   BSD     = { x64 = server_luajit_filename..".so" },
   POSIX   = { x64 = server_luajit_filename..".so" },
   Other   = { x64 = server_luajit_filename..".so" },
}

local lib  = libs[ ffi.os ][ ffi.arch ]
local server_luajit   = ffi.load( lib )

-- load lcpp (ffi.cdef wrapper turned on per default)
-- local lcpp = require("tools.lcpp") -- Note: Can use this to load headers if needed.

-- just use LuaJIT ffi and lcpp together
HEADER_PATH = HEADER_PATH or ""
ffi.cdef([[
// Server life cycle
typedef void* MCP_Server;

MCP_Server mcp_create(const char* host, int port,
                      const char* name, const char* version);

int  mcp_start(MCP_Server server);
void mcp_stop(MCP_Server server);
void mcp_destroy(MCP_Server server);
int  mcp_is_running(MCP_Server server);

// Engine information and API Registration
int mcp_set_engine_info(MCP_Server server, const char* json);

int mcp_add_apis(MCP_Server server,
                 const char* api_type,
                 const char* apis_json);

int mcp_set_extension_constraints(MCP_Server server,
                                  const char* json);

int mcp_commit_api_snapshot(MCP_Server server);

// Source integration
int mcp_add_source(MCP_Server server,
                   const char* name,
                   const char* segment,
                   const char* description,
                   const char* source);

int mcp_add_source_index(MCP_Server server,
                         const char* json);

// Engine process management 
int mcp_engine_start(MCP_Server server,
                     const char* config_json);

int mcp_engine_stop(MCP_Server server);
int mcp_engine_restart(MCP_Server server);

int mcp_engine_is_running(MCP_Server server);

// Feedback
int mcp_engine_get_output(MCP_Server server,
                          char* buffer,
                          size_t capacity);

int mcp_engine_get_errors(MCP_Server server,
                          char* buffer,
                          size_t capacity);

int mcp_engine_get_status(MCP_Server server,
                          char* buffer,
                          size_t capacity);

// Snapshots 
int mcp_begin_api_snapshot(MCP_Server server);

int mcp_set_engine_info(
    MCP_Server server,
    const char* engine_info_json
);

int mcp_add_apis(
    MCP_Server server,
    const char* api_type,
    const char* apis_json
);

int mcp_set_extension_constraints(
    MCP_Server server,
    const char* constraints_json
);

int mcp_commit_api_snapshot(MCP_Server server);
void mcp_abort_api_snapshot(MCP_Server server);

// Error 
const char * mcp_last_error();

]])

return server_luajit