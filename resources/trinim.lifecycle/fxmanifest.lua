fx_version 'trinim-alpha'
games { 'larp', 'gta5', 'rdr3' }

version      '0.1.0'
author       'pitchlakestudiostt'
description  'Player lifecycle: death and respawn flow. Reschedules on activation if dead.'

server_script 'main.lua'
trinim_config 'config.toml'

trinim_permission 'sessions.read'
trinim_permission 'characters.read'
trinim_permission 'vitals.manage'
