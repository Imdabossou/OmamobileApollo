-- SPDX-License-Identifier: MIT
-- Nothing an app plays goes to a call's outputs.
--
-- In a call the sound card has a profile of its own. Its earpiece and speaker
-- outputs are there for the volume keys: the caller's voice comes from the
-- modem and never passes through PipeWire. The amps then add up to 12 dB, which
-- suits a voice; music sent there came out of the earpiece as a loud, distorted
-- roar. So what would go there plays on Bluetooth or USB, or waits until
-- the call is over.

lutils = require ("linking-utils")
cutils = require ("common-utils")
log = Log.open_topic ("s-apollo-call-guard")

local function of_a_call (props)
  local name = (props ["node.name"] or "") .. (props ["device.profile.name"] or "")
  return name:lower ():find ("voice[_%- ]?call") ~= nil
end

-- The bus is the device's: a Bluetooth output doesn't name it
local function is_connected_output (source, props)
  local device = props ["device.id"] and source:call ("get-object-manager", "device"):lookup {
    Constraint { "bound-id", "=", props ["device.id"], type = "gobject" }
  }
  local bus = device and device.properties ["device.bus"]
  return bus == "bluetooth" or bus == "usb"
end

local function elsewhere (source, om, si)
  local best, best_priority = nil, -1
  for target in om:iterate {
    type = "SiLinkable",
    Constraint { "item.node.type", "=", "device" },
    Constraint { "item.node.direction", "=", "input" },
    Constraint { "media.type", "=", "Audio" },
  } do
    local node = target:get_associated_proxy ("node")
    local priority = tonumber (target.properties ["priority.session"]) or 0
    if node and not of_a_call (node.properties)
        and is_connected_output (source, node.properties)
        and lutils.canLink (si.properties, target)
        and lutils.haveAvailableRoutes (target.properties)
        and priority > best_priority then
      best, best_priority = target, priority
    end
  end
  return best
end

SimpleEventHook {
  name = "apollo/call-guard",
  after = { "linking/find-audio-group-target", "linking/find-defined-target",
            "linking/find-media-role-target", "linking/find-media-role-sink-target",
            "linking/find-default-target", "linking/find-filter-target",
            "linking/find-best-target", "linking/get-filter-from-target" },
  before = "linking/prepare-link",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "select-target" },
    },
  },
  execute = function (event)
    local source, om, si, si_props, si_flags, target =
        lutils:unwrap_select_target_event (event)
    local node = target and target:get_associated_proxy ("node")
    if not node or si_props ["item.node.direction"] ~= "output"
        or not of_a_call (node.properties) then
      return
    end
    local other = elsewhere (source, om, si)
    log:info (si, string.format ("%s kept off %s: %s",
        tostring (si_props ["node.name"]), tostring (node.properties ["node.name"]),
        other and "plays elsewhere" or "waits"))
    si_flags.can_passthrough = false
    event:set_data ("target", other)
    -- Nowhere to play and nothing to undo: wait without telling the app that
    -- there is no output, which some take badly.
    if not other and not si_flags.peer_id then
      event:stop_processing ()
    end
  end
}:register ()
