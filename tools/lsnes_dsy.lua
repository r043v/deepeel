-- lsnes rr2-beta23 frame capture. The runner prepends the session settings.
local mappings = {
    {"wram", "WRAM"}, {"vram", "VRAM"}, {"aram", "APURAM"},
    {"oam", "OAM"}, {"cgram", "CGRAM"}, {"sram", "SRAM"},
    {"sa1_iram", "SA1IRAM"},
}
local output
local timing
local next_frame = first_frame
local pending_save

local function capture(frame)
    local domains = {}
    local available = {}
    for _, name in ipairs(memory2()) do available[name] = true end
    for _, mapping in ipairs(mappings) do
        if available[mapping[2]] then
            local area = memory2[mapping[2]]
            local size = area:info().size
            if size > 0 then
                domains[#domains + 1] = {mapping[1], size, function(offset, count)
                    return area:readregion(offset, count)
                end}
            end
        end
    end
    assert(#domains >= 5, "SNES memory mappings unavailable")
    local regs = memory.getregisters()
    -- Match the byte order of scpu_regs in the SNES machine adapter.
    local cpu = le(regs.pc, 2) .. le(regs.pb, 1) .. le(regs.s, 2)
        .. le(regs.p, 1) .. le(regs.e, 1) .. le(regs.a, 2)
        .. le(regs.x, 2) .. le(regs.y, 2) .. le(regs.d, 2) .. le(regs.db, 1)
    domains[#domains + 1] = {"scpu_regs", #cpu, function()
        return {cpu:byte(1, #cpu)}
    end}
    local vcounter = le(regs.vcounter, 2)
    domains[#domains + 1] = {"vcounter", #vcounter, function()
        return {vcounter:byte(1, #vcounter)}
    end}
    write_frame(output, frame, domains)
end

local function finish()
    assert(output:close())
    output = nil
    if timing then assert(timing:close()) end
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
    assert(not pending_save, "lsnes crossed a video-frame boundary while saving checkpoint " ..
           tostring(pending_save))
    if frame < first_frame or frame > last_frame then return end
    assert(movie.readonly(), "lsnes movie is not in playback mode")
    assert(frame == next_frame, "unexpected lsnes movie frame " .. frame)
    if not output then
        output = assert(io.open(capture_path, "wb"))
        assert(output:write("DSY2"))
    end
    if should_capture(frame) then capture(frame) end
    next_frame = next_frame + 1
    if checkpoints[frame] then
        pending_save = frame
        exec("save-state " .. checkpoints[frame])
    elseif frame == last_frame then
        finish()
    end
end

local function checked(fn, ...)
    local ok, message = pcall(fn, ...)
    if not ok then
        local error_file = assert(io.open(error_path, "w"))
        error_file:write(message, "\n")
        error_file:close()
        exec("quit-emulator")
    end
end

function on_frame_emulated()
    checked(on_movie_frame)
end

if timing_path then
    timing = open_timing(timing_path)
    local function trace(processor, decoded, instruction)
        if not instruction then return end
        local frame = movie.currentframe()
        if frame < first_frame or frame > last_frame then return end
        local pc, a, x, y, sp = decoded:match(
            "^([%.%x]+) .* A:(%x+) X:(%x+) Y:(%x+) S:(%x+)")
        assert(pc, "unsupported lsnes instruction trace: " .. decoded)
        pc = tonumber((pc:gsub("^%.%.", "00")), 16)
        local regs = memory.getregisters()
        write_instruction(timing, frame, regs.vcounter, processor == 0 and "cpu" or "smp",
            regs.hcounter, pc, tonumber(a, 16), tonumber(x, 16), tonumber(y, 16), tonumber(sp, 16))
    end
    local function on_instruction(...)
        checked(trace, ...)
    end
    if not timing_watch_only then
        memory.registertrace(0, on_instruction)
        memory.registertrace(1, on_instruction)
    end
    local function trace_bus(unit, address, value)
        local frame = movie.currentframe()
        if frame < first_frame or frame > last_frame then return end
        local regs = memory.getregisters()
        write_memory_event(timing, frame, regs.vcounter, unit, regs.hcounter, address, value)
    end
    for _, address in ipairs(timing_watch) do
        memory.registerread("BUS", address, function(_, value) checked(trace_bus, "read", address, value) end)
        memory.registerwrite("BUS", address, function(_, value) checked(trace_bus, "write", address, value) end)
    end
end

-- Reference capture is driven by emulated frames and has no wall clock deadline.
exec("set-speed turbo")
