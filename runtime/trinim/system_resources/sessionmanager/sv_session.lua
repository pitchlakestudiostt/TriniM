-- Minimal session manager. Tracks connect/drop and names the player.

local joined = {}

trinim.on('session.authenticated', function(e)
    joined[e.session] = { at = trinim.time.now_ms(), name = e.display_name }
    trinim.log.info('session', e.session, 'joined as', e.display_name)
end)

trinim.on('session.suspended', function(e)
    trinim.log.info('session', e.session, 'suspended')
end)

trinim.on('session.closed', function(e)
    joined[e.session] = nil
    trinim.log.info('session', e.session, 'closed')
end)

trinim.commands.register('who', 'list online sessions', function()
    local out = {}
    for s, info in pairs(joined) do out[#out + 1] = s .. ' ' .. (info.name or '?') end
    return table.concat(out, '\n')
end)
