# trinim-directory

Central discovery service. Game servers announce themselves here; launchers browse the list. One binary, in-memory, 90 s entry TTL.

## Run

```powershell
.\trinim-directory.exe
# listening on 0.0.0.0:30200

# override port
$env:TRINIM_DIRECTORY_BIND = "0.0.0.0:443"
.\trinim-directory.exe
```

## Endpoints

- `GET /v1/healthz` - liveness
- `POST /v1/announce` - game server self-registration (JSON body)
- `GET /v1/servers` - public catalog
- `GET /v1/servers/:id` - single entry
- `DELETE /v1/servers/:id` with `X-Secret` header - operator removes their own entry

## Security

HTTP only. Put nginx / Caddy / Cloudflare in front for public use. See `services/trinim-directory/README.md` in the source repo for full details.
