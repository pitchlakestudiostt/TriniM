# trinim-directory

Central discovery service for the TriniM network. Game servers POST their status every
30 seconds; launchers GET the public list to browse. In-memory, 90 second entry TTL,
single binary — drop it on any VPS with an open HTTP(S) port and go.

## Run

```powershell
# Dev
cargo run --release
# → listening on 0.0.0.0:30200

# Override port
$env:TRINIM_DIRECTORY_BIND = "0.0.0.0:443"
.\trinim-directory.exe
```

## Endpoints

```
GET  /v1/healthz             → {"ok":true,"service":"trinim-directory","version":"0.1.0"}
POST /v1/announce            → {"ok":true,"id":"...","ttl_seconds":90}
GET  /v1/servers             → {"ok":true,"count":4,"ttl_seconds":90,"servers":[...]}
GET  /v1/servers/<id>        → full entry
DELETE /v1/servers/<id>      → X-Secret header required
```

### Announcement body

```json
{
  "hostname":    "My Server",
  "description": "GTA VI freeroam",
  "host":        "203.0.113.10",
  "port":        30120,
  "mode":        "freeroam",
  "game":        "larp",
  "capacity":    32,
  "players":     4,
  "protocol":    "trinim/0.1",
  "secret":      "any-string-you-pick"
}
```

`secret` ties later updates and deletions to the original operator; store it in the
game server's `server.cfg` and never share.

## Security notes

- **No TLS in this release** — put it behind nginx / Caddy / Cloudflare for public use.
- The directory **does not verify** that a server at the announced host:port actually
  exists. A malicious operator can advertise arbitrary addresses. A future revision will
  probe the TCP endpoint from the directory side before publishing.
- Entries expire after 90 s of no heartbeat. The reaper runs every 30 s.
