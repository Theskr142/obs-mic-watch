-- Run with Lua or LuaJIT from the repository root: lua tests/detector_test.lua
local d = dofile("detector.lua")
local t, s, status
local function start()
    t, status = 0, nil
    s = d.new(t)
end
local function run(ticks, mic, other, mic_muted, other_muted)
    for _ = 1, ticks do
        t = t + 0.2
        status = d.update(s, t, mic, other, mic_muted or false, other_muted or false, 12)
    end
    return status
end
local function expect(value, label)
    assert(status == value, label .. ": expected " .. value .. ", got " .. tostring(status))
end
start()
run(4, -1, -1); expect(0, "startup")
run(70, 0, 0); expect(1, "both speakers silent")
run(3, 0, 9000); expect(1, "brief reference noise")
run(15, 0, 9000); expect(2, "sustained reference with silent mic")
run(1, 9000, 9000); expect(1, "mic recovery")
run(12, -1, 9000); expect(3, "mic has no new blocks")
run(1, 9000, 9000); expect(1, "sample delivery resumes")
run(1, 0, 9000, true); expect(4, "explicit mic mute")
run(1, -2, 9000); expect(5, "mic was removed")
run(1, 9000, -2); expect(6, "reference was removed")
run(12, 9000, -1); expect(7, "reference stalled")
run(1, 9000, 0, false, true); expect(8, "explicit reference mute")
start()
run(65, 0, 9000); expect(2, "quiet warning")
t = t + 120
run(1, 0, 9000); expect(1, "do not count system sleep as listening time")
print("All detector scenarios passed.")
