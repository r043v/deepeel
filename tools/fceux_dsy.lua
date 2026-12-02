-- FCEUX: write one DSY1 frame per emulated frame ("wram" 2 KiB), readable by `deepeel desync`.
-- Environment: DSY_OUT (output path), DSY_FRAMES (count). Run: fceux --loadlua fceux_dsy.lua --playmov FILM.fm2 ROM.nes
local OUT, N = os.getenv("DSY_OUT"), tonumber(os.getenv("DSY_FRAMES") or "6000")
local function u32(v) return string.char(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216) % 256) end
local out = io.open(OUT, "wb"); out:write("DSY1")
-- deepeel's machines power on with work RAM at zero; FCEUX's own pattern is 00/FF (DSY_KEEP_POWER_RAM=1 keeps it)
if os.getenv("DSY_KEEP_POWER_RAM") ~= "1" then for i = 0, 0x7FF do memory.writebyte(i, 0) end end
for f = 0, N - 1 do
    emu.frameadvance(); if f % 200 == 0 then out:flush(); print("frame", f) end
    local t = {}
    for i = 0, 0x7FF do t[#t + 1] = string.char(memory.readbyte(i)) end
    out:write(u32(f), string.char(1, 0), string.char(4), "wram", u32(0x800), table.concat(t))
end
out:close(); os.exit(0)
