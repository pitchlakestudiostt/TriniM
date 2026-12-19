# Security policy

TriniM is a multiplayer platform that runs server-side Lua resources, embeds a WebView2
UI, loads a DLL into a user-owned game process, and opens network sockets. All four are
attack surfaces.

## Reporting

If you find a vulnerability, **do not** file a public issue.

Open a private security advisory on this repository:
<https://github.com/pitchlakestudiostt/TriniM/security/advisories/new>

Please include:

- The affected component (`trinim-server`, `trinim-client`, `trinim-launcher`, `TriniHook`,
  or a shipped resource).
- The version or commit SHA you tested against.
- A minimal reproduction, preferably as a script or sample resource.
- The impact in one sentence (e.g. "unauthenticated RCE on the server").

We try to acknowledge within 72 hours. Fixes land in the first patch release after a
full remediation path is ready.

## Scope

In scope:

- Any auth bypass, RCE, local privilege escalation, or persistent state corruption
  reachable over the wire.
- Any way to read or mutate another resource's state without declaring the right grant.
- Any way for a client to crash or lock up the server from a single Join.
- Any way for a server resource to escape Lua sandbox restrictions we document.

Out of scope:

- Issues that require the user to run a hostile `trinim-server.exe` on their own machine.
- Issues in your own game copy (TriniM never ships or verifies game files).
- Issues in upstream dependencies that have a current CVE and a filed upstream fix.

## Handling user-supplied data

A few invariants we enforce — please help us keep them true:

- Secrets (login tokens, TLS keys) are never passed on `argv`. `trinim-client` takes
  credentials on `--login-stdin` only.
- The launcher never runs `.ps1`, `.cmd`, or `.exe` files from inside a mods archive —
  only the files the user has explicitly picked folders for.
- Resources declare permissions in `resource.toml`; the server refuses grants the
  resource didn't declare.
- Host files are SHA-256 verified against `hosts/host-files/*.json` before use.
