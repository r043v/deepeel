-- lsnes rr2-beta23 frame capture. The runner prepends the session settings.
local mappings = {
    {"wram", "WRAM"}, {"vram", "VRAM"}, {"aram", "APURAM"},
    {"oam", "OAM"}, {"cgram", "CGRAM"}, {"sram", "SRAM"},
    {"sa1_iram", "SA1IRAM"},
}
local output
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

function on_frame_emulated()
    local ok, message = pcall(on_movie_frame)
    if not ok then
        local error_file = assert(io.open(error_path, "w"))
        error_file:write(message, "\n")
        error_file:close()
        exec("quit-emulator")
    end
end
