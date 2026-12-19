# TriniM server runtime

Everything a shipped TriniM server needs **alongside** `trinim-server.exe`. This folder is
copied verbatim into the release zip by `ops/Package-Server.ps1`.

```
runtime/
├── README.md               this file
├── components.json         loadable components, same shape as FXServer's
├── server.cfg.example      operator-facing config template
├── start.bat               Windows bootstrap
├── start.sh                Linux bootstrap
└── trinim/
    ├── scripting/
    │   ├── resource_init.lua   fxmanifest.lua DSL bootstrap
    │   └── natives.json        natives table (empty today; filled as the adapter grows)
    └── system_resources/
        ├── chat/               baseline NUI chat
        ├── sessionmanager/     connect/drop logging + /who
        └── monitor/            admin-panel stub
```

## Running a server

```
trinim-server/
├── trinim-server.exe
├── server.cfg          <- operator writes this
├── start.bat
├── resources/          <- operator's custom resources
│   └── my_gamemode/
│       └── fxmanifest.lua
└── trinim/             <- from runtime/ above, never edit
    └── system_resources/
```

Double-click `start.bat`, or run manually:

```powershell
.\trinim-server.exe +exec server.cfg
```

The server:

1. Parses `server.cfg` (FXServer DSL — same format).
2. Binds the TCP + UDP endpoints.
3. Reads every `ensure <name>` and `start <name>`, searching first in `trinim/system_resources`
   then in `resources` (recursively, FiveM-style with `[category]/` wrappers).
4. For every resource it finds, reads `fxmanifest.lua` and loads its scripts.
5. Sits on the TCP listener waiting for `trinim-client.exe` sessions.

See `server.cfg.example` for a full annotated template.
