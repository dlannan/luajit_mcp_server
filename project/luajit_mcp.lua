local ffi = require("ffi")
local srv = require("ffi.server_luajit")

ffi.cdef[[
    void Sleep(unsigned int ms);
]]

local PORT = 3001

local server = srv.mcp_create(
    "127.0.0.1",
    PORT,
    "LuaJIT Engine MCP",
    "1.0.0"
)

assert(server ~= nil, "Create failed: " ..
    ffi.string(srv.mcp_last_error()))

assert(srv.mcp_start(server) == 1,
    "Start failed: " .. ffi.string(srv.mcp_last_error()))

print("MCP server running:", srv.mcp_is_running(server))

local function check(result)
    if result == 0 then
        error(ffi.string(srv.mcp_last_error()))
    end
end

check(srv.mcp_begin_api_snapshot(server))

check(srv.mcp_set_engine_info(server, [[
{
    "name": "MyEngine",
    "version": "1.0.0",
    "api_version": 1,
    "description": "LuaJIT game engine",
    "segments": [
        {
            "id": "gfx",
            "name": "Graphics",
            "description": "Rendering and cameras"
        }
    ]
}
]]))

check(srv.mcp_add_apis(server, "engine", [[
[
    {
        "name": "camera",
        "segment": "gfx",
        "description": "Camera interface",
        "source": "local camera = {}"
    }
]
]]))

check(srv.mcp_add_apis(server, "ffi", [=[
[
    {
        "name": "sokol",
        "description": "Sokol rendering API",
        "source": "ffi.cdef[[void sg_begin_pass(void);]]"
    }
]
]=]))

check(srv.mcp_add_apis(server, "fsm", [[
[
    {
        "name": "state_machine",
        "description": "Engine FSM",
        "source": "local FSM = {}"
    }
]
]]))

check(srv.mcp_set_extension_constraints(server, [[
{
    "description": "Extensions must follow the engine FSM lifecycle",
    "required_methods": [
        "Init",
        "Begin",
        "Update",
        "Render",
        "Finish"
    ]
}
]]))

check(srv.mcp_commit_api_snapshot(server))

print("API snapshot committed successfully")

local running = 1
while running == 1 do
    ffi.C.Sleep(10)
    running = srv.mcp_is_running(server)
end

srv.mcp_stop(server)
srv.mcp_destroy(server)

print("MCP server stopped")