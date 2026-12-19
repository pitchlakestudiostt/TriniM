# trinim-client

Native driver the launcher spawns for each Join. Most users never run this directly; it sits next to the launcher and gets invoked as a child process.

## Standalone usage (debugging only)

```powershell
# Probe a server without going through a game
.\trinim-client.exe --adapter larp --transport tcp 203.0.113.10:30120

# Attach to an existing game PID and open the TriniHook pipe
.\trinim-client.exe --adapter larp --transport tcp --larp-pid 12345 203.0.113.10:30120
```

Writes a JSON event stream on stdout:

- `adapter`      - startup record
- `connected`    - TCP handshake done
- `welcome`      - server welcome received
- `hook.attaching` / `hook.attached` / `hook` - pipe status to TriniHook
- `session.authenticated` - authenticated server session
- `stopped`      - clean exit

Pass `--help` for the full flag surface.
