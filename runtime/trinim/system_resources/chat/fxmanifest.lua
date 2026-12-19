-- Baseline chat for TriniM. NUI page, server broker, client sender.
-- Shipped as part of TriniM's asset bundle; operators can replace it with their own.

fx_version 'trinim-alpha'
games { 'larp', 'gta5', 'rdr3' }

version      '0.1.0'
author       'pitchlakestudiostt'
description  'Baseline NUI-based chat with /say, /me, channels.'
repository   'https://github.com/pitchlakestudiostt/TriniM'

ui_page 'html/ui.html'

client_script 'cl_chat.lua'
server_script 'sv_chat.lua'

files {
    'html/ui.html',
    'html/ui.css',
    'html/ui.js',
}

nui_callback_strict_mode 'true'
