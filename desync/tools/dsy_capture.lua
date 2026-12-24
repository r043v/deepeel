-- DRP1 writer (refpipe.h wire format) shared by Lua-based reference emulators.
local unpack_values = table.unpack or unpack

local function le(value, count)
    local bytes = {}
    for i = 1, count do
        bytes[i] = value % 256
        value = math.floor(value / 256)
    end
    return string.char(unpack_values(bytes))
end

local function write_frame(output, frame, domains)
    local size = 2
    for _, domain in ipairs(domains) do size = size + 1 + #domain[1] + 4 + domain[2] end
    assert(output:write(le(frame, 4), le(size, 4), le(#domains, 2)))
    for _, domain in ipairs(domains) do
        local name, size, read = unpack_values(domain)
        assert(output:write(le(#name, 1), name, le(size, 4)))
        for offset = 0, size - 1, 2048 do
            local count = math.min(2048, size - offset)
            local bytes = read(offset, count)
            assert(#bytes == count, "incomplete memory domain " .. name)
            assert(output:write(string.char(unpack_values(bytes))))
        end
    end
end

local function should_capture(frame)
    return frame >= first_frame and
        (frame == last_frame or (frame - first_frame) % sample_every == 0)
end

-- Match the timing TSV written by the native drivers.
local function open_timing(path)
    local file = assert(io.open(path, "w"))
    assert(file:write("frame\tline\tunit\tcpu_clock\tapu_clock_or_credit\tpc\top\ta\tx\ty\tsp\tout0\tout1\tout2\tout3\tstate\n"))
    return file
end

local function write_instruction(file, frame, line, unit, clock, pc, a, x, y, sp)
    assert(file:write(string.format(
        "%d\t%d\t%s\t%d\t-1\t%06x\t-1\t%x\t%x\t%x\t%x\t-\t-\t-\t-\t\n",
        frame, line, unit, clock, pc, a, x, y, sp)))
end

local function write_memory_event(file, frame, line, unit, clock, address, value)
    local data = value and string.format("%x", value) or "-"
    assert(file:write(string.format(
        "%d\t%d\t%s\t%d\t-1\t%06x\t-1\t%s\t0\t0\t0\t-\t-\t-\t-\t\n",
        frame, line, unit, clock, address, data)))
end
