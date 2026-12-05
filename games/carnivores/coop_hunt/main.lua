-- Co-op Hunt
-- H  toggle hosting a session (friends join you). Share your IP address and PORT with them.
-- L  look for a friend already hosting on your own local network (home WiFi/LAN) and join
--    them automatically - no address to type. Internet friends still need J or I below.
-- J  toggle joining the friend configured below as JOIN_ADDRESS/JOIN_PORT (needs their real
--    IP and a forwarded port - use I instead if neither of you wants to touch router settings).
-- I  toggle joining through the Steam relay helper (steam_relay.exe/.py, in the steam_relay
--    folder next to carnivores.exe) instead of a direct IP - no port forwarding, no IP to
--    share, just Steam running on both ends. Run "steam_relay host" (them) / "steam_relay
--    join <lobbyid>" (you) FIRST - it launches the game for you too, since a Lua mod can't
--    start an external program itself - then press I once it says ready. Hosting itself
--    needs no separate relay step beyond running steam_relay yourself - H already listens
--    on 127.0.0.1, which is exactly where their relay connects to from the Steam side.
-- Once connected, creatures and hits sync automatically. Everyone still has to pick
-- the same map from the hunt menu themselves - this mod does not pick it for you.
-- SESSION_PASSWORD (optional): set the same value on the host and every joiner and
-- anyone who connects without it gets kicked after AUTH_TIMEOUT seconds. This is a
-- casual "keep randoms out" gate, not real security - the connection isn't encrypted.

local PLAYER_NAME  = "Player"          -- edit: your name, shown to the other players
local HOST_PORT    = 27015             -- edit if you want a different port when hosting (forward this UDP port on your router for internet play; not needed on the same LAN, or over I)
local JOIN_ADDRESS = "203.0.113.10"    -- edit: the host's IP address (ask whoever is hosting) - only needed for J, not for L or I
local JOIN_PORT    = 27015             -- edit: the host's port (same number as their HOST_PORT)
local STEAM_RELAY_PORT = 27016         -- I: the local port steam_relay's join mode listens on - must match JOIN_LOCAL_PORT in steam_relay.py/.exe
local SESSION_PASSWORD = ""            -- edit: set the same password on the host and every joiner to keep randoms out. Leave "" to allow anyone in.
local AUTH_TIMEOUT = 5                 -- host: seconds a joiner has to send the right password before being kicked
local DISCOVER_WAIT = 2                -- L: seconds to listen for LAN replies before connecting to the first one found

local function msg(text) pcall(game.message, text) end

local hosting = false
local joining = false
local joinTimer = 0
local discovering = false
local discoverTimer = 0
local pendingAuth = {}  -- host only: peer id -> seconds waited for the right password

local function ensureAllowed()
  if net.allowed() then return true end
  pcall(net.request, "Co-op Hunt: connect with friends to hunt the same animals together")
  return net.allowed()
end

local function onConnected()
  pcall(net.sync, true)
  pcall(net.huntRemotes, true)
end

local function startJoin(address, port, label)
  local ok = pcall(net.join, address, port, PLAYER_NAME)
  if ok then
    joining = true
    joinTimer = 0
    msg("Connecting to " .. tostring(label or address) .. " ...")
  else
    msg("Failed to start connecting")
  end
end

keys.bind("H", function()
  if joining or discovering or net.connected() then msg("Already in a network session - press J first to leave it"); return end
  if hosting then
    pcall(net.leave)
    hosting = false
    msg("Stopped hosting")
    return
  end
  if not ensureAllowed() then msg("Network permission denied"); return end
  local ok = pcall(net.host, HOST_PORT, PLAYER_NAME, 8)
  if ok then
    hosting = true
    onConnected()
    msg("Hosting on port " .. tostring(HOST_PORT) .. " - friends on your LAN can press L, others need your IP address and this port")
  else
    msg("Failed to start hosting")
  end
end)

keys.bind("L", function()
  if hosting then msg("Already hosting - friends on your LAN find you automatically"); return end
  if joining or discovering or net.connected() then msg("Already in a network session - press J first to leave it"); return end
  if not ensureAllowed() then msg("Network permission denied"); return end
  local ok = pcall(net.discover)
  if ok then
    discovering = true
    discoverTimer = 0
    msg("Looking for a hunt on your local network ...")
  else
    msg("Failed to search the network")
  end
end)

keys.bind("J", function()
  if hosting then msg("Already hosting - press H first to stop"); return end
  if joining or discovering or net.connected() then
    pcall(net.leave)
    joining = false
    discovering = false
    msg("Left the session")
    return
  end
  if not ensureAllowed() then msg("Network permission denied"); return end
  startJoin(JOIN_ADDRESS, JOIN_PORT, JOIN_ADDRESS .. ":" .. tostring(JOIN_PORT))
end)

keys.bind("I", function()
  if hosting then msg("Already hosting - press H first to stop"); return end
  if joining or discovering or net.connected() then
    pcall(net.leave)
    joining = false
    discovering = false
    msg("Left the session")
    return
  end
  if not ensureAllowed() then msg("Network permission denied"); return end
  startJoin("127.0.0.1", STEAM_RELAY_PORT, "the Steam relay")
end)

on("net_joined", function(e)
  if hosting then
    onConnected()
    if SESSION_PASSWORD ~= "" and e and e.peer ~= nil then pendingAuth[e.peer] = 0 end
  end
  msg(tostring(e and e.playerName or "A player") .. " joined")
end)

on("net_left", function(e)
  if e and e.peer ~= nil then pendingAuth[e.peer] = nil end
  msg("A player left" .. ((e and e.reason) and (": " .. tostring(e.reason)) or ""))
end)

net.on("coophunt:pw", function(e)
  if not hosting or not e or pendingAuth[e.from] == nil then return end
  pendingAuth[e.from] = nil
  if e.data ~= SESSION_PASSWORD then pcall(net.kick, e.from, "wrong password") end
end)

on("frame", function(e)
  local dt = (e and e.dt) or 0

  if discovering then
    discoverTimer = discoverTimer + dt
    if discoverTimer > DISCOVER_WAIT then
      discovering = false
      local ok, games = pcall(net.lanGames)
      local found = ok and games and games[1] or nil
      if found then
        startJoin(found.address, found.port, found.name or found.address)
      else
        msg("No hunt found on your local network - ask your friend for their IP and use J instead")
      end
    end
  end

  if joining then
    if net.connected() then
      joining = false
      onConnected()
      if SESSION_PASSWORD ~= "" then pcall(net.send, 0, "coophunt:pw", SESSION_PASSWORD, true) end
      msg("Connected! Pick the same map as your friend to hunt together")
    else
      joinTimer = joinTimer + dt
      if joinTimer > 10 then
        joining = false
        local ok, err = pcall(net.error)
        msg("Couldn't connect" .. ((ok and err and err ~= "") and (": " .. tostring(err)) or " - check the address and port"))
      end
    end
  end

  if hosting and SESSION_PASSWORD ~= "" then
    for peer, waited in pairs(pendingAuth) do
      waited = waited + dt
      if waited > AUTH_TIMEOUT then
        pendingAuth[peer] = nil
        pcall(net.kick, peer, "wrong password")
      else
        pendingAuth[peer] = waited
      end
    end
  end
end)

on("unload", function()
  if hosting or joining or discovering or net.connected() then pcall(net.leave) end
end)
