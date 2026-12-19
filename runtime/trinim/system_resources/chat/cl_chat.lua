-- Client-side bridge. Owns the NUI focus, hotkeys, and the text transport in both
-- directions.

local open = false

RegisterNuiCallback('chat.send', function(data, cb)
    trinim.emit('chat.say', { text = data.text, channel = data.channel })
    cb('ok')
end)

RegisterNuiCallback('chat.close', function(_, cb)
    SetNuiFocus(false, false)
    open = false
    cb('ok')
end)

trinim.on('chat.line', function(e)
    SendNuiMessage(json.encode({ type = 'line', payload = e }))
end)

trinim.on('chat.clear', function()
    SendNuiMessage(json.encode({ type = 'clear' }))
end)

-- T opens chat (matching FiveM convention).
RegisterCommand('chat', function()
    if open then return end
    open = true
    SetNuiFocus(true, true)
    SendNuiMessage(json.encode({ type = 'focus' }))
end, false)

RegisterKeyMapping('chat', 'Open chat', 'keyboard', 't')
