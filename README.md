# MQMyPaths

Waypoint navigation plugin for MacroQuest. Record named, per-zone paths and travel them
with MQ2Nav using several modes (single, normal, loop, reverse, ping-pong). This is the
native C++ successor to the Lua `MyPaths` MyUI module (currently `v0.1`).

## Features

- **Per-zone paths** — record waypoints by location snapshot, then edit delays, commands,
  door flags, position, and order.
- **Navigation modes** — normal, loop, reverse, reverse-loop, ping-pong, and start-at-closest.
- **Path chaining** — run multiple paths in sequence with automatic cross-zone hand-off
  ("waiting to zone"); save and load chains by name, and optionally loop the whole chain.
- **Interrupts / auto-pause** — get out of the way for combat, xtarget, casting, crowd
  control, looting, group/raid HP-mana-distance watches, and more, then resume automatically.
- **SQLite persistence** — paths, chains, and per-character settings stored in a database
  (no INI files).
- **Lua-MyPaths migration** — existing Lua `MyPaths` paths and chains are imported
  automatically on first run.
- **ImGui UI** — tabbed window plus an optional live status overlay.
- **MQMyChat routing** — `[MyPaths]` output is sent to a dedicated MQMyChat channel when
  that plugin is loaded, with a fallback to the EQ console.

## Requirements

- **MQ2Nav** must be loaded to navigate. MQMyPaths will still load and let you record/edit
  paths without it, but `/mypaths go` warns and does nothing until MQ2Nav (and a zone nav
  mesh) is available.

## Getting Started

```txt
/plugin MQMyPaths
/mypaths show
```

On first run the plugin creates `<MQ config>\MQMyPaths\MyPaths.db`. If an existing Lua
`MyPaths` database is found at `<MQ config>\MyUI\MyPaths\MyPaths.db`, it is copied in and
migrated automatically: the old packed `"Y,X,Z"` location string is split into separate
`loc_y` / `loc_x` / `loc_z` columns. Saved chains from `<MQ config>\MyUI\MyPaths\MyPaths_Chains.lua`
are imported into `Chains_Table` at the same time. The original Lua files are left untouched.
(This import only runs when the plugin's own db doesn't yet exist — to re-import, delete
`<MQ config>\MQMyPaths\MyPaths.db` and reload.)

## Commands

```txt
/mypaths show                       Toggle the main window
/mypaths go [mode] [path]           Start navigating a path
                                    mode: start | loop | rloop | reverse |
                                          pingpong | closest | rclosest
                                    path: optional; uses the selected path if omitted
/mypaths stop                       Stop navigation
/mypaths pause                      Pause at the current position
/mypaths resume [next|back]         Resume (optionally stepping to the next/previous WP)
/mypaths list [zone|zones]          List paths (current zone, a named zone, or all zones)
/mypaths gpause <seconds>           Set the global per-waypoint pause
/mypaths dointerrupts on|off        Master interrupt toggle
/mypaths combat on|off              Toggle stop-for-combat
/mypaths xtarg on|off               Toggle stop-for-xtarget
/mypaths chainadd <type> [zone] <path>  Add a path to the chain (type: normal|loop|reverse|pingpong)
/mypaths chainstart                 Start the current chain
/mypaths chainclear | chainloop     Clear chain / toggle whole-chain looping
/mypaths chainsave <name>           Save the current chain
/mypaths chainload <name>           Load a saved chain
/mypaths reload                     Reload paths from the database
/mypaths debug                      Print the current nav status
/mypaths help                       Show command help
```

The window is organized into tabs, with a live status line above them:

- **Path** — select/create/delete/clear/copy paths, the nav controls (mode, start-at-closest,
  Start/Stop/Pause/Resume/Back/Next), and the **Chain** builder.
- **Waypoints** — Auto Record / Record Now, the record/stop/pause settings, and the waypoint
  table (columns are resizable, reorderable, and hideable via the header right-click menu).
  Edit each waypoint's delay, command, and door-forward/reverse flags, update it to your
  current location, reorder, or delete it.
- **Settings** — window scale/lock/auto-size and the status-window toggle.
- **Interrupts** — all interrupt toggles and group/raid watch settings.

A separate **status window** (toggle in Settings) shows zone, path, location, nav type,
reverse, current waypoint, chain progress, elapsed time, and the color-coded status.

## Chaining

Build a chain of paths that run in sequence. Add the selected path to the chain (Path tab or
`/mypaths chainadd`), set each entry's type (Normal/Loop/Reverse/PingPong), and Start Chain.
When a Normal/Reverse entry finishes, the chain advances to the next; Loop/PingPong entries
patrol until you zone. If the next entry is in another zone, the chain waits ("waiting to
zone") and resumes automatically once you arrive. Enable **Loop Chain** to repeat the whole
sequence. Chains can be saved/loaded by name (stored in `Chains_Table`).

## Interrupts

While navigating, MyPaths pauses (issues `/nav stop`) when a danger/notable condition is
active, lets your combat assist handle it, then resumes after the condition clears plus a
delay (`Resume Delay`, default 1s; `Invis Delay` for invis). It does **not** fight — it just
gets out of the way. Combat is detected by **engaged status** (`${Me.CombatState} == COMBAT`),
so casters who don't melee still pause. Conditions (each individually toggleable in the
**Interrupts** section): combat, xtarget, casting, mez/root/fear/charm, sitting, looting, GM
present, lost invis / double-invis, plus group/raid watch (HP/mana/in-zone), group/raid
distance, and party/raid corpse nearby. Master toggle: `/mypaths dointerrupts off`.

## Output routing

All `[MyPaths]` output is sent to the **MyPaths** channel in MQMyChat when that plugin is
loaded (the channel is auto-created), and falls back to the normal EQ console otherwise.
Routing uses MQMyChat's exported plugin interface (`mqmychat::ChatAPI` from the vendored
`MyChatAPI.h`, obtained via `GetChatAPI()`) rather than the `${MyChat.Send[...]}` TLO, so
bracketed text and embedded color codes pass through unmodified.

## Storage

- **Paths** — SQLite `Paths_Table`: `zone_name, path_name, step_number, step_cmd,
  step_door, step_door_rev, loc_y, loc_x, loc_z, step_delay`.
- **Settings** — SQLite `Settings_Table` keyed by `(server, character, name, type, value)`
  with types `bool | int | float | string`. All per-character settings (including window
  scale/lock and visibility) live here; there are no INI files. Defaults are seeded on
  first run per character.

## Notes

- MQ2Nav integration uses the exported `nav::NavAPI` interface (vendored header
  `Nav_PluginAPI.h`, from brainiac/MQ2Nav). Movement is issued as
  `locyxz <y> <x> <z> dist=<StopDistance> log=off` (space-separated coordinates, as
  MQ2Nav's parser tokenizes each on whitespace).
- Deferred to later phases: theme picker, base64 import/export, and a TLO.
