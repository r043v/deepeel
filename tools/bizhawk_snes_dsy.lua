-- BizHawk 2.5.2 Libsnes capture. The runner prepends the session settings.
local mappings = {
    {"wram", "WRAM"}, {"vram", "VRAM"}, {"aram", "APURAM"},
    {"oam", "OAM"}, {"cgram", "CGRAM"}, {"sram", "CARTRAM"},
}
local domains = {}
local output

local function setup()
    assert(emu.getsystemid() == "SNES" and emu.framecount() == 0,
           "expected a fresh SNES core")
    assert(movie.mode() == "PLAY", "BizHawk movie is not in playback mode")
    local available = {}
    for _, name in pairs(memory.getmemorydomainlist()) do available[name] = true end
    for _, mapping in ipairs(mappings) do
        local name = mapping[2]
        if available[name] then
            local size = memory.getmemorydomainsize(name)
            if size > 0 then
                domains[#domains + 1] = {mapping[1], size, function(offset, count)
                    local raw = memory.readbyterange(offset, count, name)
                    local bytes = {}
                    for i = 1, count do bytes[i] = raw[i - 1] end
                    return bytes
                end}
            end
        end
    end
    assert(#domains >= 5, "Libsnes memory mappings unavailable")
    output = assert(io.open(capture_path, "wb"))
    assert(output:write("DSY2"))
end

local function capture(frame)
    local mode = movie.mode()
    assert(mode == "PLAY" or (mode == "FINISHED" and frame == movie.length()),
           "BizHawk movie stopped playing")
    assert(emu.framecount() == frame, "unexpected BizHawk movie frame " .. emu.framecount())
    if should_capture(frame) then write_frame(output, frame, domains) end
    if checkpoints[frame] then savestate.save(checkpoints[frame]) end
end

local function checked(fn, ...)
    local ok, message = pcall(fn, ...)
    if not ok then
        local error_file = assert(io.open(error_path, "w"))
        error_file:write(message, "\n")
        error_file:close()
        client.exitCode(2)
    end
    return ok
end

if not checked(setup) then return end
for frame = 1, last_frame do
    emu.frameadvance()
    if not checked(capture, frame) then return end
end
assert(output:close())
client.exit()
