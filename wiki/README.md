# Bygdok Eternal wiki

This directory records project-specific architecture, decisions, workflows,
and verification context for contributors and coding agents. Start here,
then read the relevant topic before changing it. Code and configuration remain
the source of truth; update the affected page and this index when behavior,
file locations, or verification status changes. Distinguish implemented,
tested, user-observed, and proposed behavior.

## Topics

- [Server stall diagnostics](server-stall-diagnostics.md): opt-in live
  map/bot/pathfinding markers for investigating world freezes without root.
- [Custom glyphs](custom-glyphs.md): Battle Healer and Divine Protector,
  progression, migrations, adding new glyphs, shared MPQ safety, and testing.
- [Dungeon Finder Expansion](lfg-expansion.md): progression-aware queues,
  random-bot limits, configuration, integration and validation.
- [Bygdok Enchanting](enchanting.md): work-in-progress catalogue, progression
  classification, and disenchanting persistence investigation.
- [Realm-wide progression](realm-progression.md): configuration, character
  synchronization, migration precautions, overview era mapping, and the
  progression-scaled Judgement spell-identity fix.
- [Single-Button Assistant work overview](single-button-assistant-overview.md):
  architecture, history, behavior, validation, and proposed future work.

The root [project README](../README.md) covers the project, build, and setup.
Module READMEs describe module-specific usage; `docs/` contains additional
technical documentation. The wiki is not automatically comprehensive: search
those locations and the implementation when a topic is not listed here.

## Local build scopes

The [build guide](../README.md#get-a-build) covers prerequisites and outputs.
`npm run build` builds the native server and Ollama runtimes and the APK;
`npm run build:server` builds the server runtime and stages its MariaDB
provider without building Ollama or the APK; `npm run build:apk` packages
existing runtimes without rebuilding them. To deploy server-only changes,
follow the server build with an APK build and `npm run deploy`.

## Android dashboard layout

After setup, the dashboard uses three persistent sections: a leather top bar,
a parchment content area, and a leather navigation bar. Their supplied artwork
is in `android/app/src/main/res/drawable-nodpi/`. Home shows the configured
realm era and its available tier image with a decorative overlay frame in a 480-physical-pixel-high
container, four horizontal
component status indicators, and server controls; the navigation bar
provides Home, Console, Mods and Config. Config is a menu opening Accounts,
Network and Backups pages (Back returns to the menu); its Server and AI rows
currently open Mods. The non-Home
screens use dark content panels for readability, and the header settings
button opens Config. The content area resizes between the bars; Home scrolls
when its contents do not fit. The Home server-control button uses green
artwork to start, red to stop, and disabled artwork while the realm or account
management is busy. The artwork keeps its original aspect ratio as it scales
to the available width. The tier frame and server-control artwork cast
layered dark, burnt-brown contact and offset shadows from their PNG alpha
silhouettes rather than from rectangular elevation.
The Console tab shows world-server status, a colour-coded log with Pause,
Clear and Copy actions, and a command box.

The app hides Android's status and navigation bars in immersive mode. A swipe
from a screen edge temporarily reveals the system bars. Content still avoids
display cutouts and the on-screen keyboard.
