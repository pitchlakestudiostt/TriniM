-- The metatable-magic that lets fxmanifest.lua write
--
--     client_script 'foo.lua'
--     server_scripts { 'a.lua', 'b.lua' }
--     files { 'ui/**/*.html' }
--
-- instead of structured tables. Same shape FXServer's own resource_init.lua uses.
--
-- The host (trinim-server) replaces `AddMetaData` with a C function that collects every
-- key/value pair into the manifest record for this resource. Running this file sets up
-- the global metatable so any symbol a manifest writes becomes an AddMetaData call.
return function(chunk)
    local addMetaData = AddMetaData

    setmetatable(_G, {
        __index = function(t, k)
            local raw = rawget(t, k)
            if raw then return raw end

            return function(value)
                local newK = k

                if type(value) == 'table' then
                    -- `client_scripts { ... }` collapses to repeated `client_script` entries.
                    if k:sub(-1) == 's' then newK = k:sub(1, -2) end
                    for _, v in ipairs(value) do addMetaData(newK, v) end
                else
                    addMetaData(k, value)
                end

                -- The legacy two-call form `name 'foo' 'bar'` — do nothing with the
                -- second call; it stays for compatibility with old manifests.
                return function(_) end
            end
        end,
    })

    chunk()
end
