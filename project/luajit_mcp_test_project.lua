local ffi = require("ffi")

local srv = require("ffi.server_luajit")
local json = require("lua.json")

ffi.cdef[[
    void Sleep(unsigned int ms);
]]

local port = 3001

local function log(...)
    print("[MCP test]", ...)
end

local function check(result, operation)
    if result == 0 or result == nil then
        local message = ffi.string(srv.mcp_last_error())
        error(operation .. " failed: " .. (message ~= "" and message or "unknown error"))
    end
    return result
end

-- Note: Will add per line "cleanstring" so that loaded files cant results in bad strings
local PROJECT = "./project/funluajit/"

local function loadstr(path)
    local outstr = ""
    for line in io.lines (PROJECT..path) do
        outstr = string.format("%s%s\n", outstr, line)
    end 
    return outstr
end

local server = srv.mcp_create(
    "127.0.0.1",
    port,
    "FunLuaJIT API Test",
    "1.0.0"
)

if server == nil then
    error("mcp_create failed: " .. ffi.string(srv.mcp_last_error()))
end

local function cleanup()
    if server ~= nil then
        srv.mcp_stop(server)
        srv.mcp_destroy(server)
        server = nil
    end
end

local ok, err = xpcall(function()
    log("Created server; registering test snapshot")

    check(srv.mcp_begin_api_snapshot(server), "mcp_begin_api_snapshot")

    local engine_info = [=[
    {
        "name": "FunLuajit",
        "version": "0.1.0",
        "build": "snapshot-test",
        "description": "Simple luajit + SDL toolkit engine for testing."
    }
    ]=]

    check(srv.mcp_set_engine_info(server, engine_info), "mcp_set_engine_info" )

    -- Each API entry deliberately contains fields that should be preserved
    -- by get_api, including a multiline source string.
    local engine_apis = 
    {
        {
            name = "create_window",
            segment = "window",
            version = "1.2",
            description = "Creates the application window.",
            parameters = {
                { name = "width", type = "integer" },
                { name = "height", type = "integer" },
                { name = "title", type = "string" }
            },
            returns = "window handle",
            source = "function create_window(width, height, title)\n    return window.create(width, height, title)\nend"
        },
        {
            name = "get_delta_time",
            segment = "time",
            version = "1.0",
            description = "Returns frame delta time in seconds.",
            parameters = {},
            returns = "number",
            source = "function get_delta_time()\n    return timer.delta()\nend"
        }
    }

    local ffi_apis_tbl = {
        {
            name = "AntTweakBar",
            segment = "AntTweakBar",
            version = "1.0",
            description = "AntTweakBar ffi interface for funluajit.",
            path = "./project/funluajit/ffi/assimp.lua",
            source = loadstr("ffi/AntTweakBar.lua")
        },
        {
            name = "assimp",
            segment = "assimp",
            version = "1.0",
            description = "AssimpLib - Asset Import Library for loading 3D data.",
            path = "./project/funluajit/ffi/assimp.lua",
            source = loadstr("ffi/assimp.lua")
        },
        {
            name = "egl",
            segment = "egl",
            version = "1.0",
            description = "EGL - Embedded System Graphics Library.",
            path = "./project/funluajit/ffi/egl.lua",
            source = loadstr("ffi/egl.lua")
        },
        {
            name = "OpenGLES2",
            segment = "OpenGLES2",
            version = "1.0",
            description = "OpenGLES2 - OpenGLES library for embeded systems.",
            path = "./project/funluajit/ffi/OpenGLES2.lua",
            source = loadstr("ffi/OpenGLES2.lua")
        },
        {
            name = "sdl_image",
            segment = "sdl_image",
            version = "1.0",
            description = "SDL_Image - Simple Direct Layer image library.",
            path = "./project/funluajit/ffi/sdl_image.lua",
            source = loadstr("ffi/sdl_image.lua")
        },
        {
            name = "sdl",
            segment = "sdl",
            version = "1.0",
            description = "SDL - Simple Direct Layer rendering library.",
            path = "./project/funluajit/ffi/sdl.lua",
            source = loadstr("ffi/sdl.lua")
        }
    }

    local fsm_apis_tbl =
    {
        {
            name = "extension_lifecycle",
            segment = "fsm",
            version = "1.0",
            description = "Required lifecycle callbacks for an engine extension.",
            methods = { "Init", "Begin", "Update", "Render", "Finish"},
            source = "function Init() end\nfunction Begin() end\nfunction Update(dt) end\nfunction Render() end\nfunction Finish() end"
        }
    }

    local constraints =
    {
        required_callbacks = {"Init", "Begin", "Update", "Render", "Finish"},
        callback_order = {"Init", "Begin", "Update", "Render", "Finish"},
        notes = "Synthetic constraints for MCP snapshot testing."
    }

    local sources_tbl  = 
    {
        { source = loadstr("byt3d/math/Maths.lua"), path =  "byt3d/math/Maths.lua" },
        { source = loadstr("byt3d/math/Matrix44.lua"), path = "byt3d/math/Matrix44.lua" },

        { source = loadstr("byt3d/scripts/platform/clipboard.lua"), path = "byt3d/scripts/platform/clipboard.lua" },
        { source = loadstr("byt3d/scripts/platform/setup.lua"), path = "byt3d/scripts/platform/setup.lua" },
        { source = loadstr("byt3d/scripts/platform/statemanager.lua"), path = "byt3d/scripts/platform/statemanager.lua" },
        { source = loadstr("byt3d/scripts/platform/windows.lua"), path = "byt3d/scripts/platform/windows.lua" },
        { source = loadstr("byt3d/scripts/platform/wm.lua"), path = "byt3d/scripts/platform/wm.lua" },
    }

    check(srv.mcp_add_apis(server, "engine", json.encode(engine_apis)), "mcp_add_apis(engine)")
    check(srv.mcp_add_apis(server, "ffi", json.encode(ffi_apis_tbl)), "mcp_add_apis(ffi)")
    check(srv.mcp_add_apis(server, "fsm", json.encode(fsm_apis_tbl)), "mcp_add_apis(fsm)")

    check(srv.mcp_add_sources(server, json.encode(sources_tbl)), "mcp_add_sources()")

    check(srv.mcp_set_extension_constraints(server, json.encode(constraints)), "mcp_set_extension_constraints" )
    check(srv.mcp_commit_api_snapshot(server), "mcp_commit_api_snapshot")

    log("Snapshot committed")

    check(srv.mcp_start(server), "mcp_start")

    log("Server running at http://127.0.0.1:" .. port)
    log("Connect MCP Inspector to the server, then test list_apis and get_api.")
    log("Press ENTER here to stop the server.")

    io.read("*l")
end, debug.traceback)

cleanup()

if not ok then
    io.stderr:write(err .. "\n")
    os.exit(1)
end

log("Server stopped cleanly")
