-- Drives the movie and takes the finished screen; the RAM, SRAM and palette dumps
-- come from the MAME-native capture (neogeo_bizhawk_mame.lua) through the hook.
local root = assert(os.getenv("DP_NG_REF_WORK"))
local first = assert(tonumber(os.getenv("DP_NG_FIRST")))
local last = assert(tonumber(os.getenv("DP_NG_LAST")))
local length = assert(tonumber(os.getenv("DP_NG_MOVIE_FRAMES")))
local bus = "m68000 : System Bus"
assert(emu.getsystemid() == "Arcade")
assert(movie.isloaded() and movie.length() == length)
assert(emu.framecount() == 0)
assert(memory.getmemorydomainsize(bus) >= 0xd10000)

-- DP_NG_PROFILE=1: per-phase wall time (ms/frame) written to <work>/profile at the end
local prof = os.getenv("DP_NG_PROFILE") == "1" and {advance = 0, dump = 0, shot = 0, n = 0} or nil
local clock = os.clock
for frame = 1, last do
    local t0 = prof and clock()
    emu.frameadvance()
    if prof then prof.advance = prof.advance + clock() - t0; t0 = clock() end
    assert(emu.framecount() == frame)
    if frame == 1 or frame % 600 == 0 then
        local progress = assert(io.open(root .. "/progress", "w"))
        assert(progress:write(frame))
        assert(progress:close())
    end
    if frame >= first then
        local path = root .. "/" .. frame
        if prof then prof.dump = prof.dump + clock() - t0; t0 = clock() end
        if os.getenv("DP_NG_PNG") == "1" then client.screenshot(path .. ".png") end   -- the hook writes the raw frame (<frame>.raw)
        if prof then prof.shot = prof.shot + clock() - t0; prof.n = prof.n + 1 end
        if os.getenv("DP_NG_PNG") == "1" then assert(assert(io.open(path .. ".ready", "wb")):close()) end   -- frames themselves arrive through the pipe
    end
end

if os.getenv("DP_NG_PLAY") == "1" then   -- visible run: keep the emulator open on the last frame
    while true do emu.frameadvance() end
end

if prof then
    local f = assert(io.open(root .. "/profile", "w"))
    f:write(string.format("frames=%d advance_ms=%.2f dump_ms=%.2f screenshot_ms=%.2f\n", prof.n,
        1000 * prof.advance / last, 1000 * prof.dump / math.max(prof.n, 1), 1000 * prof.shot / math.max(prof.n, 1)))
    f:close()
end
local done = assert(io.open(root .. "/done", "w"))
assert(done:write(last))
assert(done:close())
client.exit()
