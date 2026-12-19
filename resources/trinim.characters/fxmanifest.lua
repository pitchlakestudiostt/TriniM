fx_version 'trinim-alpha'
games { 'larp', 'gta5', 'rdr3' }

version      '0.1.0'
author       'pitchlakestudiostt'
description  'Login flow: character menu after login, creation, selection, switching. Exports character_of(session) for other resources.'

server_script 'main.lua'

-- Config lives in config.toml alongside this manifest; the server exposes it as trinim.config.
trinim_config 'config.toml'

-- Grants requested from the server.
trinim_permission 'sessions.read'
trinim_permission 'sessions.manage'
trinim_permission 'characters.manage'
trinim_permission 'characters.data'
trinim_permission 'commands.register'
