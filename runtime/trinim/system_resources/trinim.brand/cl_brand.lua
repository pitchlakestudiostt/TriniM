-- trinim.brand — shows the TriniM logo at the top centre of the player's screen.
--
-- The NUI page opens as soon as the resource starts. It responds to:
--   `brand.show`  — fade the logo in
--   `brand.hide`  — fade it out
--   `brand.pulse` — a short pulse animation (used on join/respawn)

local visible = true

local function post(name, data)
    SendNuiMessage(json and json.encode and json.encode({ type = name, payload = data or {} })
                        or ('{"type":"' .. name .. '"}'))
end

CreateThread(function()
    -- Settle after loading screen before fading in.
    Wait(2000)
    post('brand.show')
end)

trinim.on('session.character_activated', function()
    post('brand.pulse')
end)

RegisterCommand('brand', function(_, args)
    if not args[1] then
        post(visible and 'brand.hide' or 'brand.show')
        visible = not visible
        return
    end
    if args[1] == 'show'  then visible = true;  post('brand.show')  end
    if args[1] == 'hide'  then visible = false; post('brand.hide')  end
    if args[1] == 'pulse' then post('brand.pulse') end
end, false)
