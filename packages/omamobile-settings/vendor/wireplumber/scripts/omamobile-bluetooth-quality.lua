-- SPDX-License-Identifier: MIT
-- Puts the setting "omamobile.bluetooth-quality" on Bluetooth headphones that
-- use LDAC: when they connect, and at once when it changes, without a break in
-- the sound. Other codecs have no such choice.

log = Log.open_topic ("s-omamobile-bluetooth-quality")

local SETTING = "omamobile.bluetooth-quality"
local LEVELS = { auto = -1, hq = 0, mq = 2 } -- PipeWire's numbers

local function apply (node)
  local quality = Settings.get_string (SETTING)
  if not LEVELS [quality] then
    quality = "auto"
  end
  log:notice (quality .. " on " .. tostring (node.properties ["node.name"]))
  node:set_param ("Props", Pod.Object {
    "Spa:Pod:Object:Param:Props", "Props",
    quality = LEVELS [quality],
  })
end

SimpleEventHook {
  name = "omamobile/bluetooth-quality",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-added" },
      Constraint { "media.class", "=", "Audio/Sink" },
      Constraint { "api.bluez5.codec", "=", "ldac" },
    },
  },
  execute = function (event)
    apply (event:get_subject ())
  end
}:register ()

local function apply_all ()
  for node in Plugin.find ("standard-event-source"):call ("get-object-manager", "node"):iterate {
    Constraint { "media.class", "=", "Audio/Sink" },
    Constraint { "api.bluez5.codec", "=", "ldac", type = "pw" },
  } do
    apply (node)
  end
end

Settings.subscribe (SETTING, apply_all)
apply_all () -- those that were there before this script
