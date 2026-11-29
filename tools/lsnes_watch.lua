-- The launcher defines last_frame and creates the shared framebuffer feed.
local speed

function on_frame()
    local frame = movie.currentframe()
    if frame < 1 or frame > last_frame then return end
    assert(movie.readonly(), "lsnes movie is not in playback mode")
    gui.screenshot("frame.tmp.png")
    assert(os.rename("frame.tmp.png", "frame-" .. frame .. ".png"))
    if frame == last_frame then
        exec("quit-emulator")
        return
    end

    -- Keep a few decoded frames ready without racing ahead of the viewer.
    local feed = assert(io.open("reference.feed", "rb"))
    assert(feed:seek("set", 28))
    local a, b, c, d = assert(feed:read(4)):byte(1, 4)
    feed:close()
    local leader = a + b * 256 + c * 65536 + d * 16777216
    local next_speed = frame > leader + 4 and 0.25 or (frame < leader + 2 and 2 or 1)
    if next_speed ~= speed then
        settings.set_speed(next_speed)
        speed = next_speed
    end
end
