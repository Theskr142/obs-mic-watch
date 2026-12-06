local obs = obslua
local root = script_path()
local detector = dofile(root .. "detector.lua")
local ffi = require("ffi")
pcall(ffi.cdef, [[
int mw_init(void); void mw_reset(void);
int mw_poll(unsigned slot, const char *name, int *muted, int *changed);
void mw_panel(int state); void mw_close_panel(void);
]])
local loaded, meter = pcall(ffi.load, root .. "mic-watch.dll")
local ready = loaded and meter.mw_init() ~= 0
local mic, other, panel, recording_only, seconds
local state, previous, active
local muted, changed = ffi.new("int[2]"), ffi.new("int[2]")
local labels = {"Waiting for samples", "Watching both inputs", "Mic very quiet while the other side is active",
    "No fresh microphone samples", "Microphone muted in OBS", "Microphone source unavailable",
    "Other source unavailable", "No fresh samples from the other source", "Other source muted in OBS"}
local function now() return tonumber(obs.os_gettime_ns()) / 1e9 end
local function reset()
    if ready then meter.mw_reset(); meter.mw_panel(-1) end
    state, previous, active = detector.new(now()), nil, false
end
local function tick()
    if not ready then return end
    if mic == "" or other == "" or mic == other or
        (recording_only and not obs.obs_frontend_recording_active()) then
        if active then reset() end
        return
    end
    active = true
    local a = meter.mw_poll(0, mic, muted, changed)
    local b = meter.mw_poll(1, other, muted + 1, changed + 1)
    local t = now()
    if changed[0] ~= 0 or changed[1] ~= 0 then state = detector.new(t) end
    local status = detector.update(state, t, a, b, muted[0] ~= 0, muted[1] ~= 0, seconds)
    if status ~= previous then
        obs.script_log(obs.LOG_INFO, labels[status + 1])
        meter.mw_panel(panel and status or -1)
        previous = status
    end
end
function script_description()
    if not ready then return "OBS Mic Watch could not load mic-watch.dll. Extract the entire Windows x64 release folder, then reload this script." end
    return "Choose two different audio sources. The floating status panel is for the operator. Quiet audio can also mean the speaker is listening."
end
function script_properties()
    local p = obs.obs_properties_create()
    local m = obs.obs_properties_add_list(p, "mic", "Microphone", obs.OBS_COMBO_TYPE_LIST, obs.OBS_COMBO_FORMAT_STRING)
    local r = obs.obs_properties_add_list(p, "other", "Other speaker / application", obs.OBS_COMBO_TYPE_LIST, obs.OBS_COMBO_FORMAT_STRING)
    local names = {}
    local sources = obs.obs_enum_sources()
    for _, source in ipairs(sources or {}) do
        if bit.band(obs.obs_source_get_output_flags(source), obs.OBS_SOURCE_AUDIO) ~= 0 then
            table.insert(names, obs.obs_source_get_name(source))
        end
    end
    if sources then obs.source_list_release(sources) end
    table.sort(names)
    for _, list in ipairs({m, r}) do
        obs.obs_property_list_add_string(list, "(select a source)", "")
        for _, name in ipairs(names) do obs.obs_property_list_add_string(list, name, name) end
    end
    obs.obs_properties_add_int(p, "seconds", "Quiet warning after (seconds)", 4, 60, 1)
    obs.obs_properties_add_bool(p, "panel", "Show floating status panel")
    obs.obs_properties_add_bool(p, "record_only", "Watch only while recording")
    return p
end
function script_defaults(s)
    obs.obs_data_set_default_int(s, "seconds", 12)
    obs.obs_data_set_default_bool(s, "panel", true)
end
function script_update(s)
    mic, other = obs.obs_data_get_string(s, "mic"), obs.obs_data_get_string(s, "other")
    panel, recording_only = obs.obs_data_get_bool(s, "panel"), obs.obs_data_get_bool(s, "record_only")
    seconds = math.max(4, obs.obs_data_get_int(s, "seconds"))
    reset()
end
function script_load(s) script_update(s); obs.timer_add(tick, 200) end
function script_unload()
    obs.timer_remove(tick)
    reset()
    if ready then meter.mw_close_panel() end
end
