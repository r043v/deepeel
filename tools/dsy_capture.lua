-- DSY2 writer shared by Lua-based reference emulators.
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
    assert(output:write(le(frame, 4), le(#domains, 2)))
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
