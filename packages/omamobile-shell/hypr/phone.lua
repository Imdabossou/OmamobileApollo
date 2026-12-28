-- SPDX-License-Identifier: MIT
-- Omamobile's Hyprland rules for a phone, loaded after Omarchy's defaults
-- (from the user's looknfeel.lua). Package updates reach them.

-- Apps fill the screen between the bar and the dock, like Android. Omarchy's
-- floating windows (its terminal, btop, dialogs) are sized for a desktop and
-- would land mostly off a 480 px wide screen.
-- Omarchy floats them through its floating-window tag, so drop the tag.
hl.window_rule({ match = { class = ".*" }, tag = "-floating-window" })
hl.window_rule({ match = { class = ".*" }, maximize = true })
-- ...except the screensaver, which Omarchy shows fullscreen over the bars.
hl.window_rule({ match = { class = "^org.omarchy.screensaver$" }, maximize = false })
hl.window_rule({ match = { class = "^org.omarchy.screensaver$" }, fullscreen = true })

-- Edge to edge (TOUCH-PLAN 2.2): Omarchy's gaps (5 and 10) and 2 px border
-- cost about 24 px of a 480 px wide screen, so none on the phone.
hl.config({ general = { gaps_in = 0, gaps_out = 0, border_size = 0 } })
-- ...and square corners for the windows that fill it: a theme's rounding
-- (Solitude's 6) lets the wallpaper through at each corner. Dialogs, which
-- don't fill the screen, keep the theme's.
hl.window_rule({ match = { fullscreen = true }, rounding = 0 })
-- An app that left the maximized state still fills the screen, as a tile.
hl.window_rule({ match = { float = false }, rounding = 0 })
-- ...and every window fully opaque: at Omarchy's 0.985/0.96 the home
-- screen's widgets (a layer below) showed through apps. Dropping the tag
-- stops Omarchy's default-opacity rule; the explicit 1 1 also covers the
-- browsers' own 1.0/0.985.
hl.window_rule({ match = { class = ".*" }, tag = "-default-opacity", opacity = "1 1" })

-- Maximize is a fullscreen state, and only one window per workspace holds it
-- (TOUCH-PLAN 2.3). When the maximized window closed, the others stayed
-- dwindle tiles (240 px wide with two); with this the next one takes the
-- screen again. (The scrolling layout at column width 1.0 never splits at
-- all and pairs with an edge-swipe gesture: a later option, not this one.)
hl.config({ misc = { exit_window_retains_fullscreen = true } })
-- ...but as an app, not in full screen: closing a full-screen video gave the
-- app under it the same state, and the bar and the home pill were gone until
-- that app was left. Once the next window has the screen, maximize it.
if hl.on and hl.timer then
  hl.on("window.close", function(closed)
    local workspace = closed and closed.workspace
    if not workspace or (closed.fullscreen or 0) < 2 then return end
    hl.timer(function()
      for _, w in ipairs(workspace:get_windows() or {}) do
        if (w.fullscreen or 0) >= 2 and w.class ~= "org.omarchy.screensaver" then
          hl.dispatch(hl.dsp.window.fullscreen_state({ internal = 1, client = 1, window = "address:" .. w.address }))
        end
      end
    end, { timeout = 50, type = "oneshot" })
  end)
end
-- Modal dialogs ("Save changes?", an app's preferences) keep their own size,
-- centred over their app and never bigger than the screen, rather than being
-- stretched to it by the maximize rule above.
hl.window_rule({
  match = { modal = true },
  maximize = false,
  float = true,
  center = true,
  max_size = { "(monitor_w)", "(monitor_h)" },
})
-- So do other pop-ups, which don't call themselves modal: LibreOffice's "Did
-- you know?" was stretched to the screen's height, as its size is fixed.
-- When Hyprland reads the rules for a new window, one floats only because it
-- asked to: it has a parent, or can't be resized. The windows that Omarchy's
-- rules float are not among them yet, and still fill the screen.
hl.window_rule({
  match = { float = true },
  maximize = false,
  center = true,
  max_size = { "(monitor_w)", "(monitor_h)" },
})
-- A window that can't get as narrow as the screen is drawn smaller, so that all
-- of it is there (hl.fit_windows is our Hyprland's, packages/hyprland). Off with
-- ~/.local/state/omarchy/toggles/omamobile-no-fit-windows, which Settings >
-- Display makes.
if hl.fit_windows then
  local off = io.open((os.getenv("HOME") or "") .. "/.local/state/omarchy/toggles/omamobile-no-fit-windows")
  if off then off:close() end
  hl.fit_windows(off == nil)
end
-- Without that: a pop-up that can't get as narrow as the screen (LibreOffice's Tip of the
-- Day is 634 px on a 450 px wide one) lost both its ends when centred: put
-- its right end on the screen, where the X and the OK button are.
if hl.on and hl.timer then
  hl.on("window.open", function(opened)
    if not opened or not opened.floating then return end
    hl.timer(function()
      local monitor, size, at = opened.monitor, opened.size, opened.at
      if not (opened.mapped and opened.floating and monitor and size and at) then return end
      local width = monitor.width
      if (monitor.transform or 0) % 2 == 1 then width = monitor.height end
      local x = math.floor(monitor.x + width / monitor.scale - size.x)
      if x < monitor.x and at.x ~= x then
        hl.dispatch(hl.dsp.window.move({ x = x, y = at.y, window = "address:" .. opened.address }))
      end
    end, { timeout = 50, type = "oneshot" })
  end)
end
-- File dialogs (open, save, choose a folder) come from Nautilus through the
-- portal (portal/hyprland-portals.conf). One with a parent window would float
-- at its desktop size; tiled and maximized, it fills the screen between the
-- bar and the on-screen keyboard, like a phone sheet. After the modal rule,
-- so a modal chooser is a sheet too. Nautilus's own windows tile anyway.
hl.window_rule({ match = { class = "^org.gnome.Nautilus$" }, float = false, maximize = true })
-- Omarchy's own terminals: the install and setup screens (Install > AI >
-- Dictation and the rest open omarchy-launch-floating-terminal-with-
-- presentation, app-id org.omarchy.terminal, title Omarchy), btop, its bash
-- and TUI windows. Omarchy floats each at 875x600 through the floating-window
-- tag, wider than the whole screen. Dropping the tag above already lets the
-- maximize rule take them; this says so for these by name, after Omarchy's
-- float rule, so an install screen can't float off the side whatever
-- happens to the tag. Maximized, they fill the space between the bar and the
-- on-screen keyboard, and the logo they open with fits that width (the
-- Omarchy patch 0028 in omamobile-omarchy).
hl.window_rule({
  match = { class = "^(org\\.omarchy\\.(terminal|bash|btop)|TUI\\.float)$" },
  float = false,
  maximize = true,
})
-- Tensaku, the screenshot editor (Open With, or the toast without Loupe): Omarchy floats
-- it by class (default/hypr/apps/system.lua), not through the floating-window
-- tag the first rule drops, so it opened as a desktop-sized float (814x936 on
-- a 480 px wide screen) with the screenshot cut off. Tiled and maximized, the
-- canvas gets the screen and fits the image to it.
hl.window_rule({ match = { class = "^dev.tensaku.Tensaku$" }, float = false, maximize = true })

-- Picture-in-picture (TOUCH-PLAN 3.5): Omarchy floats it, pinned, at 600x338,
-- wider than the screen, and the maximize rule above made it fill the
-- screen. A small window in the top-right corner, below the bar, instead.
hl.window_rule({
  match = { tag = "pip" },
  maximize = false,
  size = { 300, 169 },
  move = { "(monitor_w-window_w-8)", "(monitor_h*0.08)" },
})

-- Going home and switching apps are workspace switches here (every app has a
-- screen of its own, omamobile-launch), and Omarchy turns the workspace
-- animation off, as a desktop wants: on the phone the app was gone in one
-- frame, a cut where Android fades. A 200 ms fade instead; windows opening and
-- closing keep Omarchy's own animations. The curve is defined here (Omarchy's
-- easeOutQuint, by value) so the line doesn't rest on a name from another
-- package: Hyprland rejects an animation whose curve it doesn't know. To get
-- the cut back, add after the line that loads this file (looknfeel.lua):
--   hl.animation({ leaf = "workspaces", enabled = false })
-- Under pcall: a Hyprland that refuses either call keeps its cut, and the rest
-- of this file (the lock after boot, the binds, the device's own rules) loads.
pcall(hl.curve, "omamobileWorkspaceFade", { type = "bezier", points = { { 0.23, 1 }, { 0.32, 1 } } })
local fade = { leaf = "workspaces", enabled = true, speed = 2, bezier = "omamobileWorkspaceFade", style = "fade" }
pcall(hl.animation, fade)

-- A swipe sideways on the home pill goes through the open apps, as on
-- Android (omamobile.launcher runs omamobile_switch_app): to the right, the
-- app used before this one, and on to older ones; to the left, back again.
-- The apps are screens here, so two that share one count as one. The row is
-- the order they were last used in, and it stays as it is while swiping
-- (each switch makes an app the newest), until another app is opened, one
-- closes, or a screen is reached some other way. From the home screen, which
-- isn't in the row, a swipe to the right opens the newest.
if hl.animation then
  -- The switch slides instead of fading. Remember what a line after this
  -- file asks for (the cut, say), to respect it and to put it back.
  local set = hl.animation
  hl.animation = function(t)
    if type(t) == "table" and t.leaf == "workspaces" then fade = t end
    return set(t)
  end
  local slides = 0
  function omamobile_slide(side)
    if not hl.timer or fade.enabled == false then return end
    if not pcall(set, { leaf = "workspaces", enabled = true, speed = 3, bezier = "omamobileWorkspaceFade", style = "slide " .. side }) then return end
    slides = slides + 1
    local this = slides
    hl.timer(function()
      if this == slides then pcall(set, fade) end
    end, { timeout = 400, type = "oneshot" })
  end
end
local row, place = {}, 0
local followed, following = false, false
local function find_place()
  local here = hl.get_active_workspace()
  here = here and here.id
  local used, open = {}, 0 -- each screen with a window: when it was last used
  for _, w in ipairs(hl.get_windows() or {}) do
    local id = w.mapped ~= false and w.workspace and not w.workspace.special and w.workspace.id
    if id then
      if not used[id] then open = open + 1 end
      local age = w.focus_history_id or 0
      if age < 0 then age = math.huge end
      used[id] = math.min(used[id] or math.huge, age)
    end
  end
  local same = #row == open and row[place] == here
  for _, id in ipairs(row) do same = same and used[id] ~= nil end
  if not same and followed and #row == open and (row[place + 1] == here or row[place - 1] == here) then
    -- A finger took it to the next app: the row stays, as after a switch.
    same = true
    for _, id in ipairs(row) do same = same and used[id] ~= nil end
    if same then place = row[place + 1] == here and place + 1 or place - 1 end
  end
  if not same then
    row, place = {}, 0
    for id in pairs(used) do row[#row + 1] = id end
    table.sort(row, function(a, b)
      if used[a] ~= used[b] then return used[a] < used[b] end
      return a < b
    end)
    for i, id in ipairs(row) do if id == here then place = i end end
  end
end

-- The app goes along with the finger on the home pill, the next one beside it
-- (hl.follow_touch is our Hyprland's, packages/hyprland). True once Hyprland
-- has the finger: where it leaves decides, and the switch below, which the
-- launcher asks for as the finger lifts, has nothing left to do.
function omamobile_follow_app()
  following = false
  if not hl.follow_touch or fade.enabled == false then return false end
  find_place()
  local older, newer = row[place + 1], row[place - 1]
  followed = hl.follow_touch(older and tostring(older) or nil, newer and tostring(newer) or nil) == true
  following = followed
  return followed
end

function omamobile_switch_app(step) -- 1: older, -1: newer
  if following then following = false return end
  find_place()
  followed = false
  local to = place + step
  if not row[to] then return end
  place = to
  if omamobile_slide then omamobile_slide(step > 0 and "left" or "right") end
  hl.dispatch(hl.dsp.focus({ workspace = tostring(row[place]) }))
end

-- Lock after boot, like a phone: the session logs in automatically, then
-- Omarchy's lock comes up with its PIN pad. Only once a PIN is set (the
-- lock-on-start toggle), since a lock with no password can't be opened.
o.launch_on_start(
  "bash -c 'omarchy-toggle-enabled lock-on-start || exit 0; "
    .. "for _ in $(seq 100); do omarchy-shell lock status >/dev/null 2>&1 && break; sleep 0.2; done; "
    .. "omarchy-system-lock'"
)

-- Hardware keys, like Android: a short power press locks and turns the
-- screen off (or wakes a locked phone), holding power opens Omarchy's system
-- menu, and power + volume down takes a screenshot. omamobile-keys works out
-- which gesture it was.
--
-- Only real keyboards may trigger these: squeekboard is a virtual keyboard
-- whose key codes are its layout's own, numbered up from 9, and on a long
-- layout one of them lands on 124, which Hyprland's keymap reads as
-- XF86PowerOff. Its keys share Hyprland's held-key state with the buttons,
-- so an OSK key could act as the power key or leave it looking held (SUSPEND-
-- PLAN P5 h: the power key's bind stopped firing until a reload). Tactus, the
-- keyboard an owner may pick instead (omamobile-osk), is a virtual keyboard
-- too, named after its binary as squeekboard's is.
local osk_devices = { "hl-virtual-keyboard-squeekboard", "hl-virtual-keyboard-tactus" }
local hw_keys = { inclusive = false, list = osk_devices }
hl.unbind("XF86PowerOff")
o.bind("XF86PowerOff", "Power key", "omamobile-keys power-down", { locked = true, device = hw_keys })
o.bind("XF86PowerOff", "System menu", "omamobile-keys power-up", { locked = true, release = true, device = hw_keys })
-- Volume down is also half of the screenshot chord, so it can't lower the
-- volume the moment it goes down: take over Omarchy's binding and let
-- omamobile-keys decide (a short wait for power, as on Android).
hl.unbind("XF86AudioLowerVolume")
o.bind("XF86AudioLowerVolume", "Volume down", "omamobile-keys volume-down", { locked = true, repeating = true, device = hw_keys })
-- Volume up goes through omamobile-keys too, so both volume keys can take a
-- photo while the Camera app is in front (and raise the volume otherwise).
hl.unbind("XF86AudioRaiseVolume")
o.bind("XF86AudioRaiseVolume", "Volume up", "omamobile-keys volume-up", { locked = true, repeating = true, device = hw_keys })
-- Its release ends Power + Volume Up push-to-talk (voice input, off unless
-- turned on in the voice settings); omamobile-keys ignores every other one.
o.bind("XF86AudioRaiseVolume", "Volume up released", "omamobile-keys volume-up-release", { locked = true, release = true, device = hw_keys })

-- A fresh phone (no name and email, or no PIN): a notification offers the
-- onboarding that Omarchy's installer does on a computer.
o.launch_on_start("omamobile-onboarding --nudge")

-- The screensaver turns the on-screen keyboard off while it runs and back on
-- when it exits (patches/omarchy/0006). A session restart, a reboot or the
-- lock can end it before it does, which left the keyboard off for good. No
-- screensaver runs at login, so turn it on here.
o.launch_on_start("gsettings set org.gnome.desktop.a11y.applications screen-keyboard-enabled true")

-- Hardware keys don't wake the screen, as on Android: power wakes it through
-- omamobile-keys, which decides from the screen's state when it is released.
-- With Omarchy's key_press_enables_dpms, the press itself lit the screen and
-- the release then turned it off again.
hl.config({ misc = { key_press_enables_dpms = false } })
-- Nor does a single touch: a double tap wakes it, as on Android
-- (omamobile-doubletap; the lock ignores touches while dark, patches/omarchy/0029),
-- so a touch in a pocket or a brush of the palm leaves it dark.
hl.config({ misc = { mouse_move_enables_dpms = false } })

-- Hyprland 0.57 turned quirks:skip_non_kms_dmabuf_formats on by default: it
-- offers clients only the formats a display plane can scan out. gs201's DECON
-- planes take XRGB8888, with no alpha, so the shell's transparent layers (home,
-- the back edges, the fingerprint target and guard) came out black. Composited
-- by the GPU, any format works. pcall: older Hyprland may not know the option.
pcall(hl.config, { quirks = { skip_non_kms_dmabuf_formats = false } })

-- The fingerprint target (omamobile.fingerprint) is drawn above the lock
-- screen too, where the lock runs its fingerprint conversation. 1, not 2: on
-- the lock it needs no touches (the bridge reads the touchscreen itself),
-- and the lock's PIN pad keeps clear of the sensor (patches/omarchy/0003).
hl.layer_rule({ match = { namespace = "^omamobile-fingerprint$" }, above_lock = 1, no_anim = true })
-- Recent apps bring the app up from under the finger and fade by themselves.
hl.layer_rule({ match = { namespace = "^omamobile-switcher$" }, no_anim = true })

-- The on-screen keyboard (squeekboard, namespace "osk") above the lock screen
-- too, taking touches (2): a password user's lock opens on the text field
-- (patches/omarchy/0011), and a session lock otherwise hides every other
-- surface, keyboards included.
hl.layer_rule({ match = { namespace = "^osk$" }, above_lock = 2 })

-- Calls (omamobile.call) above the lock too, taking touches (2): a ringing
-- call is answered from the lock screen, and the in-call controls stay
-- reachable while it's locked. The card offers call actions only.
hl.layer_rule({ match = { namespace = "^omamobile-call(-top)?$" }, above_lock = 2 })

-- The volume and brightness display above the lock too, for the volume keys
-- during a call answered there. 1, not 2: it only shows, the lock underneath
-- keeps every touch.
hl.layer_rule({ match = { namespace = "^omarchy-osd$" }, above_lock = 1 })

-- The on-screen keyboard's own keys (squeekboard/keyboards/: the action row
-- Mic, Paste, Emoji and Hide, and the globe). squeekboard can't run a command, so
-- each key sends an XF86 keysym and these binds act on it. squeekboard puts
-- every key on a keycode of a keymap it generates, and Hyprland resolves a
-- bind's keysym through kb_layout unless the device resolves binds by its
-- own keymap, so its virtual keyboard (named after the process) does. The
-- binds take keys from squeekboard only: a hardware keyboard's XF86Paste
-- still pastes.
local osk_device = "hl-virtual-keyboard-squeekboard"
local osk_only = { inclusive = true, list = { osk_device } }
-- No on-screen keyboard, Tactus included: its terminal keys have Ctrl, Alt
-- and Tab as squeekboard's do. (Tactus needs none of the binds above: its
-- own keys do what squeekboard's action row does.)
local not_osk = { inclusive = false, list = osk_devices }
hl.device({ name = osk_device, resolve_binds_by_sym = true })
local function voice(method)
  return "omarchy-shell shell call omamobile.voice " .. method .. " ''"
end
-- Mic opens the voice bar (omamobile.voice), the same bar as a hold on the
-- pill, with the destination from what is in front (the chip changes it).
-- squeekboard presses a keysym key on touch-down and releases it on
-- lift-off: held, it is push-to-talk; a short tap keeps listening hands free
-- until Done, and a tap while it listens is Done.
o.bind("XF86Dictate", "Keyboard: voice", voice("press"), { device = osk_only })
o.bind("XF86Dictate", "Keyboard: voice released", voice("release"), { device = osk_only, release = true })
-- Paste opens Omarchy's clipboard history (a tap pastes an entry), Emoji its
-- emoji picker (a tap types one; its search needs typed letters), and Hide
-- puts the keyboard away through omamobile.keyboard.
o.bind("XF86Paste", "Keyboard: clipboard", "omarchy-menu-clipboard", { device = osk_only })
o.bind("XF86EmojiPicker", "Keyboard: emoji", "omarchy-menu-emoji", { device = osk_only })
o.bind("XF86Keyboard", "Keyboard: hide", "omarchy-shell shell call omamobile.keyboard hideKeyboard ''", { device = osk_only })
-- The globe opens the language sheet (omamobile.keyboard) in place of
-- squeekboard's own popover, which was mouse-sized, stuck out above the
-- keyboard's surface where taps didn't land, and offered a GNOME settings
-- panel the phone doesn't have. XF86MediaLanguageMenu is KEY_LANGUAGE's.
o.bind("XF86MediaLanguageMenu", "Keyboard: languages", "omarchy-shell shell call omamobile.keyboard languages ''", { device = osk_only })
-- Resolving squeekboard's binds by keysym also lets its Ctrl, Alt, Tab,
-- Delete and F-keys reach Omarchy's own binds, which they never did: Ctrl +
-- Alt + Delete would close every window, F9 would start Voxtype instead of
-- reaching the terminal, Alt + Tab would switch windows. Those binds are
-- taken back here and given again to every keyboard but squeekboard
-- (Omarchy's default/hypr/bindings/tiling.lua and voxtype.lua). hl.unbind
-- takes a key's every bind, so a user's own bind on one of these keys in
-- bindings.lua goes too. squeekboard has no Super key, so SUPER binds are
-- out of its reach.
local function not_from_osk(keys, binds)
  hl.unbind(keys)
  for _, b in ipairs(binds) do
    local opts = b[3] or {}
    opts.device = not_osk
    o.bind(keys, b[1], b[2], opts)
  end
end
not_from_osk("CTRL + ALT + DELETE", { { "Close all windows", "omarchy-hyprland-window-close-all" } })
not_from_osk("ALT + TAB", {
  { "Focus on next window", hl.dsp.window.cycle_next() },
  { "Reveal active window on top", hl.dsp.window.bring_to_top() },
})
not_from_osk("ALT + SHIFT + TAB", {
  { "Focus on previous window", hl.dsp.window.cycle_next({ next = false }) },
  { "Reveal active window on top", hl.dsp.window.bring_to_top() },
})
not_from_osk("CTRL + ALT + TAB", { { "Focus on next monitor", hl.dsp.focus({ monitor = "+1" }) } })
not_from_osk("CTRL + ALT + SHIFT + TAB", { { "Focus on previous monitor", hl.dsp.focus({ monitor = "-1" }) } })
-- Dictation keys. Omarchy 4.0 binds F9 to Voxtype (voxtype.lua). Omarchy 4.5
-- binds Alt + Space to its dictation command when a backend is installed
-- (dictation.lua, which defines o.dictation_installed), and its migration
-- keeps F9 in the bindings.lua of someone who had dictation before. Either
-- way squeekboard's own F9 and Alt + Space belong to the app in front, and
-- the phone's way to dictate is the keyboard's Mic key and the Dictation
-- tile. An F9 line in bindings.lua that isn't that migration's is the
-- owner's and is left alone.
local function migrated_f9()
  local file = io.open((os.getenv("HOME") or "") .. "/.config/hypr/bindings.lua", "r")
  if not file then return false end
  local text = file:read("*a")
  file:close()
  return text:find('o.bind_hold("F9", "Start dictation (push-to-talk)", "omarchy-dictation start"', 1, true) ~= nil
end
if o.dictation_installed then
  if o.dictation_installed() then
    not_from_osk("ALT + SPACE", { { "Toggle dictation", "omarchy-dictation toggle" } })
    if migrated_f9() then
      hl.unbind("F9")
      o.bind_hold("F9", "Start dictation (push-to-talk)", "omarchy-dictation start",
        "Stop dictation (push-to-talk)", "omarchy-dictation stop", { device = not_osk })
    end
  end
elseif o.cmd_present("voxtype") then
  not_from_osk("F9", {
    { "Start dictation (push-to-talk)", "voxtype record start" },
    { "Stop dictation (push-to-talk)", "voxtype record stop", { release = true } },
  })
end

-- The bell of an app whose key is held: one ring for each of its 40 repeats a
-- second, each a whole sound over the last, is a roar (Backspace in a
-- terminal with nothing left to delete). The first ones ring; then none until
-- it has been quiet for a moment. Hyprland tells us before it plays, and looks
-- up the sound after.
if hl.on and hl.timer and hl.config and hl.get_config then
  local rings, ringing, sound = 0, false, nil
  hl.on("window.bell", function()
    rings = rings + 1
    local this = rings
    if ringing and sound == nil then
      local ok, now = pcall(hl.get_config, "misc.bell_sound")
      sound = ok and type(now) == "string" and now or "default"
      pcall(hl.config, { misc = { bell_sound = "none" } })
    end
    ringing = true
    hl.timer(function()
      if this ~= rings then return end
      ringing = false
      if sound ~= nil then pcall(hl.config, { misc = { bell_sound = sound } }) end
      sound = nil
    end, { timeout = 120, type = "oneshot" })
  end)
end

-- 1Password's desktop hotkey (default/hypr/bindings/applications.lua) runs
-- omarchy-launch-1password, which pins --force-device-scale-factor=1. When
-- 1Password is installed and the owner hasn't bound the key themselves, launch
-- it through omamobile-launch so it picks up the phone's fitted .desktop entry
-- (omamobile-browser-setup) and opens on its own screen.
local function user_bound_passwords()
  local file = io.open((os.getenv("HOME") or "") .. "/.config/hypr/bindings.lua", "r")
  if not file then return false end
  local text = file:read("*a")
  file:close()
  for line in text:gmatch("[^\n]+") do
    local code = line:gsub("%-%-.*$", ""):upper():gsub("%s+", "")
    if code:find("SUPER+SHIFT+SLASH", 1, true) then
      return true
    end
  end
  return false
end
if o.cmd_present("1password") and not user_bound_passwords() then
  hl.unbind("SUPER + SHIFT + SLASH")
  o.bind("SUPER + SHIFT + SLASH", "Passwords", "omamobile-launch app 1password")
end

-- Device packages may add their own session settings in one optional file,
-- loaded after the shared rules above. pcall: a broken device file logs its
-- error and the shared rules stay in force. No file, no change.
local device_hook = "/usr/share/omamobile/hypr/device.lua"
local device_file = io.open(device_hook, "r")
if device_file then
  device_file:close()
  local ok, err = pcall(dofile, device_hook)
  if not ok then print("omamobile: " .. device_hook .. ": " .. tostring(err)) end
end
