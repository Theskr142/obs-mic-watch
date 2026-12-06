-- Run from the repository root using LuaJIT (the Lua runtime shipped with Windows OBS).
local ffi = require("ffi")
local original_load = ffi.load
local time, recording, timer = 0, false, nil
local resets, polls, closes = 0, 0, 0
local panel, log = {}, {}
local mic_peak, other_peak = 0, 2000
local sources = {{name = "Mic", flags = 2}, {name = "Guest", flags = 2}, {name = "Logo", flags = 1}}
local released = 0
local function property(props, key)
    props[key] = {}
    return props[key]
end
local function setting(settings, key) return settings[key] end
obslua = {
    LOG_INFO = 1, LOG_ERROR = 2, OBS_SOURCE_AUDIO = 2,
    os_gettime_ns = function() return time * 1e9 end,
    obs_frontend_recording_active = function() return recording end,
    obs_data_get_string = setting, obs_data_get_bool = setting, obs_data_get_int = setting,
    script_log = function(level, message) table.insert(log, {level, message}) end,
    timer_add = function(fn, ms) assert(ms == 200 and timer == nil); timer = fn end,
    timer_remove = function(fn) assert(timer == fn); timer = nil end,
    obs_properties_create = function() return {} end,
    obs_properties_add_list = property, obs_properties_add_text = property,
    obs_properties_add_int = property, obs_properties_add_bool = property,
    obs_properties_get = setting,
    obs_enum_sources = function() return sources end,
    obs_source_get_output_flags = function(s) return s.flags end,
    obs_source_get_name = function(s) return s.name end,
    source_list_release = function(list) assert(list == sources); released = released + 1 end,
    obs_property_list_add_string = function(list, label, value) table.insert(list, {label, value}) end,
    obs_property_set_modified_callback = function(list, fn) list.modified = fn end,
    obs_property_set_visible = function(prop, visible) prop.visible = visible end
}
function script_path() return "./" end
local helper = {
    mw_init = function() return 1 end,
    mw_reset = function() resets = resets + 1 end,
    mw_panel = function(status) table.insert(panel, status) end,
    mw_close_panel = function() closes = closes + 1 end,
    mw_poll = function(slot, name, muted, changed)
        assert(name == (slot == 0 and "Mic" or "Guest"))
        polls = polls + 1
        muted[0], changed[0] = 0, 0
        return slot == 0 and mic_peak or other_peak
    end
}
ffi.load = function(path) assert(path == "./mic-watch.dll"); return helper end
local settings = {mic = "Mic", other = "Guest", seconds = 4, panel = true, record_only = false}
local function ticks(count)
    for _ = 1, count do time = time + 0.2; timer() end
end
dofile("mic-watch.lua")
script_load(settings)
local props = script_properties()
assert(released == 1 and #props.mic == 3 and props.mic[2][2] == "Guest")
assert(not props.selection_warning.visible)
ticks(11)
assert(panel[#panel] == 1)
settings.panel = false
script_update(settings)
assert(panel[#panel] == -1 and resets == 1)
ticks(12)
assert(log[#log][2]:match("Mic very quiet"))
settings.panel = true
script_update(settings)
assert(panel[#panel] == 2 and resets == 1, "Showing the panel must preserve a current quiet warning")
settings.seconds = 12
script_update(settings)
ticks(1)
assert(panel[#panel] == 1 and resets == 1)

settings.record_only = true
script_update(settings)
local paused_polls = polls
ticks(10)
assert(polls == paused_polls and panel[#panel] == -1 and resets == 2)
recording = true
ticks(1)
assert(polls == paused_polls + 2 and panel[#panel] == 1)
recording = false
ticks(2)
assert(panel[#panel] == -1 and resets == 3 and polls == paused_polls + 2)

settings.record_only, settings.other = false, "Mic"
props.other.modified(props, props.other, settings)
assert(props.selection_warning.visible)
script_update(settings)
ticks(1)
assert(polls == paused_polls + 2 and panel[#panel] == -1)
settings.other = "Unplugged"
script_update(settings)
props = script_properties()
assert(not props.selection_warning.visible and released == 2)
assert(props.other[4][1] == "Unplugged (unavailable)" and props.other[4][2] == "Unplugged")
script_unload()
assert(timer == nil and closes == 1)

local function startup_failure(load_helper, message)
    ffi.load = load_helper
    dofile("mic-watch.lua")
    script_load(settings)
    assert(timer == nil and script_description():match("Script Log"))
    assert(log[#log][1] == obslua.LOG_ERROR and log[#log][2]:match(message), log[#log][2])
    script_unload()
    assert(closes == 1)
end
startup_failure(function() error("DLL missing") end, "DLL missing")
startup_failure(function() return {} end, "Incomplete")
helper.mw_init = function() return 0 end
startup_failure(function() return helper end, "OBS audio API")
ffi.load = original_load
print("Script lifecycle, source selection, settings changes, and helper diagnostics passed")
