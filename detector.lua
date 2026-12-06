-- Peaks use 100000 for full scale. -1 means no block arrived; -2 means no source.
local M = {}
function M.new(now)
    return {start = now, last_tick = now, mic_seen = nil, other_seen = nil,
        last_voice = now, last_other_voice = nil, activity = 0}
end

function M.update(s, now, mic, other, mic_muted, other_muted, quiet_seconds)
    local elapsed = now - s.last_tick
    -- Do not count sleep, a suspended OBS instance, or a delayed timer as audio evidence.
    if elapsed > 2 or elapsed < 0 then
        for k in pairs(s) do s[k] = nil end
        for k, v in pairs(M.new(now)) do s[k] = v end
        elapsed = 0
    end
    s.last_tick = now
    if mic >= 0 then s.mic_seen = now end
    if other >= 0 then s.other_seen = now end
    if mic >= 562 or mic_muted then -- about -45 dBFS
        s.last_voice, s.activity, s.last_other_voice = now, 0, nil
    end
    if s.last_other_voice and now - s.last_other_voice > 2 then
        s.activity, s.last_other_voice = 0, nil
    end
    if other >= 1000 and not other_muted and mic < 562 and not mic_muted then -- -40 dBFS
        s.activity = s.activity + math.min(elapsed, 0.25)
        s.last_other_voice = now
    end
    if mic == -2 then return 5 end
    if mic_muted then return 4 end
    if now - (s.mic_seen or s.start) >= 2 then return 3 end
    if other == -2 then return 6 end
    if other_muted then return 8 end
    if now - (s.other_seen or s.start) >= 2 then return 7 end
    if not s.mic_seen or not s.other_seen then return 0 end
    if now - s.last_voice >= quiet_seconds and s.activity >= 2 and s.last_other_voice then return 2 end
    return 1
end
return M
