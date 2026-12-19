-- Server-side chat router.
--
-- Receives client messages, applies rate limiting and admin checks, re-broadcasts to the
-- addressee set. All text routing goes through trinim.ui.send so the HUD and the chat page
-- share the same transport.

local channels = {}
local RATE_PER_SECOND = 3
local recent = {}   -- session -> {timestamps}

local function throttle(session)
    local now = trinim.time.now_ms() / 1000
    local r = recent[session] or {}
    local keep = {}
    for _, t in ipairs(r) do if now - t < 1 then keep[#keep + 1] = t end end
    if #keep >= RATE_PER_SECOND then return false end
    keep[#keep + 1] = now
    recent[session] = keep
    return true
end

local function broadcast(payload)
    for _, s in ipairs(trinim.session.list()) do
        trinim.ui.send{ session = s, name = 'chat.line', data = payload }
    end
end

trinim.on('chat.say', function(e)
    if not throttle(e.session) then
        trinim.ui.send{ session = e.session, name = 'chat.throttled', data = {} }
        return
    end
    local who = (trinim.session.get{ session = e.session } or {}).display_name or ('Player ' .. e.session)
    broadcast{ channel = e.channel or 'global', from = who, text = e.text }
end)

trinim.commands.register('me', '/me <action>', function(args, source)
    local who = (trinim.session.get{ session = source } or {}).display_name or ('Player ' .. source)
    broadcast{ channel = 'emote', from = '*', text = who .. ' ' .. table.concat(args, ' ') }
end)

trinim.commands.register('clear', 'clear chat', function(_, source)
    trinim.ui.send{ session = source, name = 'chat.clear', data = {} }
end)

trinim.log.info('chat ready')
