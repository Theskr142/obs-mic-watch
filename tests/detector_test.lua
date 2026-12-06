-- Run with Lua or LuaJIT from the repository root: lua tests/detector_test.lua
local d = dofile("detector.lua")
local t, s, status, checks = 0, nil, nil, 0
local function start()
    t, status = 0, nil
    s = d.new(t)
end
local function run(ticks, mic, other, mic_muted, other_muted, quiet_seconds)
    for _ = 1, ticks do
        t = t + 0.2
        status = d.update(s, t, mic, other, mic_muted or false, other_muted or false, quiet_seconds or 12)
    end
    return status
end
local function expect(value, label)
    assert(status == value, label .. ": expected " .. value .. ", got " .. tostring(status))
    checks = checks + 1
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

start()
run(90, -1, 9000); expect(3, "mic has never supplied a block")
run(1, 0, 9000); expect(1, "first mic sample starts the quiet interval")
run(61, 0, 9000); expect(2, "quiet after a full interval of samples")
run(12, -1, 9000); expect(3, "stalled while quiet")
run(1, 0, 9000); expect(1, "quiet interval restarts when silent samples resume")
run(61, 0, 9000); expect(2, "quiet warning can recur after recovery")

run(1, 0, 9000, false, true); expect(8, "reference mute while mic is quiet")
run(1, 0, 9000); expect(1, "reference activity before mute does not prove new activity")
run(11, 0, 9000); expect(2, "enough new activity after unmute")
run(1, 562, 1000); expect(1, "mic at voice threshold clears quiet warning")
run(62, 561, 999); expect(1, "reference below activity threshold")
run(11, 561, 1000); expect(2, "reference at activity threshold")
run(1, 0, 9000, true); expect(4, "microphone mute overrides the quiet warning")
run(1, 0, 9000); expect(1, "unmuted microphone gets a fresh quiet interval")

start()
run(65, 0, 9000); expect(2, "quiet before a backwards clock jump")
t = t - 6
run(1, 0, 9000); expect(1, "clock moving backwards resets evidence")

start()
run(20, 0, 1000, false, false, 4); expect(1, "custom interval starts with first sample")
run(2, 0, 1000, false, false, 4); expect(2, "custom four-second interval")
run(11, 0, -1, false, false, 4); expect(7, "reference stopped during a quiet warning")
run(1, 0, 1000, false, false, 4); expect(1, "reference recovery needs fresh activity")
run(11, 0, 1000, false, false, 4); expect(2, "quiet warning after reference recovery")
print(string.format("All %d detector checks passed.", checks))
