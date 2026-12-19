# TriniM dedicated server

Double-click `start.bat`, or from PowerShell:

```powershell
.\trinim-server.exe +exec server.cfg
```

On first start, `start.bat` copies `server.cfg.example` to `server.cfg` if you don't have one. Edit `server.cfg` for your hostname, port, max players, and which resources to `ensure`. See `HOSTING.md` for VPS-specific instructions (firewall, NSSM service, directory registration).

The server loads 21 component DLLs from this folder according to `components.json`. Keep them all together.
