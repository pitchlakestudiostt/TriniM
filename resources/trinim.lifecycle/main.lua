-- Reference resource: the player lifecycle around death.
--
-- The vitals service makes a character dead when its health reaches zero; when and where it
-- comes back is this resource's rule. A character can still be dead when its player returns
-- (the state is persisted), so activation is checked too.

local cfg = trinim.config
local delay = cfg.respawn_delay_ms or 8000
local pending = {}   -- character_id -> timer id

local function respawn(character_id)
  pending[character_id] = nil
  local ok, v = pcall(trinim.players.vitals, {character_id = character_id})
  if not ok or v.state ~= "dead" then return end
  local done, err = pcall(trinim.players.respawn, {character_id = character_id, spawn_point = cfg.spawn_point})
  if not done then trinim.log.warn("respawn of", character_id, "failed:", err) end
end

local function schedule(character_id, ms)
  if pending[character_id] then return end
  pending[character_id] = trinim.timer.after(ms, function() respawn(character_id) end)
end

trinim.on("gameplay.player.died", function(e)
  local id = pending[e.character_id]
  if id then trinim.timer.cancel(id); pending[e.character_id] = nil end
  schedule(e.character_id, delay)
end)

trinim.on("session.character_activated", function(e)
  local ok, v = pcall(trinim.players.vitals, {character_id = e.character_id})
  if ok and v.state == "dead" then schedule(e.character_id, 1000) end
end)

local function drop(e)
  local id = pending[e.character_id]
  if id then trinim.timer.cancel(id); pending[e.character_id] = nil end
end
trinim.on("session.character_deactivated", drop)
trinim.on("session.suspended", drop)
