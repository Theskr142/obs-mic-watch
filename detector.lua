-- Peaks use 100000 for full scale. -1 means no block arrived; -2 means no source.
local M = {}
local sample_timeout = 2
local mic_voice_peak = 562 -- about -45 dBFS
local other_voice_peak = 1000 -- -40 dBFS

function M.new(now)
    return {start = now, last_tick = now, activity = 0}
end

function M.update(s, now, mic, other, mic_muted, other_muted, quiet_seconds)
    local elapsed = now - s.last_tick
    -- Do not count sleep, a suspended OBS instance, or a delayed timer as audio evidence.
    if elapsed > sample_timeout or elapsed < 0 then
        for k in pairs(s) do s[k] = nil end
        for k, v in pairs(M.new(now)) do s[k] = v end
        elapsed = 0
    end
    s.last_tick = now

    -- An absent, muted or stalled microphone supplies no evidence of quiet audio.
    -- Check the previous sample time before accepting the first block after a gap.
    if not s.mic_seen or now - s.mic_seen >= sample_timeout or mic == -2
        or mic_muted or mic >= mic_voice_peak then
        s.quiet_since = nil
        s.activity, s.last_other_voice = 0, nil
    end
    if mic >= 0 then
        s.mic_seen = now
        if mic < mic_voice_peak and not mic_muted and not s.quiet_since then
            s.quiet_since = now
        end
    end
    if other >= 0 then s.other_seen = now end
    if other_muted or other == -2 or
        (s.last_other_voice and now - s.last_other_voice >= sample_timeout) then
        s.activity, s.last_other_voice = 0, nil
    end
    if s.quiet_since and other >= other_voice_peak and not other_muted then
        s.activity = s.activity + math.min(elapsed, 0.25, now - s.quiet_since)
        s.last_other_voice = now
    end
    if mic == -2 then return 5 end
    if mic_muted then return 4 end
    if now - (s.mic_seen or s.start) >= sample_timeout then return 3 end
    if other == -2 then return 6 end
    if other_muted then return 8 end
    if now - (s.other_seen or s.start) >= sample_timeout then return 7 end
    if not s.mic_seen or not s.other_seen then return 0 end
    if s.quiet_since and now - s.quiet_since >= quiet_seconds and s.activity >= 2 then return 2 end
    return 1
end
return M
