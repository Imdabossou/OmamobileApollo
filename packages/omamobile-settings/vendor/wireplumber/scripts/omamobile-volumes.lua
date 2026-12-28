-- SPDX-License-Identifier: MIT
-- A volume for ringtones and notifications, and one for alarms, next to the
-- volume of everything else (media), as on Android.
--
-- While one of them sounds and no media plays, the output has its volume: the
-- volume keys then change that one, and media gets its own back afterwards.
-- When media plays along, the output stays as it is and the sound itself is
-- made quieter; never louder, which would distort. When that media stops, as for
-- a call that rings, the output is lent after all. Calls have an output of
-- their own, with its own volume: nothing is touched there.
--
-- The metadata object "omamobile-volumes" has the volumes, for the Settings
-- app: ring and alarm, 0 to 1 on the scale of wpctl. One that nobody has set
-- is that of the output when it is first needed. While the output is lent out,
-- media is there too: what it gets back.

log = Log.open_topic ("s-omamobile-volumes")

local GROUPS = {
  Event = "ring", Notification = "ring", Ringtone = "ring",
  event = "ring", notification = "ring", ringtone = "ring",
  Alarm = "alarm", alarm = "alarm",
}
local SETTLE = 400 -- ms; the sounds of one ring follow each other

local state = State ("omamobile-volumes")
local saved = state:load ()  -- ring, alarm, and media.OUTPUT for one that is lent out
local mixer = Plugin.find ("mixer-api")
mixer ["scale"] = "cubic"

local volumes = nil          -- the metadata object
local sounding = {}          -- streams with a group, by id
local lent = nil             -- { node, name, group }: the output that has a group's volume
local settle = nil

local function store ()
  state:save_after_timeout (saved)
end

local function round (volume)
  return math.floor (volume * 100 + 0.5) / 100
end

local function tell_media (volume)
  if volumes then
    volumes:set (0, "media", volume and "Spa:Float", volume and tostring (volume))
  end
end

local function volume_of (id)
  local now = mixer:call ("get-volume", id)
  return now and now.volume
end

local function set (group, volume)
  volume = round (math.max (0, math.min (1, volume)))
  if tonumber (saved [group]) ~= volume then
    saved [group] = tostring (volume)
    store ()
  end
  if volumes then
    volumes:set (0, group, "Spa:Float", tostring (volume))
  end
end

local function manager (name)
  return Plugin.find ("standard-event-source"):call ("get-object-manager", name)
end

-- The output that sound goes to.
local function output ()
  local metadata = manager ("metadata"):lookup {
    Constraint { "metadata.name", "=", "default" }
  }
  local value = metadata and metadata:find (0, "default.audio.sink")
  local name = value and Json.Raw (value):parse ().name
  return name and manager ("node"):lookup {
    Constraint { "node.name", "=", name },
    Constraint { "media.class", "=", "Audio/Sink" },
  }
end

local function in_call (node)
  local name = node.properties ["node.name"] or ""
  local profile = node.properties ["device.profile.name"] or ""
  return (name .. profile):lower ():find ("voice[_%- ]?call") ~= nil
end

local function media_plays ()
  for node in manager ("node"):iterate {
    Constraint { "media.class", "=", "Stream/Output/Audio" },
  } do
    if node.state == "running" and not sounding [node ["bound-id"]]
        and not node.properties ["filter.smart"]
        and not node.properties ["node.link-group"] then
      return true
    end
  end
  return false
end

-- The sound's own volume. Always set, as WirePlumber gives a stream the one that
-- the last of its kind had.
local function make (stream, volume)
  local channels = 2
  for pod in stream:iterate_params ("Format") do
    local format = pod:parse ()
    local count = format and format.properties and format.properties.channels
    if type (count) == "table" then
      count = count [1]
    end
    channels = tonumber (count) or channels
  end
  local each = { "Spa:Float" }
  for _ = 1, channels do
    table.insert (each, volume ^ 3) -- as wpctl counts
  end
  stream:set_param ("Props", Pod.Object {
    "Spa:Pod:Object:Param:Props", "Props",
    channelVolumes = Pod.Array (each),
  })
end

local function give_back ()
  if settle then
    settle:destroy ()
    settle = nil
  end
  if not lent then
    return
  end
  local was = lent
  lent = nil
  tell_media (nil)
  local key = "media." .. was.name
  local media = tonumber (saved [key])
  local node = manager ("node"):lookup {
    Constraint { "bound-id", "=", was.node, type = "gobject" },
    Constraint { "node.name", "=", was.name },
  }
  -- An output that is gone gets it when it is back.
  if node and media then
    log:info ("media again on " .. was.name)
    mixer:call ("set-volume", was.node, media)
    saved [key] = nil
    store ()
  end
end

local function lend (node, group)
  local id, name = node ["bound-id"], node.properties ["node.name"]
  local now = volume_of (id)
  if not now then
    return
  end
  if not saved [group] then
    set (group, now)
  end
  if not (lent and lent.node == id) then
    give_back ()
    saved ["media." .. name] = tostring (now)
    store ()
    tell_media (now)
  end
  lent = { node = id, name = name, group = group }
  log:info (group .. " on " .. name)
  mixer:call ("set-volume", id, tonumber (saved [group]))
end

local function sound_starts (stream, group)
  local id = stream ["bound-id"]
  sounding [id] = group
  if settle then
    settle:destroy ()
    settle = nil
  end
  local node = output ()
  local own = 1
  if node and not in_call (node) then
    if lent and lent.node == node ["bound-id"] then
      -- An alarm goes before a ringtone.
      if lent.group ~= group and group == "alarm" then
        lend (node, group)
      end
    elseif not media_plays () then
      lend (node, group)
    else
      local now, wanted = volume_of (node ["bound-id"]), tonumber (saved [group])
      if now and wanted and now > 0 then
        own = math.min (1, wanted / now)
      end
    end
  end
  make (stream, own)
end

-- Media stopped under a sound that was made quieter for it.
local function media_stops ()
  local node = next (sounding) and not lent and output ()
  if not node or in_call (node) or media_plays () then
    return
  end
  local group = "ring"
  for _, one in pairs (sounding) do
    if one == "alarm" then
      group = one
    end
  end
  lend (node, group)
  if not lent then
    return
  end
  for id in pairs (sounding) do
    local stream = manager ("node"):lookup { Constraint { "bound-id", "=", id, type = "gobject" } }
    if stream then
      make (stream, 1)
    end
  end
end

-- A node that is gone says nothing about itself any more, so look which are left.
local function sound_ends ()
  local ended = false
  for id in pairs (sounding) do
    if not manager ("node"):lookup { Constraint { "bound-id", "=", id, type = "gobject" } } then
      sounding [id] = nil
      ended = true
    end
  end
  if not ended or next (sounding) or not lent then
    return
  end
  settle = Core.timeout_add (SETTLE, function ()
    settle = nil
    give_back ()
    return false
  end)
end

SimpleEventHook {
  name = "omamobile/sound-starts",
  after = "node/restore-stream",
  before = "node/create-item",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-added" },
      Constraint { "media.class", "=", "Stream/Output/Audio" },
    },
  },
  execute = function (event)
    local stream = event:get_subject ()
    local group = GROUPS [stream.properties ["media.role"] or ""]
    if group then
      sound_starts (stream, group)
    end
  end
}:register ()

SimpleEventHook {
  name = "omamobile/sound-ends",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-removed" },
    },
  },
  execute = function (_)
    sound_ends ()
    media_stops ()
  end
}:register ()

SimpleEventHook {
  name = "omamobile/media-stops",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-state-changed" },
      Constraint { "media.class", "=", "Stream/Output/Audio" },
    },
  },
  execute = function (_)
    media_stops ()
  end
}:register ()

-- An output that went, or WirePlumber itself, while it had another volume.
local function output_back (node)
  local id, key = node ["bound-id"], "media." .. (node.properties ["node.name"] or "")
  if lent and lent.node == id or not saved [key] then
    return
  end
  -- The device puts its last volume on it first, and the mixer may not know
  -- it yet.
  local tries = 10
  Core.timeout_add (SETTLE, function ()
    local media = tonumber (saved [key])
    tries = tries - 1
    if not media or lent and lent.node == id then
      return false
    elseif not volume_of (id) then
      return tries > 0
    end
    log:info ("media again on " .. key)
    mixer:call ("set-volume", id, media)
    saved [key] = nil
    store ()
    return false
  end)
end

SimpleEventHook {
  name = "omamobile/output-back",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-added" },
      Constraint { "media.class", "=", "Audio/Sink" },
    },
  },
  execute = function (event)
    output_back (event:get_subject ())
  end
}:register ()

-- The volume keys, or a slider, while it sounds.
mixer:connect ("changed", function (_, id)
  if lent and lent.node == id then
    local now = volume_of (id)
    if now and math.abs (now - (tonumber (saved [lent.group]) or -1)) > 0.004 then
      set (lent.group, now)
    end
  end
end)

local object = ImplMetadata ("omamobile-volumes")
object:activate (Features.ALL, function (m, e)
  if e then
    log:warning ("no volumes: " .. tostring (e))
    return
  end
  volumes = m
  for _, group in ipairs { "ring", "alarm" } do
    if saved [group] then
      m:set (0, group, "Spa:Float", saved [group])
    end
  end
  -- Outputs that were there before this script.
  for node in manager ("node"):iterate {
    Constraint { "media.class", "=", "Audio/Sink" },
  } do
    output_back (node)
  end
  -- Settings writes here.
  m:connect ("changed", function (_, _, key, _, value)
    local volume = tonumber (value)
    if key == "media" and lent and volume then
      saved ["media." .. lent.name] = tostring (volume)
      store ()
      return
    end
    if (key ~= "ring" and key ~= "alarm") or not volume or tonumber (saved [key]) == volume then
      return
    end
    set (key, volume)
    if lent and lent.group == key then
      mixer:call ("set-volume", lent.node, tonumber (saved [key]))
    end
  end)
end)
