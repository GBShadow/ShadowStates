-- Generates a sanitized build provenance report for ShadowStates (LuaJIT).
-- Usage: luajit scripts/build-manifest.lua [output_path]

local out_path = arg[1] or ".specs/features/modernizacao-runtime/build-manifest.md"
local is_windows = package.config:sub(1, 1) == "\\"

local function capture(cmd)
    local p = io.popen(cmd)
    if not p then return "UNAVAILABLE" end
    local out = p:read("*a") or ""
    p:close()
    return (out:gsub("^%s+", ""):gsub("%s+$", ""))
end

local function sha256_file(path)
    local f = io.open(path, "rb")
    if not f then return "MISSING" end
    f:close()
    if is_windows then
        local out = capture(string.format('certutil -hashfile "%s" SHA256', path:gsub("/", "\\")))
        for line in out:gmatch("[^\r\n]+") do
            local hex = line:match("^([0-9a-fA-F ]+)$")
            if hex then
                local clean = hex:gsub("%s+", ""):lower()
                if #clean == 64 then return clean end
            end
        end
        return "ERROR"
    else
        local out = capture(string.format('sha256sum "%s"', path))
        return out:match("^(%x+)") or "ERROR"
    end
end

local commit = capture("git rev-parse --short HEAD")
local docker_ver = capture("docker info --format '{{.ServerVersion}}' 2>&1")
local image_digest = capture("docker image inspect --format '{{index .RepoDigests 0}}' pspdev/pspdev:latest 2>&1")
local gcc_ver = capture("docker run --rm pspdev/pspdev:latest psp-gcc --version 2>&1")
gcc_ver = gcc_ver:match("([^\r\n]+)") or gcc_ver

local files = {
    "pspstates_v2_src/src/pspstates_v2_src/pspstates.prx",
    "pspstates_v2_src/src/pspstates_v2_src/save_processing_data.c",
    "pspstates_v2_src/src/pspstates_v2_src/load_processing_data.c",
}

local lines = {
    "# Manifesto de Build — ShadowStates",
    "",
    "- **Commit base:** `" .. commit .. "`",
    "- **Docker daemon:** `" .. docker_ver .. "`",
    "- **Imagem Docker:** `" .. image_digest .. "`",
    "- **Toolchain MIPS:** `" .. gcc_ver .. "`",
    "- **Escopo:** apenas hashes de artefatos de build; zero firmware, jogos ou dumps de RAM.",
    "",
    "| Artefato | SHA-256 |",
    "| --- | --- |",
}

for _, path in ipairs(files) do
    lines[#lines + 1] = string.format("| `%s` | `%s` |", path, sha256_file(path))
end

lines[#lines + 1] = ""

local f = assert(io.open(out_path, "wb"))
f:write(table.concat(lines, "\n"))
f:close()
print("Wrote build manifest: " .. out_path)
