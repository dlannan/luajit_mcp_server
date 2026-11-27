local ffi = require("ffi")

local srv = require("ffi.server_luajit")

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

local server = srv.mcp_create(
    "127.0.0.1",
    port,
    "LuaJIT API Snapshot Test",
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
        "name": "Test Engine",
        "version": "0.1.0",
        "build": "snapshot-test",
        "description": "Synthetic engine metadata used to test the MCP API tools."
    }
    ]=]

    check(
        srv.mcp_set_engine_info(server, engine_info),
        "mcp_set_engine_info"
    )

    -- Each API entry deliberately contains fields that should be preserved
    -- by get_api, including a multiline source string.
    local engine_apis = [=[
    [
        {
            "name": "create_window",
            "segment": "window",
            "version": "1.2",
            "description": "Creates the application window.",
            "parameters": [
                { "name": "width", "type": "integer" },
                { "name": "height", "type": "integer" },
                { "name": "title", "type": "string" }
            ],
            "returns": "window handle",
            "source": "function create_window(width, height, title)\n    return window.create(width, height, title)\nend"
        },
        {
            "name": "get_delta_time",
            "segment": "time",
            "version": "1.0",
            "description": "Returns frame delta time in seconds.",
            "parameters": [],
            "returns": "number",
            "source": "function get_delta_time()\n    return timer.delta()\nend"
        }
    ]
    ]=]

    local ffi_apis = [=[
    [
        {
            "name": "sokol_app",
            "segment": "sokol",
            "version": "1.0",
            "description": "Sokol application and window FFI declarations.",
            "header": "sokol_app.h",
            "source": "ffi.cdef[[\n    void sapp_run(const sapp_desc* desc);\n    int sapp_width(void);\n    int sapp_height(void);\n]]"
        },
        {
            "name": "nuklear",
            "segment": "ui",
            "version": "1.0",
            "description": "Nuklear UI FFI declarations.",
            "header": "nuklear.h",
            "source": "ffi.cdef[[\n    void nk_begin(struct nk_context* ctx, const char* title, struct nk_rect bounds, nk_flags flags);\n    void nk_end(struct nk_context* ctx);\n]]"
        }
    ]
    ]=]

    local fsm_apis = [=[
    [
        {
            "name": "extension_lifecycle",
            "segment": "fsm",
            "version": "1.0",
            "description": "Required lifecycle callbacks for an engine extension.",
            "methods": ["Init", "Begin", "Update", "Render", "Finish"],
            "source": "function Init() end\nfunction Begin() end\nfunction Update(dt) end\nfunction Render() end\nfunction Finish() end"
        }
    ]
    ]=]

    local constraints = [=[
    {
        "required_callbacks": ["Init", "Begin", "Update", "Render", "Finish"],
        "callback_order": ["Init", "Begin", "Update", "Render", "Finish"],
        "notes": "Synthetic constraints for MCP snapshot testing."
    }
    ]=]

    check(srv.mcp_add_apis(server, "engine", engine_apis), "mcp_add_apis(engine)")
    check(srv.mcp_add_apis(server, "ffi", ffi_apis), "mcp_add_apis(ffi)")
    check(srv.mcp_add_apis(server, "fsm", fsm_apis), "mcp_add_apis(fsm)")

    check(
        srv.mcp_set_extension_constraints(server, constraints),
        "mcp_set_extension_constraints"
    )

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
