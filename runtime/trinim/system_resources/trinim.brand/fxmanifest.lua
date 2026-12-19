fx_version 'trinim-alpha'
games { 'larp', 'gta5', 'rdr3' }

version     '0.1.0'
author      'pitchlakestudiostt'
description 'TriniM branded overlay — logo at the top centre of the player screen.'

ui_page 'html/index.html'

client_script 'cl_brand.lua'

files {
    'html/index.html',
    'html/style.css',
    'html/logo.png',
}

nui_callback_strict_mode 'true'
