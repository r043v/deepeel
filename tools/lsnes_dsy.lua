-- lsnes rr2-beta23 frame capture. The runner prepends the session settings.
local unpack_bytes = table.unpack or unpack
local mappings = {
    {"wram", "WRAM"}, {"vram", "VRAM"}, {"aram", "APURAM"},
    {"oam", "OAM"}, {"cgram", "CGRAM"}, {"sram", "SRAM"},
    {"sa1_iram", "SA1IRAM"},
}
local output
local next_frame = first_frame
local pending_save

local function le(value, count)
    local bytes = {}
    for i = 1, count do
        bytes[i] = value % 256
        value = math.floor(value / 256)
    end
    return string.char(unpack_bytes(bytes))
end

local function capture(frame)
    local domains = {}
    local available = {}
    for _, name in ipairs(memory2()) do available[name] = true end
    for _, mapping in ipairs(mappings) do
        if available[mapping[2]] then
            local area = memory2[mapping[2]]
            local size = area:info().size
            if size > 0 then domains[#domains + 1] = {mapping[1], area, size} end
        end
    end
    assert(#domains >= 5, "SNES memory mappings unavailable")
    local regs = memory.getregisters()
    -- Match the byte order of scpu_regs in the SNES machine adapter.
    local cpu = le(regs.pc, 2) .. le(regs.pb, 1) .. le(regs.s, 2)
        .. le(regs.p, 1) .. le(regs.e, 1) .. le(regs.a, 2)
        .. le(regs.x, 2) .. le(regs.y, 2) .. le(regs.d, 2) .. le(regs.db, 1)
    assert(output:write(le(frame, 4), le(#domains + 1, 2)))
    for _, domain in ipairs(domains) do
        local name, area, size = unpack_bytes(domain)
        assert(output:write(le(#name, 1), name, le(size, 4)))
        for offset = 0, size - 1, 4096 do
            local bytes = area:readregion(offset, math.min(4096, size - offset))
            assert(output:write(string.char(unpack_bytes(bytes))))
        end
    end
    local name = "scpu_regs"
    assert(output:write(le(#name, 1), name, le(#cpu, 4), cpu))
end

local function finish()
    assert(output:close())
    output = nil
    exec("quit-emulator")
end

function on_post_save(_, is_state)
    if not pending_save or not is_state then return end
    local finished = pending_save == last_frame
    pending_save = nil
    if finished then finish() end
end

local function on_movie_frame()
    local frame = movie.currentframe()
    if frame < first_frame or frame > last_frame then return end
    assert(not pending_save, "lsnes advanced before saving the requested checkpoint")
    assert(movie.readonly(), "lsnes movie is not in playback mode")
    assert(frame == next_frame, "unexpected lsnes movie frame " .. frame)
    if not output then
        output = assert(io.open(capture_path, "wb"))
        assert(output:write("DSY2"))
    end
    capture(frame)
    next_frame = next_frame + 1
    if checkpoints[frame] then
        pending_save = frame
        exec("save-state " .. checkpoints[frame])
    elseif frame == last_frame then
        finish()
    end
end

function on_frame_emulated()
    local ok, message = pcall(on_movie_frame)
    if not ok then
        local error_file = assert(io.open("capture-error.txt", "w"))
        error_file:write(message, "\n")
        error_file:close()
        exec("quit-emulator")
    end
end
