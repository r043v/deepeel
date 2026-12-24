-- FCEUX: write one DRP1 frame record (refpipe.h wire format) per emulated frame ("wram" 2 KiB); `deepeel desync fceux-reference` turns it into a DSY4.
-- Environment: DSY_OUT (output path), DSY_FRAMES (count). Run: fceux --loadlua fceux_dsy.lua --playmov FILM.fm2 ROM.nes
local OUT, N = os.getenv("DSY_OUT"), tonumber(os.getenv("DSY_FRAMES") or "6000")
local function u32(v) return string.char(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216) % 256) end
local out = io.open(OUT, "wb"); out:write("DRP1")
-- deepeel's machines power on with work RAM at zero; FCEUX's own pattern is 00/FF (DSY_KEEP_POWER_RAM=1 keeps it)
if os.getenv("DSY_KEEP_POWER_RAM") ~= "1" then for i = 0, 0x7FF do memory.writebyte(i, 0) end end
-- DEEPEEL_SCREEN_OUT=<file> (DEEPEEL_SCREEN_EVERY=n): the frame's screen as a DSC1 record (src/core/screencmp.h), compared by `desync run`
local SCR, SEVERY = os.getenv("DEEPEEL_SCREEN_OUT"), tonumber(os.getenv("DEEPEEL_SCREEN_EVERY") or "1")
local scr = SCR and io.open(SCR, "wb"); if scr then scr:write("DSC1") end
local function u16(v) return string.char(v % 256, math.floor(v / 256) % 256) end
for f = 0, N - 1 do
    emu.frameadvance();
    if scr and f % SEVERY == 0 then   -- gui.gdscreenshot() right after frameadvance still shows the previous frame: the record is labelled f
        local g = gui.gdscreenshot()   -- GD truecolor: 0xFFFE, w, h (big endian), truecolor flag, transparent colour, then ARGB per pixel
        local w, h = g:byte(3) * 256 + g:byte(4), g:byte(5) * 256 + g:byte(6)
        local t, o = {}, 12
        for i = 0, w * h - 1 do
            local r, gg, b = g:byte(o + 1), g:byte(o + 2), g:byte(o + 3); o = o + 4
            local v = math.floor(r / 8) * 2048 + math.floor(gg / 4) * 32 + math.floor(b / 8)
            t[#t + 1] = u16(v)
        end
        scr:write(u32(f), u16(w), u16(h), table.concat(t)); scr:flush()
    end if f % 200 == 0 then out:flush(); print("frame", f) end
    local t = {}
    for i = 0, 0x7FF do t[#t + 1] = string.char(memory.readbyte(i)) end
    out:write(u32(f), u32(2 + 1 + 4 + 4 + 0x800), string.char(1, 0), string.char(4), "wram", u32(0x800), table.concat(t))
end
out:close(); if scr then scr:close() end; os.exit(0)
