-- SPDX-License-Identifier: MIT
-- Headphones or a sound adapter take over when they connect, as on Android.
--
-- WirePlumber plays on the output that was chosen last, and one chosen while
-- the headphones were away wins over them for good. So a Bluetooth or USB
-- output that connects is made the choice, once per connection: another can
-- still be picked while it is connected, and when it goes, the one before
-- counts again.

log = Log.open_topic ("s-apollo-output")
local seen = {}

SimpleEventHook {
  name = "apollo/connected-output",
  interests = {
    EventInterest {
      Constraint { "event.type", "=", "node-added" },
      Constraint { "media.class", "=", "Audio/Sink" },
      Constraint { "device.id", "+" },
    },
  },
  execute = function (event)
    local props = event:get_subject ().properties
    local name = props ["node.name"]
    if not name then
      return
    end

    -- A changed Bluetooth codec is a new node on the same device. The serial,
    -- unlike the id, is never used again.
    local source = event:get_source ()
    local device = source:call ("get-object-manager", "device"):lookup {
      Constraint { "bound-id", "=", props ["device.id"], type = "gobject" }
    }
    -- The bus is the device's: a Bluetooth output doesn't name it
    local bus = device and device.properties ["device.bus"]
    if bus ~= "bluetooth" and bus ~= "usb" then
      return
    end
    local serial = device.properties ["object.serial"]
    if not serial or seen [serial] then
      return
    end
    seen [serial] = true

    local metadata = source:call ("get-object-manager", "metadata"):lookup {
      Constraint { "metadata.name", "=", "default" }
    }
    if not metadata then
      return
    end
    log:info ("connected: " .. name)
    metadata:set (0, "default.configured.audio.sink", "Spa:String:JSON",
        Json.Object { ["name"] = name }:to_string ())
  end
}:register ()
