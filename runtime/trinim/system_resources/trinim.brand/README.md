# trinim.brand

Simple server resource — displays the TriniM logo at the top centre of every connected
player's screen.

- `ui_page html/index.html` — the NUI overlay, transparent, non-clickable.
- `cl_brand.lua` — fades in 2 s after client ready; pulses on `session.character_activated`.
- `/brand`, `/brand show`, `/brand hide`, `/brand pulse` commands are available for dev.

Add `ensure trinim.brand` to `server.cfg` and it starts on every join. Swap
`html/logo.png` later to re-brand.
