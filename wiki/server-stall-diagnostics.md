# Server stall diagnostics

The optional native monitor in
[`0022-opt-in-stall-diagnostics.patch`](../patches/azerothcore-android/0022-opt-in-stall-diagnostics.patch)
and [`0023-map-phase-stall-diagnostics.patch`](../patches/azerothcore-android/0023-map-phase-stall-diagnostics.patch)
plus [`0024-incoming-group-invite-diagnostics.patch`](../patches/azerothcore-android/0024-incoming-group-invite-diagnostics.patch)
helps diagnose world freezes without root, native debugger attachment, or
relaxing Android profiling protections. It does not fix the underlying stall.

## Enable and reproduce

On your Android phone:

1. Install the updated Bygdok APK containing the diagnostics switch.
2. If the realm is running, tap **Stop** and wait for it to stop.
3. Open the **Mods** tab.
4. At the top, find the **Server diagnostics** card.
5. Turn on **Enable server stall diagnostics**.
6. Wait for the confirmation that diagnostics are enabled. The switch saves
   automatically; there is no separate Save button.
7. Start the realm normally.

No PC, PowerShell, ADB, root access or manual configuration editing is needed.
The switch is disabled while the realm is running or settings are being
loaded/saved. Save failures appear in the app and are logged; the switch
does not show a successful change unless saving succeeds.

Diagnostics are off by default. The app writes
`Bygdok.StallDiagnostics.Enable = 1` to the realm configuration and preserves
it across compatible app updates and realm starts. Existing manually enabled
configuration is reflected by the switch. Installing the APK alone does not
turn diagnostics on.

Keep CPU affinity, bot counts, AI settings and gameplay unchanged during the
initial comparison. Confirm the startup message:

```text
Bygdok stall diagnostics enabled: threshold 5000ms, repeat 10000ms
```

When mobs stop moving, leave the realm running long enough to collect a report.
Open the app's **Console** tab and look for `BYGDOK_STALL` (also written to
`Server.log`). After troubleshooting, stop the realm, return to **Mods →
Server diagnostics**, turn the switch off and start the realm again.

## Custom glyph combat diagnostics

The same switch now enables targeted glyph reports in `Server.log`:
`BYGDOK_GLYPH_LIGHT_CHECK/HANDLER/TARGET/HEAL` and
`BYGDOK_GLYPH_SHIELD_CHECK/AMOUNT` (each suffix uses the full prefix).
These sample at most one proc per second per glyph aura, with related result
lines for that sample. Light records proc eligibility, target exclusion
counts and actual healing results; Protector records the incoming proc
damage, previous shield, 50% addition, cap, requested and actual shield.
`present=false` means the shield was absent after the cast. These are combat
diagnostics, not freeze markers, and can be captured during a short test
without waiting five seconds for a stall. See
[custom glyphs](custom-glyphs.md#targeted-runtime-diagnostics) for details.

## What stall reports mean

Each thread keeps nested in-progress markers, including:

- Map ID and instance ID for map updates, map preloads, and LFG updates.
- Map phases: collision, sessions, events, respawns, player updates, nearby
  cells, non-player objects, object-update sending, scheduled scripts, movement,
  delayed visibility, weather, corpse expiry and script hooks.
- Individual session/player and non-player object updates, with name, GUID,
  entry, map/instance and position.
- PlayerBots AI work before the action engine, including activity checks,
  reactions, transport checks, group-master updates and outgoing packet handling.
- PlayerBots engine work, action evaluation and execution, with bot name,
  GUID, position, map/instance, and alive status where recorded.
- Core path generation, with source GUID and start/destination coordinates.
- Guild Mate update/reconciliation and per-bot maintenance.

A separate thread checks once per second and reports operations lasting at
least **five seconds**, repeating no more than once every **ten seconds**.
It reports while work is still executing; it does not depend on that work
returning. Normal completed actions are not logged. Nested markers are capped
at 12; expired worker registrations are removed. Markers contain copied values,
not pointers that the monitor dereferences into the game world.

An illustrative report is:

```text
BYGDOK_STALL thread=... elapsed_ms=... -> map-update map=1 instance=0 -> bot-engine bot=... -> bot-action-evaluation find corpse -> pathfinding guid=... from=... to=...
```

This is **not a native stack trace**. It identifies instrumented operations
still in progress, not the exact instruction, successful resurrection, or
definitive root cause. If the report stops at `map-update`, the stall lies
outside the deeper markers currently instrumented. A slow outer operation
can report an inner action that is merely executing at sample time; repeated
reports and controlled comparisons are needed.

### Bot phase timing

Reports retain `elapsed_ms` for the outer operation and add `phase_ms` to
**each** nested marker. Compare the bot and deepest phase durations with the
outer map duration to distinguish one expensive call from accumulated slow
updates. On Linux/Android, `tid` is the OS thread ID, allowing a report to be
matched to thread CPU usage; elsewhere it is zero.

Additional markers cover chat replies/commands (with pending counts), profiler
start/finish, logout, master packet processing, next-action preparation,
activity checks and post-engine cleanup. LFG acceptance has separate refresh,
strategy-reset and AI-reset markers. `BYGDOK_LFG_RESPONSE` records one actual
response per proposal with the bot, proposal ID, acceptance and combat/death
flags; ignored duplicate notifications do not emit this line.

`BYGDOK_BOT_TIMING` aggregates **completed AI updates, not distinct bots** per
worker over approximately 60-second windows. It is emitted only when at least
one completed update took **100 ms or longer**. Fields include completed/slow
counts, total bot time, maximum bot time and its bot identity, and the longest
completed nested phase. The phase maximum is independent of the slowest bot,
excludes the generic `bot-ai-internal` wrapper, and includes enclosing phases,
so nested durations must not be added together. An unfinished update does not
enter these totals until it returns; use `BYGDOK_STALL` for in-progress work.
No summary is emitted for an all-fast window. Timing is wall-clock time, not
CPU time, and includes waits and diagnostic overhead.

### Chat backlog investigation

With the same switch enabled, `BYGDOK_CHAT_QUEUE` records at most one summary
per bot per 60 seconds when that bot reaches chat processing. It records:

- Pending replies; parsed incoming messages; newly queued replies; dispatched
  replies removed from the list; entries scanned; and visits to entries whose
  scheduled time has not arrived. Visits can count the same entry repeatedly.
- Received/queued counts for say, party, yell, whisper, guild and named channels.
  Received counts include self/World messages later ignored by the existing
  filters, but exclude addon, unsupported and malformed packets.
- Counts of queued replies from random-bot accounts, other registered bot AIs,
  and senders without a registered AI. These are diagnostic classifications:
  **unregistered does not prove human**, and registered AI can include self-bots.
- Four bounded samples of accepted messages: the first two and latest two in
  the window, with sender GUID/name/account, random-account classification,
  registered-AI status, chat type/channel, message byte length, fingerprint and
  scheduled time relative to the report. Samples are not frequency rankings.

Message contents are **not logged**. A non-cryptographic `text_hash` allows
repeated identical texts to be correlated; a matching hash is not absolute
proof of identical content. Sender and channel labels are limited to 64 bytes,
with control characters and delimiters replaced. Identity checks use a locked
registry of copied player GUIDs maintained for AI lifetimes, not cross-map
access to live players.

Compare `queued` against `dispatched` and the next `pending` value to determine
whether incoming work outpaces processing. `latest_due_in_s` is the latest
scheduled time **among newly queued messages in that window**, not the oldest
remaining message. Negative sample times mean their scheduled time has passed.
`dispatched` means the reply handler returned and the entry was removed; it
does **not** mean a chat message was sent (the handler can suppress a reply).
Counters from an unfinished processing pass are added only when it returns.

In-progress markers now include `bot-chat-reply-dispatch` with sender, type,
channel, fingerprint and overdue seconds. Ordinary reply generation and
sending have separate `bot-chat-reply-generate` / `bot-chat-reply-send` markers.
These distinguish list scanning from expensive reply generation or delivery.
The instrumentation itself does not change reply filtering or queue limits.

The bot-speaker classification fix applies the existing bot cooldown and
bot-specific reply filters to registered AI speakers as well as random-bot
accounts. The copied-GUID registry is maintained even with diagnostics off,
so the fix does not depend on logging being enabled. Diagnostic
`random_account` fields still describe actual account-list membership, not the
expanded behavioural classification. Human speakers without bot AI retain
their existing handling; AI-controlled self-bots use bot handling. No queue
caps or new cooldown values are introduced. This fixes an account-based
classification gap; whether it resolves the captured slowdown or explains
its concentration in Ashenvale requires a new gameplay capture.

The monitor is started with map-update workers. It is not active if map-worker
activation is bypassed (for example, a configuration with no map-update
threads). Disabled diagnostics start no monitor thread, collect no marker
strings, and emit no reports. Enabled tracing adds synchronization and string
formatting overhead and should be used temporarily.

## Dungeon-finder matching diagnostics

The same diagnostics switch enables
[`0025-lfg-queue-diagnostics.patch`](../patches/azerothcore-android/0025-lfg-queue-diagnostics.patch)
and module-side traces. No bot counts, queue rules or role assignments change.

- `BYGDOK_LFG_ONLINE_BOT` snapshots bots owned by the random-bot manager,
  including level, class, faction, queue state, LFG strategy and gameplay
  blockers. It runs from the existing world-thread queue-demand check, no
  more than once per minute, and caps output at 256 bots with an omission line.
- `BYGDOK_LFG_DEMAND` / `DEMAND_RANGE` show the queued players' selected dungeon
  IDs and the raw server DBC minimum/maximum levels. These are not necessarily
  the effective bot brackets: with Dungeon Finder Expansion enabled, normal
  random categories use the [progression-aligned ranges](lfg-expansion.md)
  instead. For example, Classic still logs DBC 15-58 but admits bots at 59-60.
- `BYGDOK_LFG_BOT_EVALUATION` records the first action-eligibility result per
  bot per minute. It does not prove the action engine evaluated every online
  bot; compare the online snapshot to these records.
- `BYGDOK_LFG_BOT_JOIN` distinguishes no eligible dungeon demand (with level/
  expansion rejection counts) from a join packet queued for core processing.
- `BYGDOK_LFG_JOIN` records requests, rejected result codes, script vetoes,
  rolecheck and accepted solo joins, with level/class, role mask and dungeon
  IDs. Rejections can include up to 64 dungeon lock status records.
  `BYGDOK_LFG_QUEUE_ADD` confirms actual queue insertion, including groups
  that completed rolecheck.
- Once per minute per queue, `QUEUE_ENTRY` lists actual member GUIDs and role
  masks, wait time, state and expanded compatible dungeon IDs. Output is
  capped at 256 entries and dungeon lists at 128 IDs, with truncation markers.
  Join traces supply names/levels; snapshots never dereference live players
  on the queue worker.
- `BYGDOK_LFG_DUNGEON_POOL` counts members who can tank/heal/DPS for each
  actual dungeon from entries currently in the queued state (up to 128 dungeon
  rows). Retained proposal entries do not contribute to these counts.
  A multi-role member contributes
  to several role counts but still fills **one slot**. Counts alone do not
  prove a valid five-person combination; group constraints also apply.
- `BYGDOK_LFG_MATCH_RESULT` counts actual compatibility outcomes in the
  preceding window, including incompatible roles, no common dungeon,
  partial groups and proposal script vetoes, with one example combination
  per reason. These are queue-wide checks, not exclusively the human's queue.
  Repeated attempts may count the same combination.
- `BYGDOK_LFG_EXPANSION_VETO` identifies the expansion module's veto,
  at most once per minute; core matching counts capture total script vetoes.

Role mask bits are leader=1, tank=2, healer=4, DPS=8. Selecting all three
gameplay roles yields 14 (or 15 with leader), not three occupied slots.
Numeric join/lock results follow the pinned core's LFG enums.

## Guild Mate investigation

The bot LFG response fix answers each proposal only once across AI/strategy
resets. Terminal proposal notifications and updates showing the bot already
answered do not cause another response or refresh. Combat/death declines remain
unchanged. This corrects a proposal feedback mechanism; it does not establish
that mechanism as the cause of the captured world stalls.

For the Guild Mate reproduction on Android:

1. Stop the realm and enable **Server stall diagnostics** in **Mods**.
2. Enable Guild Mate, leaving CPU affinity and other bot settings unchanged.
3. Start the realm, log in and `/invite Bygdok` as soon as that character is online.
4. Note whether the invitation is accepted. Leave the realm running until the
   slowdown occurs and collect the **Console** / `Server.log` output before
   restarting; startup replaces the previous server log.
5. After the capture, stop the realm and disable Guild Mate again while the
   cause is investigated.

With the same diagnostics switch enabled, `BYGDOK_INVITE` records the rare
invitation events immediately, without waiting five seconds:

```text
BYGDOK_INVITE stage=received account=... bytes=...
BYGDOK_INVITE stage=session-processing account=... policy=... status=...
BYGDOK_INVITE stage=handler-start account=... target=
BYGDOK_INVITE stage=request account=... target=Bygdok
BYGDOK_INVITE stage=target-lookup account=... target=Bygdok found=true
BYGDOK_INVITE stage=send-start account=... target=Bygdok
BYGDOK_INVITE stage=delivery player=Bygdok guid=... ai=true in_world=true
BYGDOK_INVITE stage=queued bot=Bygdok guid=... teleporting=false delay_ms=...
BYGDOK_INVITE stage=dispatch bot=Bygdok guid=...
BYGDOK_INVITE stage=event-injected
BYGDOK_INVITE stage=action-start bot=Bygdok guid=...
BYGDOK_INVITE stage=core-accept-start bot=Bygdok guid=...
BYGDOK_INVITE stage=accepted bot=Bygdok guid=...
BYGDOK_INVITE stage=action-complete bot=Bygdok guid=...
```

Incoming tracing starts when `CMSG_GROUP_INVITE` enters the session queue.
That socket-thread marker records only the account and packet size, not mutable
player state or packet contents. Session processing records the anti-flood
policy and opcode status. Handler tracing records the requested target and
each early exit before delivery:

- `invalid-name`, `target-not-found`, `self-invite`.
- `packet-script-veto` (before handler entry) or `group-invite-script-veto`.
- `trial-restricted`, `spectator-restricted`, `gm-group-restricted`,
  `target-invites-disabled`, `wrong-faction`, `different-instance`,
  `target-ignores-inviter`, `inviter-level-restricted`,
  `battlefield-group-restricted`.
- `target-already-grouped`, `target-pending-invite`, `inviter-not-leader`,
  `group-full`.
- `add-leader-invite-failed`, `new-group-add-invite-failed`,
  `existing-group-add-invite-failed`.

A successful request logs `send-start`, `send-complete` and `request-complete`.
The bot's response runs later, so its action lines need not immediately follow
the request. A target already grouped can receive an informational invitation
packet despite the rejected request. A pending invitation can reject a repeat
request without sending another packet.

No `received` marker means this build has not observed a group-invite opcode
entering the session queue. `received` without handler entry directs attention
to session processing; `handler-start` without `request` can indicate a malformed
packet. Do not infer an AI acceptance failure from missing delivery lines alone.

Delivery with `ai=false` identifies missing AI registration at delivery time.
`dropped`, `event-failed`, `no-pending-invite`, `inviter-not-found`,
`security-denied` and `core-accept-failed` give explicit failure stages.
A queued invitation without dispatch points to AI processing not reaching its
packet queue; an injected event without an action points further downstream.
Event-injection lines have no bot identity; correlate with the preceding
dispatch and avoid simultaneous invitation tests. These lines trace existing
behavior; they do not force acceptance or change permissions, strategies,
teleports or AI scheduling. They appear in the Console and `Server.log` and
are off with the diagnostics switch.

Recent Guild Mate changes initialize bots after the owning RandomPlayerbotMgr
has completed login and reconcile autonomous behavior for those registered
bots. They also protect existing gear during periodic maintenance. These
changes can affect how much autonomous activity occurs; they are not evidence
that Guild Mate caused a freeze. The diagnostic markers allow maintenance and
downstream bot actions to be distinguished where they execute on the same
thread.

Repeated `revives at body` messages are attempts, not proof of successful
resurrection. That action logs before the core accepts corpse reclaim. Track
actual death/release/recovery and position separately.

## Verification

Run under WSL with a C++17 compiler:

```text
python3 -m unittest scripts.tests.test_lfg_queue_diagnostics scripts.tests.test_chat_diagnostics scripts.tests.test_stall_diagnostics scripts.tests.test_lfg_proposal_response -v
```

The executable test covers disabled mode, nested live reports before work
returns, cleanup on exceptions, normal completed work, repeated start/stop,
reporting suppression, and executable invitation-outcome checks (including
disabled logging and unchanged acceptance side effects). A patch regression
check covers incoming failure-stage markers and verifies that no existing
invitation code is removed. The full Android build checks integration with
the pinned core and local modules. Actual freeze reproduction and diagnosis
remain separate from build/test verification.

The chat test compiles the production tracker and queue-processing loop. It
checks channel counters, copied AI identity lifetimes, concurrent diagnostic
updates, a 60-second logging boundary, fixed-size samples, omission of message
contents, and identical due/future reply handling with diagnostics on and off.

The queue tests compile the actual eligibility function and snapshot block,
check rate suppression and bounded ID lists, verify multi-role pool counts
exclude entries in proposal state, and ensure instrumented matching returns
preserve the original compatibility result codes.

Set the developer environment variable `BYGDOK_CORE_DIR` to the patched
AzerothCore source directory to also compile and execute its actual invitation
handler against test doubles. This covers 22 success/rejection scenarios and
compares client results, deliveries and group operations with tracing both
enabled and disabled; it skips when the source directory is not supplied.
