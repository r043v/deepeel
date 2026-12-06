-- BizHawk 2.9.1 has 68000 bus peeks and the finished screen for this board.
-- Convert the big-endian palette bank to the shared little-endian word format.
local root = assert(os.getenv("DP_NG_REF_WORK"))
local first = assert(tonumber(os.getenv("DP_NG_FIRST")))
local last = assert(tonumber(os.getenv("DP_NG_LAST")))
local length = assert(tonumber(os.getenv("DP_NG_MOVIE_FRAMES")))
local bus = "m68000 : System Bus"
assert(emu.getsystemid() == "Arcade")
assert(movie.isloaded() and movie.length() == length)
assert(emu.framecount() == 0)
assert(memory.getmemorydomainsize(bus) >= 0xd10000)

local function dump(path, address, length, words)
    local bytes = memory.read_bytes_as_array(address, length, bus)
    local file = assert(io.open(path, "wb"))
    local chunks = {}
    local order = words and 1 or 0
    for i = 1, length do
        chunks[#chunks + 1] = string.char(bytes[((i - 1) ~ order) + 1])
        if #chunks == 1024 then
            assert(file:write(table.concat(chunks)))
            chunks = {}
        end
    end
    assert(file:write(table.concat(chunks)))
    assert(file:close())
end

for frame = 1, last do
    emu.frameadvance()
    assert(emu.framecount() == frame)
    if frame == 1 or frame % 600 == 0 then
        local progress = assert(io.open(root .. "/progress", "w"))
        assert(progress:write(frame))
        assert(progress:close())
    end
    if frame >= first then
        local path = root .. "/" .. frame
        dump(path .. ".wram", 0x100000, 65536, false)
        dump(path .. ".sram", 0xd00000, 65536, false)
        dump(path .. ".palette_live", 0x400000, 8192, true)
        client.screenshot(path .. ".png")
        assert(assert(io.open(path .. ".ready", "wb")):close())
    end
end

local done = assert(io.open(root .. "/done", "w"))
assert(done:write(last))
assert(done:close())
client.exit()
