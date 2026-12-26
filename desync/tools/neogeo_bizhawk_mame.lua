-- Executed in the Arcade core's native Lua VM. Read the save items directly,
-- without issuing emulated I/O writes or changing the video address latch.
local machine = manager.machine
local devices = {}
local groups = {}
local shared = {}
local domains = {
    [":audiocpu"] = {["0/f800-ffff"] = "zram"},
    [":spritegen"] = {["0/m_videoram"] = "vram"},
    [":"] = {["0/m_paletteram"] = "palette"},
}
local main = machine.devices[":maincpu"]
local state = main.state
local pc, sr = state["PC"], state["SR"]
local zpc = machine.devices[":audiocpu"].state["PC"]
for tag, device in pairs(machine.devices) do
    if tag == ":" or tag == ":maincpu" or tag == ":audiocpu" or
       tag == ":spritegen" or tag == ":screen" or tag == ":palette" or
       tag:match("^:ymsnd") or tag:match("^:upd") or tag:match("^:rtc") or
       tag == ":audionmi" or tag:match("^:soundlatch") or tag:match("^:watchdog") or
       tag:match("^:systemlatch") then
        local items = {}
        for name, index in pairs(device.items) do
            -- The root device also reports all descendants.
            if tag ~= ":" or not name:match("^:") then
                local item = emu.item(index)
                local size = item.size * item.count
                if size > 0 then
                    items[#items + 1] = {name, item, size}
                    local common = domains[tag] and domains[tag][name]
                    if common then shared[#shared + 1] = {common, item, size} end
                end
            end
        end
        table.sort(items, function(a, b) return a[1] < b[1] end)
        if #items > 0 then
            local name = "bz_" .. (tag == ":" and "board" or tag:sub(2):gsub(":", "_"))
            assert(#name <= 23)
            devices[#devices + 1] = {name, items}
        end
    end
end
table.sort(shared, function(a, b) return a[1] < b[1] end)
table.sort(devices, function(a, b) return a[1] < b[1] end)
for _, device in ipairs(devices) do
    local offset = 0
    for _, item in ipairs(device[2]) do
        groups[#groups + 1] = string.format("%s\t%d\t%d\t%s", device[1], offset, item[3], item[1])
        offset = offset + item[3]
    end
end

-- Taps observe naturally occurring reads and writes. Returning nil leaves the
-- bus value untouched. Retain the tap objects for the lifetime of the VM.
local events, dropped = {}, 0
local screen = machine.screens[":screen"]
dp_ng_taps = {}
local function tap(space, first, last, device, write)
    local method = write and space.install_write_tap or space.install_read_tap
    dp_ng_taps[#dp_ng_taps + 1] = method(space, first, last, "deepeel", function(addr, value, mask)
        if #events >= 65536 then
            dropped = dropped + 1
            return
        end
        local now = machine.time
        local cycles = now.seconds * 12000000 +
                       math.floor(now.attoseconds / (1e18 / 12000000) + 0.5)
        events[#events + 1] = string.pack("<I8BBI2I4I4I4", cycles, device, write and 1 or 0,
            mask, addr, value, device == 0 and pc.value or zpc.value)
    end)
end
if trace then
    local bus = main.spaces["program"]
    tap(bus, 0x300000, 0x380081, 0, false)
    tap(bus, 0x300000, 0x3c000f, 0, true)
    tap(bus, 0x3c0000, 0x3c000f, 0, false)
    tap(bus, 0x400000, 0x401fff, 0, true)
    tap(bus, 0xd00000, 0xd0ffff, 0, true)
    tap(bus, 0x100000, 0x10ffff, 0, true)
    tap(bus, 0x10fd96, 0x10fd97, 0, false)
    local io = machine.devices[":audiocpu"].spaces["io"]
    tap(io, 0, 0xffff, 1, false)
    tap(io, 0, 0xffff, 1, true)
end

function dp_ng_capture()
    local blocks = {string.pack("<I2", #devices + #shared + 7 + (trace and 1 or 0))}
    if trace then
        blocks[#blocks + 1] = string.pack("<s1s4", "bz_mmio",
            string.pack("<I4", dropped) .. table.concat(events))
        events, dropped = {}, 0
    end
    blocks[#blocks + 1] = string.pack("<s1s4", "main_pc", string.pack("<I4", pc.value))
    blocks[#blocks + 1] = string.pack("<s1s4", "bz_main_sr", string.pack("<I2", sr.value))
    local ports = machine.ioport.ports
    blocks[#blocks + 1] = string.pack("<s1s4", "bz_ports",
        string.pack("<I2I2I2", ports[":DSW"]:read(), ports[":TEST"]:read(),
                    ports[":SYSTEM"]:read()))
    -- WRAM, backup SRAM and live palette straight from the bus, one string each
    -- (the BizHawk Lua byte-table dump of the same ranges cost ~85 ms a frame)
    local bus = main.spaces["program"]
    blocks[#blocks + 1] = string.pack("<s1s4", "wram", bus:read_range(0x100000, 0x10ffff, 8))
    blocks[#blocks + 1] = string.pack("<s1s4", "sram", bus:read_range(0xd00000, 0xd0ffff, 8))
    blocks[#blocks + 1] = string.pack("<s1s4", "palette_live", bus:read_range(0x400000, 0x401fff, 8):gsub("(.)(.)", "%2%1"))   -- big-endian bus -> little-endian words
    for _, item in ipairs(shared) do
        blocks[#blocks + 1] = string.pack("<s1s4", item[1], item[2]:read_block(0, item[3]))
    end
    local timing = string.pack("<i8i8I8d", machine.time.seconds, machine.time.attoseconds,
                               screen:frame_number(), screen:time_until_pos(0, 0))
    blocks[#blocks + 1] = string.pack("<s1s4", "bz_timing", timing)
    for _, device in ipairs(devices) do
        local data = {}
        for _, item in ipairs(device[2]) do
            data[#data + 1] = item[2]:read_block(0, item[3])
        end
        blocks[#blocks + 1] = string.pack("<s1s4", device[1], table.concat(data))
    end
    return table.concat(blocks)
end

return table.concat(groups, "\n") .. "\n"
