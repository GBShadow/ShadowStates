-- Host test runner for ShadowStates modernization (LuaJIT).
-- Usage: luajit scripts/test-shadowstates.lua <group>

local group = arg[1]
local src_dir = "pspstates_v2_src/src/pspstates_v2_src"
local build_dir = "tests/host/build"

local groups = {
    profile = {
        sources = {
            src_dir .. "/runtime_profile.c",
            "tests/host/test_profile.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    hooks = {
        sources = {
            src_dir .. "/runtime_profile.c",
            src_dir .. "/runtime_hooks.c",
            "tests/host/test_hooks.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    memory = {
        sources = {
            src_dir .. "/runtime_memory.c",
            "tests/host/test_memory.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    path = {
        sources = {
            src_dir .. "/state_path.c",
            "tests/host/test_path.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    capacity = {
        sources = {
            src_dir .. "/state_capacity.c",
            "tests/host/test_capacity.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    storage = {
        sources = {
            src_dir .. "/runtime_memory.c",
            src_dir .. "/state_path.c",
            src_dir .. "/state_capacity.c",
            src_dir .. "/save_preflight.c",
            "tests/host/test_preflight.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    format = {
        sources = {
            src_dir .. "/state_format.c",
            "tests/host/test_format.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    storage_io = {
        sources = {
            src_dir .. "/state_write.c",
            src_dir .. "/state_publish.c",
            "tests/host/test_storage_io.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    load_preflight = {
        sources = {
            src_dir .. "/state_format.c",
            src_dir .. "/load_preflight.c",
            "tests/host/test_load_preflight.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    codec = {
        sources = {
            src_dir .. "/load_processing_data_src/fastlz_decompress.c",
            src_dir .. "/save_processing_data_src/fastlz_compress.c",
            "tests/host/test_codec.c",
        },
        includes = { src_dir, src_dir .. "/load_processing_data_src", src_dir .. "/save_processing_data_src" },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
        extra_flags = { "-Wno-unused-function", "-Wno-sign-compare" },
    },
    runtime = {
        sources = {
            src_dir .. "/state_operation.c",
            src_dir .. "/controls_home.c",
            src_dir .. "/state_diagnostics.c",
            src_dir .. "/state_feedback.c",
            "tests/host/test_runtime.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
    osd = {
        sources = {
            src_dir .. "/osd_ui.c",
            "tests/host/test_osd.c",
        },
        includes = { src_dir },
        defines = { "SHADOWSTATES_HOST_TEST=1" },
    },
}

if not group or not groups[group] then
    io.stderr:write("Usage: luajit scripts/test-shadowstates.lua <group>\n")
    io.stderr:write("Available groups: profile, hooks, memory, path, capacity, storage, format, storage_io, load_preflight, codec, runtime, osd\n")
    os.exit(2)
end

local is_windows = package.config:sub(1, 1) == "\\"
local exe_ext = is_windows and ".exe" or ""

local function ensure_dir(path)
    local cmd
    if is_windows then
        cmd = string.format('if not exist "%s" mkdir "%s"', path:gsub("/", "\\"), path:gsub("/", "\\"))
    else
        cmd = string.format('mkdir -p "%s"', path)
    end
    local ok = os.execute(cmd)
    return ok == 0 or ok == true
end

local function quote(s)
    return '"' .. s .. '"'
end

local function run(cmd)
    print(">> " .. cmd)
    local ok = os.execute(cmd)
    if ok ~= 0 and ok ~= true then
        io.stderr:write("Command failed: " .. cmd .. "\n")
        os.exit(1)
    end
end

ensure_dir(build_dir)

local cfg = groups[group]
local bin = build_dir .. "/test_" .. group .. exe_ext
local parts = { "gcc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror" }

for _, inc in ipairs(cfg.includes or {}) do
    parts[#parts + 1] = "-I" .. quote(inc)
end
for _, def in ipairs(cfg.defines or {}) do
    parts[#parts + 1] = "-D" .. def
end
for _, flag in ipairs(cfg.extra_flags or {}) do
    parts[#parts + 1] = flag
end
for _, src in ipairs(cfg.sources) do
    parts[#parts + 1] = quote(src)
end
parts[#parts + 1] = "-o"
parts[#parts + 1] = quote(bin)

run(table.concat(parts, " "))
run(quote(is_windows and bin:gsub("/", "\\") or ("./" .. bin)))
