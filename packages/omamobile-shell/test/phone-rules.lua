-- SPDX-License-Identifier: MIT
-- hypr/phone.lua under a stub of Hyprland's Lua API (hl.*) and Omarchy's
-- helpers (o.*): it has to load, and the window rules and settings the touch
-- layout depends on (TOUCH-PLAN 2.2, 2.3, 3.5) have to be there, with the
-- later rule winning where two set the same thing, as in Hyprland.
-- Run from the package directory: lua test/phone-rules.lua
local config, rules, animations, curves = {}, {}, {}, {}
local function merge(into, from)
  for k, v in pairs(from) do
    if type(v) == "table" and type(into[k]) == "table" then
      merge(into[k], v)
    else
      into[k] = v
    end
  end
end
local noop = function() end
-- Binds as Hyprland keeps them: a list that hl.unbind empties per key.
local binds, devices = {}, {}
local events, timers, dispatched = {}, {}, {}
local windows, active = {}, 1
fitted = nil
local function dsp(name) return function(arg) return { dsp = name, arg = arg } end end
hl = {
  config = function(t) merge(config, t) end,
  get_config = function(name) return name == "misc.bell_sound" and config.misc and config.misc.bell_sound or "default" end,
  window_rule = function(t) rules[#rules + 1] = t end,
  layer_rule = noop,
  fit_windows = function(on) fitted = on end,
  -- FADE_CASE=refused: a Hyprland that raises an error on both calls
  animation = function(t)
    if os.getenv("FADE_CASE") == "refused" then error("no such animation") end
    animations[#animations + 1] = t
  end,
  curve = function(name, t)
    if os.getenv("FADE_CASE") == "refused" then error("no such curve") end
    curves[name] = t
  end,
  device = function(t) devices[#devices + 1] = t end,
  unbind = function(keys)
    local kept = {}
    for _, b in ipairs(binds) do if b.keys ~= keys then kept[#kept + 1] = b end end
    binds = kept
  end,
  on = function(name, fn) events[name] = fn end,
  timer = function(fn, opts) timers[#timers + 1] = { fn = fn, opts = opts } end,
  dispatch = function(d) dispatched[#dispatched + 1] = d end,
  get_active_workspace = function() return { id = active } end,
  get_windows = function() return windows end,
  dsp = { window = { fullscreen_state = dsp("fullscreen_state"), cycle_next = dsp("cycle_next"), bring_to_top = dsp("bring_to_top"), move = dsp("move") }, focus = dsp("focus") },
}
o = {
  bind = function(keys, description, dispatcher, opts)
    binds[#binds + 1] = { keys = keys, description = description, dispatcher = dispatcher, opts = opts or {} }
  end,
  launch_on_start = noop,
  cmd_present = function(cmd) return cmd == "voxtype" end,
}
-- Omarchy's own binds that squeekboard's keys could now reach (tiling.lua,
-- voxtype.lua), bound before phone.lua as in Hyprland
o.bind("CTRL + ALT + DELETE", "Close all windows", "omarchy-hyprland-window-close-all")
o.bind("ALT + TAB", "Focus on next window", hl.dsp.window.cycle_next())
o.bind("F9", "Start dictation (push-to-talk)", "voxtype record start")
-- The optional device hook (/usr/share/omamobile/hypr/device.lua), with no
-- file, a valid one, a syntax error and a runtime error (DEVICE_HOOK_CASE).
-- Only that one path is redirected, to a temporary file; with no case set
-- the hook path reads as absent, so no file on the host takes part.
local hook_case = os.getenv("DEVICE_HOOK_CASE") or "absent"
local real_open, real_dofile = io.open, dofile
local hook_path = "/usr/share/omamobile/hypr/device.lua"
local hook_tmp = os.tmpname()
local hook_source = {
  valid = "omamobile_hook_ran = true",
  syntax = "this is not Lua!",
  runtime = 'error("fixture device error")',
}
os.remove(hook_tmp)
if hook_source[hook_case] then
  local f = assert(real_open(hook_tmp, "w"))
  f:write(hook_source[hook_case]); f:close()
end
-- FIT_CASE=off: the owner switched it off in Settings
local fit_off = "/toggles/omamobile-no-fit-windows"
io.open = function(path, ...)
  if path:sub(-#fit_off) == fit_off then
    return os.getenv("FIT_CASE") == "off" and real_open("/dev/null") or nil
  end
  return real_open(path == hook_path and hook_tmp or path, ...)
end
dofile = function(path) return real_dofile(path == hook_path and hook_tmp or path) end
dofile("hypr/phone.lua")
io.open, dofile = real_open, real_dofile
os.remove(hook_tmp)

local failed = false
local function check(ok, what)
  if ok then
    print("ok - " .. what)
  else
    print("not ok - " .. what)
    failed = true
  end
end

-- What a window whose match is exactly `match` ends up with: the last rule
-- with that match that sets the effect.
local function same(a, b)
  for k, v in pairs(a) do if b[k] ~= v then return false end end
  for k, v in pairs(b) do if a[k] ~= v then return false end end
  return true
end
local function effect(match, key)
  local value
  for _, r in ipairs(rules) do
    if same(r.match or {}, match) and r[key] ~= nil then value = r[key] end
  end
  return value
end
local function index(match, key)
  for i, r in ipairs(rules) do
    if same(r.match or {}, match) and r[key] ~= nil then return i end
  end
end

local g = config.general or {}
check(g.gaps_in == 0 and g.gaps_out == 0 and g.border_size == 0, "no gaps and no border")
check(effect({ fullscreen = true }, "rounding") == 0, "windows that fill the screen have square corners")
check(effect({ float = false }, "rounding") == 0 and effect({ float = true }, "rounding") == nil, "so do tiles, and pop-ups keep the theme's")
local all = { class = ".*" }
check(effect(all, "opacity") == "1 1", "every window is fully opaque")
check(effect(all, "tag") ~= nil and effect(all, "tag"):find("-default-opacity", 1, true) ~= nil,
  "Omarchy's default-opacity tag is dropped")
check(effect(all, "maximize") == true, "apps still fill the screen")
check((config.misc or {}).exit_window_retains_fullscreen == true, "the next window takes the screen when one closes")
do
  -- closing a full-screen video: the app under it gets the screen maximized
  local function close(state, others)
    timers, dispatched = {}, {}
    events["window.close"]({ fullscreen = state, workspace = { get_windows = function() return others end } })
    for _, t in ipairs(timers) do check(t.opts.type == "oneshot", "the wait ends by itself"); t.fn() end
    return dispatched
  end
  local d = close(2, { { fullscreen = 2, class = "app", address = "0x1" }, { fullscreen = 0, class = "b", address = "0x2" } })
  check(#d == 1 and d[1].dsp == "fullscreen_state" and d[1].arg.internal == 1 and d[1].arg.client == 1
    and d[1].arg.window == "address:0x1", "the app under a closed full-screen window is maximized, with the bar")
  check(#close(1, { { fullscreen = 2, class = "app", address = "0x1" } }) == 0, "closing a maximized app changes nothing")
  check(#close(2, { { fullscreen = 2, class = "org.omarchy.screensaver", address = "0x1" } }) == 0, "the screensaver keeps the whole screen")
  check(#close(2, { { fullscreen = 1, class = "app", address = "0x1" } }) == 0, "a maximized app is left alone")
end
check((config.misc or {}).key_press_enables_dpms == false, "a key press doesn't light the screen (omamobile-keys does)")
check((config.misc or {}).mouse_move_enables_dpms == false, "a single touch doesn't light the screen (a double tap does)")
check((config.quirks or {}).skip_non_kms_dmabuf_formats == false, "clients may use formats with alpha (Hyprland 0.57 default off)")
check(config.general.layout == nil, "the layout stays Omarchy's dwindle")

local modal = { modal = true }
check(effect(modal, "maximize") == false and effect(modal, "float") == true and effect(modal, "center") == true,
  "modal dialogs float centred, not maximized")
local max = effect(modal, "max_size")
check(type(max) == "table" and max[1] == "(monitor_w)" and max[2] == "(monitor_h)", "modal dialogs fit the screen")
local popup = { float = true }
check(effect(popup, "maximize") == false and effect(popup, "center") == true and type(effect(popup, "max_size")) == "table",
  "a window that floats of itself keeps its size, centred")
do
  local function open(w, monitor)
    timers, dispatched = {}, {}
    w.monitor, w.address = monitor or { x = 0, y = 0, width = 1080, height = 2400, scale = 2.4, transform = 0 }, "0x5"
    events["window.open"](w)
    for _, t in ipairs(timers) do check(t.opts.type == "oneshot", "the wait ends by itself"); t.fn() end
    return dispatched
  end
  local function popup_at(x, width) return { floating = true, mapped = true, at = { x = x, y = 289 }, size = { x = width, y = 212 } } end
  local d = open(popup_at(-92, 634))
  check(#d == 1 and d[1].dsp == "move" and d[1].arg.x == -184 and d[1].arg.y == 289 and d[1].arg.window == "address:0x5",
    "a pop-up wider than the screen shows its right end")
  check(#open(popup_at(75, 300)) == 0, "one that fits stays centred")
  check(#open(popup_at(183, 634), { x = 0, y = 0, width = 1080, height = 2400, scale = 2.4, transform = 1 }) == 0, "on its side, the phone is wide enough")
  local app = popup_at(0, 634); app.floating = false
  check(#open(app) == 0, "an app that fills the screen is left alone")
  local gone = popup_at(-92, 634); gone.mapped = false
  check(#open(gone) == 0, "one that closed at once is left alone")
end
-- The sideways swipe on the home pill
do
  local clock = {} -- screens, the last used first
  local loaded = #animations
  local function use(id)
    active = id
    for i, w in ipairs(clock) do if w == id then table.remove(clock, i) break end end
    table.insert(clock, 1, id)
    for _, w in ipairs(windows) do
      for i, c in ipairs(clock) do if w.workspace.id == c then w.focus_history_id = i - 1 end end
    end
  end
  local function open(id, special) windows[#windows + 1] = { mapped = true, workspace = { id = id, special = special or false }, focus_history_id = 99 } end
  local function swipe(step)
    dispatched, timers = {}, {}
    omamobile_switch_app(step)
    if #dispatched == 0 then return "stays" end
    check(#dispatched == 1 and dispatched[1].dsp == "focus", "one switch a swipe")
    use(tonumber(dispatched[1].arg.workspace))
    return active
  end
  for _, id in ipairs({ 1, 2, 3, 4 }) do open(id) end
  open(4) -- two apps on one screen
  open(-99, true)
  for _, id in ipairs({ 2, 4, 3, 1 }) do use(id) end
  check(swipe(-1) == "stays", "nothing is newer than the app in use")
  check(swipe(1) == 3 and swipe(1) == 4 and swipe(1) == 2, "to the right, ever older apps, a shared screen once")
  check(swipe(1) == "stays", "and it stops at the oldest")
  check(swipe(-1) == 4 and swipe(-1) == 3 and swipe(-1) == 1 and swipe(-1) == "stays", "to the left, the same way back")
  swipe(1); use(4)
  check(swipe(1) == 3 and swipe(-1) == 4, "an app reached another way starts a new row")
  active = 7
  check(swipe(-1) == "stays" and swipe(1) == 4, "from the home screen, the app used last")
  open(9); use(9)
  check(swipe(1) == 4, "a new app is the newest")
  -- the app under the finger (hl.follow_touch, our Hyprland's)
  check(omamobile_follow_app() == false and swipe(1) ~= "stays", "a Hyprland that can't follow: the switch as the finger lifts")
  windows = {}
  for _, id in ipairs({ 1, 2, 3 }) do open(id) end
  for _, id in ipairs({ 3, 2, 1 }) do use(id) end
  local beside
  hl.follow_touch = function(left, right) beside = { left, right } return true end
  check(omamobile_follow_app() and beside[1] == "2" and beside[2] == nil, "the older app on the left, nothing newer")
  check(swipe(1) == "stays", "the finger decides, not the launcher")
  use(2) -- it left on 2
  check(omamobile_follow_app() and beside[1] == "3" and beside[2] == "1", "the row stays as the finger goes on")
  swipe(1) -- it went back to 2
  check(omamobile_follow_app() and beside[1] == "3" and beside[2] == "1", "and when the app sprang back")
  swipe(1); use(3)
  check(omamobile_follow_app() and beside[1] == nil and beside[2] == "2", "the oldest has nothing on its left")
  hl.follow_touch = function() return false end
  check(omamobile_follow_app() == false and swipe(-1) == 2, "a finger that was gone already: a plain switch")
  hl.follow_touch = nil
  windows = {}; active = 7
  check(swipe(1) == "stays", "with no app open, nothing")
  if os.getenv("FADE_CASE") == "refused" then
    windows = {}; open(1); open(2); use(2); use(1)
    check(swipe(1) == 2, "without the animation the switch still works")
  else
  -- the slide, and what a line after phone.lua asked for
  windows = {}; open(1); open(2); use(2); use(1)
  local function last() return animations[#animations] end
  swipe(1)
  check(last().leaf == "workspaces" and last().style == "slide left", "an older app comes in from the left")
  for _, t in ipairs(timers) do t.fn() end
  check(last().style == "fade", "then the fade is back")
  swipe(-1)
  check(last().style == "slide right", "and the way back from the right")
  for _, t in ipairs(timers) do t.fn() end
  hl.animation({ leaf = "workspaces", enabled = false })
  local n = #animations
  check(swipe(1) == 2 and #animations == n, "with the animation switched off it stays a cut")
  end
  windows, active, timers, dispatched = {}, 1, {}, {}
  for i = #animations, loaded + 1, -1 do animations[i] = nil end -- the checks below are on phone.lua's own
end
local nautilus = { class = "^org.gnome.Nautilus$" }
check(effect(nautilus, "maximize") == true and effect(nautilus, "float") == false
  and index(nautilus, "maximize") > index(modal, "maximize"), "the portal's file chooser is still a full sheet")

-- Omarchy's install and setup terminals (omarchy-launch-floating-terminal-
-- with-presentation: app-id org.omarchy.terminal) and its other floating
-- terminals fill the screen, never Omarchy's 875x600 float.
local omarchy_terms = { class = "^(org\\.omarchy\\.(terminal|bash|btop)|TUI\\.float)$" }
check(effect(omarchy_terms, "maximize") == true and effect(omarchy_terms, "float") == false,
  "Omarchy's install terminal and its other floating terminals are maximized, not floated")
check(effect(omarchy_terms, "size") == nil, "no fixed size for Omarchy's terminals")
check(index(omarchy_terms, "float") > index(modal, "float"), "the terminals' rule comes after the modal one")
local tensaku = { class = "^dev.tensaku.Tensaku$" }
check(effect(tensaku, "maximize") == true and effect(tensaku, "float") == false,
  "Tensaku (the screenshot editor) is tiled and maximized, not Omarchy's float")

local pip = { tag = "pip" }
local size, move = effect(pip, "size"), effect(pip, "move")
check(effect(pip, "maximize") == false and type(size) == "table" and size[1] == 300 and size[2] == 169,
  "picture-in-picture is 300x169, not maximized")
check(type(move) == "table" and move[1] == "(monitor_w-window_w-8)", "picture-in-picture sits in the right corner")

local saver = { class = "^org.omarchy.screensaver$" }
check(effect(saver, "maximize") == false and effect(saver, "fullscreen") == true, "the screensaver stays fullscreen")

-- The on-screen keyboard's keys: squeekboard's device resolves binds by
-- keysym, its action-row keysyms are bound for it alone, and Omarchy's binds
-- it could now reach are taken from it.
local osk = "hl-virtual-keyboard-squeekboard"
local dev
for _, d in ipairs(devices) do if d.name == osk then dev = d end end
check(dev ~= nil and dev.resolve_binds_by_sym == true, "squeekboard's binds resolve by keysym")
local function find(keys, release)
  local found = {}
  for _, b in ipairs(binds) do
    if b.keys == keys and (release == nil or (b.opts.release == true) == release) then found[#found + 1] = b end
  end
  return found
end
local function device_is(b, inclusive)
  local d = b.opts.device
  if d == nil or d.inclusive ~= inclusive or d.list[1] ~= osk then return false end
  -- squeekboard's own keys are squeekboard's alone; what is kept from the
  -- on-screen keyboard is kept from Tactus too
  if inclusive then return #d.list == 1 end
  return #d.list == 2 and d.list[2] == "hl-virtual-keyboard-tactus"
end
local function one(keys, release, command)
  local f = find(keys, release)
  return #f == 1 and device_is(f[1], true) and f[1].dispatcher == command
end
check(one("XF86Dictate", false, "omarchy-shell shell call omamobile.voice press ''")
  and one("XF86Dictate", true, "omarchy-shell shell call omamobile.voice release ''"),
  "Mic: press opens the voice bar (push-to-talk), release stops a hold")
check(#find("XF86Assistant") == 0, "no Ask key any more: Mic is the one voice key")
check(one("XF86Paste", false, "omarchy-menu-clipboard"), "Paste opens Omarchy's clipboard")
check(one("XF86EmojiPicker", false, "omarchy-menu-emoji"), "Emoji opens Omarchy's emoji picker")
check(one("XF86Keyboard", false, "omarchy-shell shell call omamobile.keyboard hideKeyboard ''"), "Hide hides the keyboard")
check(one("XF86MediaLanguageMenu", false, "omarchy-shell shell call omamobile.keyboard languages ''"),
  "the globe opens the language sheet, from squeekboard only")
for _, keys in ipairs({ "CTRL + ALT + DELETE", "ALT + TAB", "ALT + SHIFT + TAB", "CTRL + ALT + TAB", "CTRL + ALT + SHIFT + TAB", "F9" }) do
  local f = find(keys)
  local ok = #f > 0
  for _, b in ipairs(f) do ok = ok and device_is(b, false) end
  check(ok, keys .. " is bound for every keyboard but the on-screen ones")
end
check(#find("ALT + TAB") == 2 and find("ALT + TAB")[1].dispatcher.dsp == "cycle_next", "Alt + Tab keeps both of Omarchy's actions")
local f9 = find("F9", true)
check(#f9 == 1 and f9[1].dispatcher == "voxtype record stop", "F9 still stops Voxtype on release")

-- Going home and app switches change workspaces: a short fade, the last
-- word on the workspaces leaf, and nothing else of Omarchy's animations.
local ws = nil
for _, a in ipairs(animations) do if a.leaf == "workspaces" then ws = a end end
if os.getenv("FADE_CASE") == "refused" then
  -- every check above and below ran on a phone.lua whose two fade calls raised an error
  check(#animations == 0 and next(curves) == nil, "a refused fade leaves the cut, and phone.lua loads past it")
else
  check(ws ~= nil and ws.enabled == true and ws.style == "fade" and ws.speed > 0 and ws.speed <= 3,
    "going home and switching apps fade in at most 300 ms")
  check(#animations == 1, "phone.lua changes no other animation")
  -- Hyprland rejects an animation whose curve it doesn't know: the fade's is one phone.lua defines itself
  local curve = ws and curves[ws.bezier]
  check(curve ~= nil and curve.type == "bezier" and #curve.points == 2, "the fade's curve is defined in phone.lua")
end

-- A held key's bells: the first ones, then silence until they have stopped.
do
  local kept = timers
  timers = {}
  config.misc = config.misc or {}
  config.misc.bell_sound = "/tmp/drop.ogg"
  local function ring() events["window.bell"]() return config.misc.bell_sound end
  check(ring() == "/tmp/drop.ogg", "a bell rings")
  timers[1].fn()
  check(ring() == "/tmp/drop.ogg", "the next one, a moment later, too")
  local heard = 0
  for _ = 1, 40 do if ring() ~= "none" then heard = heard + 1 end end
  check(heard == 0, "a held key's bells after it don't")
  for i = 1, #timers - 1 do timers[i].fn() end
  check(config.misc.bell_sound == "none", "not while they go on")
  timers[#timers].fn()
  check(config.misc.bell_sound == "/tmp/drop.ogg", "quiet again: the sound that was set is back")
  timers = kept
end

check(fitted == (os.getenv("FIT_CASE") ~= "off"), "windows that need more than the screen are fitted to it, unless switched off")
check(omamobile_hook_ran == (hook_case == "valid" or nil),
  "device hook (" .. hook_case .. "): runs only when valid, and the shared rules stand")

os.exit(failed and 1 or 0)
