# Bug-09 – New Appearance Label Triggered When Appearance Is Already Collected CLOSED

## Description

The **"New Appearance"** tooltip label is incorrectly displayed on items whose appearances have already been added to the player's transmog collection.

The label appears to be determined by whether the player has previously equipped the item, rather than whether its appearance exists in the player's collection.

## Steps to Reproduce

1. Loot an item with an appearance that has not previously been collected.
2. Observe the chat notification confirming that the appearance has been added to the collection.
3. Open the inventory and mouse over the newly looted item.
4. Observe that the tooltip displays **"New Appearance"**, despite the appearance already being collected.
5. Equip the item.
6. Unequip the item and mouse over it again.
7. Observe that the **"New Appearance"** label is no longer displayed.

## Expected Behaviour

The **"New Appearance"** label should reflect the item's appearance collection status, not its equipment history.

- If the appearance is **not collected**, display "New Appearance".
- If the appearance **is collected**, do not display "New Appearance".
- Equipping or unequipping an item should not independently determine whether the label is displayed.

The tooltip should update to reflect the collection status as soon as the appearance is successfully added.

## Actual Behaviour

When looting a **Wooden Maul**, the chat log confirms:

> [Wooden Maul] This item's appearance has been added to your collection.

However, the item tooltip continues to display **"New Appearance"**.

After equipping and unequipping the Wooden Maul, the label disappears.

The installed `transmogTip` addon uses its own saved item list, which is updated on equipment changes independently of the server collection.

## Investigation Findings

### Confirmed root cause

The label is implemented by the separate **transmogTip** addon installed at `C:\World of Warcraft\Interface\AddOns\transmogTip`, not by the Transmog addon bundled in this repository. The earlier conclusion that the label implementation was unavailable, and the claim that a tooltip repaint was the confirmed cause, were incorrect.

In the installed `transmogTip\core.lua`:

1. `addLine` (line 4) adds the literal **"New Appearance"** label.
2. `attachItemTooltip` (lines 14-24) suppresses the label if the item's ID is in `TransmogTipList`; otherwise, it displays the label for equippable items except certain equipment locations.
3. `PLAYER_EQUIPMENT_CHANGED` (lines 31-47) inserts the currently equipped item's ID into that list. Thus equipping the item changes the data the tooltip checks; a repaint alone is not the reason the label disappears.
4. The only other insertion path is a `CHAT_MSG_SYSTEM` filter for `TRANSMOG_SYNC:<itemID>` (lines 52-60). The normal human-readable collection notification does not match that token. The current module sources contain no sender for `TRANSMOG_SYNC`.

The addon's `transmogTip.toc` declares `TransmogTipList` as an account-level client `SavedVariables` table. It is not the server's account collection. An item can therefore be present in the server collection yet absent from the addon's local list. The code directly explains the reported loot/equip sequence; it has not been reproduced in-game during this investigation.

### Server collection and protocol

- [`TransmogPlayerScript.cpp`](../../modules/mod-transmog-plus/src/TransmogPlayerScript.cpp) calls `CollectAppearance` on `OnPlayerStoreNewItem`, `OnPlayerEquip`, and quest completion. For eligible armor or weapons, it inserts the item template ID into the account cache, submits an `INSERT IGNORE` into `mod_transmog_plus_appearances`, then sends the human-readable notification if requested.
- [`TransmogCollection.cpp`](../../modules/mod-transmog-plus/src/TransmogCollection.cpp) inserts into the in-memory set under a lock and returns whether the item was new. Therefore, equipping an item already collected through loot normally leaves the server collection unchanged. The notification follows the cache insertion and database execution request; it does not itself verify database persistence.
- The server keys collection membership by **item template ID**, not by a shared visual/display ID. The tooltip also checks item IDs. Two different items sharing a model are not automatically treated as one collected appearance by this code.
- The bundled Transmog addon's `NewTransmog:itemID` listener in [`event_handlers.lua`](../../modules/mod-transmog-plus/addon/Transmog/core/event_handlers.lua) is a different mechanism from transmogTip's `TRANSMOG_SYNC:<itemID>` system-message filter. The current server code sends neither notification on collection. The existing `AvailableTransmogs` response is filtered for a particular equipped slot and compatibility, so it is not a complete account collection snapshot.
- At login the module loads the server collection and may migrate quest rewards, but it does not synchronize that full collection to transmogTip. A per-item live update alone would not correct existing server collections, a fresh client installation, or changes made by another character/client.

### Related findings

- The installed `MogIt\Core\Core.lua` `mog:HasItem` function also reads `TransmogTipList`. Changing the list's format or removing it could affect MogIt.
- The equipment event adds IDs regardless of whether the server actually collected them. This can hide the label for an item absent from the authoritative collection.
- `transmogTip` checks `IsEquippableItem` and excludes certain inventory types, while server collection eligibility is based on armor/weapon class and `TransmogRules_CanNeverTransmog`. These rules are not identical and should be considered when defining which items get labels.
- [`lifecycle.lua`](../../modules/mod-transmog-plus/addon/Transmog/ui/lifecycle.lua) says appearances unlock after equipping, although the module also collects eligible items when stored.
- The installed addon also adds the label to spell links via `SetItemRef`, independently of collection membership. This is separate from the reported item-tooltip path.

## Investigation Status

- Source inspection identified the label producer and the specific equipment-history mechanism. No gameplay reproduction or database verification was performed.
- `transmogTip` was found in the local client installation, outside the repository.

## Implementation

The replacement [`BygdokTransmogTips`](../../client-addons/BygdokTransmogTips/README.md)
queries the Transmog Plus server for the hovered item ID rather than maintaining
an equipment-history collection. The server answers from its account collection
cache and uses the same item eligibility rules as collection acquisition. A new
collection updates an open tooltip; open tooltips are also rechecked periodically
for changes made by another client. No full client-side collection snapshot or
saved-variable migration is required.

The new addon and updated server module must both be installed. Disable the old
`transmogTip` addon to avoid its conflicting label. The old addon's
`TransmogTipList` integration with MogIt is not supplied by the replacement.
Automated protocol and tooltip tests cover the behavior; in-game verification
remains outstanding.

## Proposed Fix

1. Synchronize the authoritative account-wide item-ID collection to transmogTip, including an initial/reconciled snapshot and updates when eligible items or quest rewards are collected. Consider reconnects, previously collected items, and changes by other characters or clients.
2. Base the label on synchronized collection membership rather than locally inferred equipment history. Preserve or deliberately migrate the `TransmogTipList` interface used by MogIt.
3. Refresh an already open tooltip if needed, and avoid treating slot-filtered `AvailableTransmogs` as the complete collection.
4. Verify that collection acquisition and both addons' existing behaviour remain intact. The actual client addon must be included in the fix or deployed separately; it is not in this repository.

## Acceptance Criteria

- [ ] Newly collected appearances are correctly recognised by the tooltip.
- [ ] The "New Appearance" label is not displayed when an appearance is already collected.
- [ ] The label is displayed when an appearance has not yet been collected.
- [ ] Equipping or unequipping an item does not incorrectly change its appearance collection status.
- [ ] Tooltip information remains accurate after looting an item without requiring equipment changes.
- [ ] Existing transmog collection functionality remains unaffected.

## Evidence

**Item:** Wooden Maul

**Screenshot 1:** Chat log confirms the Wooden Maul appearance has been added to the collection.

**Screenshot 2:** Wooden Maul tooltip incorrectly displays "New Appearance" immediately after looting.

**Screenshot 3:** Wooden Maul tooltip no longer displays "New Appearance" after equipping and unequipping the item.

## Update: User Acceptance Testing

The user reports that items without a collected appearance have no label before
purchase, even though buying one generates the server's appearance-added
notification. This does not establish whether the new addon is loaded or
whether its status query reaches the updated server.

On inspection, the local WoW installation contains the new addon, and its Lua
file matches the repository version. The local APK built at 11:20 on 3 December
2026 contains neither `libauthserver.so` nor `libworldserver.so`; the staged
server runtime has no `bin` directory. Consequently that APK cannot itself
provide the updated worldserver. The server actually used in the report has not
been identified, and could be a different installation.

The Android packaging task previously accepted an existing but incomplete
server runtime directory. It now fails before replacing staged assets if either
required server executable is missing or empty. The failure was verified with
the current incomplete runtime. A successful server build and subsequent APK
build, followed by in-game validation, are still required.

## Update 2: User Acceptance Testing

Server and apk rebuilt and deployed.

The user reports that startup now stops during the database phase and the
Database console is blank. The following deployment checks were performed:

- The newly built APK contains `libauthserver.so`, `libworldserver.so`,
  MariaDB share assets, and 26 database-library assets. The previous APK's
  missing game-server executables are not the explanation for this APK.
- On the connected Android device, MariaDB, authserver, and worldserver
  successfully print their versions with the app's database-library search
  path and zlib preload. MariaDB also accepts the installed defaults file
  during a help-only configuration check. These checks establish loader
  health, not successful database or realm startup.
- The installed database manifest's required logical libraries are present.
  The existing bootstrap marker and realm database directories remain present;
  the device has approximately 60 GB of free space. No database reset, restore,
  or deletion was performed. Database integrity has not been independently
  verified.
- Startup preparation occurs before launching MariaDB. The service logs
  database-phase messages as `[realm]`, and full-realm startup exceptions as
  `[realm] Startup failed: ...`. The console classifier routes these to
  **World**, not **Database**. Database-only setup exceptions use `[setup]`
  and also route to World. Thus a blank Database console does not establish
  that MariaDB is missing or identify the failing startup operation.
- Startup exceptions are retained only in the app's in-memory console buffer,
  not explicitly emitted with their stack traces to Android logcat. No native
  error log was found in the inspected realm log or database directories.

At this stage the actual startup exception had not been captured. App-specific console
inspection did not yield it, and further UI interaction was stopped when the
app was no longer foreground. The next required evidence is the **World**
console immediately after a failed Start attempt. Do not treat a database
configuration, library, migration, or addon problem as confirmed without that
evidence. No Android source changes had been made for this startup report at
that stage.

## Update 3: Startup diagnostics and console retention

Subsequent bounded native startup diagnostics captured a concrete MariaDB
failure: InnoDB attempted to create temporary files under
`/data/data/com.termux/files/usr/tmp`, which does not exist for the Bygdok app.
MariaDB aborted with "Unable to create temporary file" and "Unknown/unsupported
storage engine: InnoDB". With an explicit app-private temporary directory, the
same installed binary reached "ready for connections" and shut down normally
when the bounded check sent SIGTERM. No database reset or deletion was performed.

An app-private temporary directory is now installed into `my.cnf` and exported
as `TMPDIR` for the shared database process environment, covering normal startup,
bootstrap and SQL-client processes. Its creation and writability are checked.
The initial updated APK was installed in place, preserving app data. App startup
then advanced to module schema import and failed with
`db-module:acore_world exited with code 1`. The specific SQL file/error has not
yet been captured; no SQL migrations or module bootstrap behavior were changed.

The user then explicitly requested that console output be fixed first, with no
further device startup experiments. All subsequent verification was local.

Confirmed console defects and changes:

- Both Start actions cleared the shared in-memory console buffer before
  starting. These automatic clears have been removed. Starting, retrying,
  failing, and resetting component state now preserve output.
- All components previously shared one 500-entry capacity. Busy World or AI
  output could evict another component's diagnostics. Each component now
  retains its own latest 500 entries.
- Clear previously only set a view-local hide marker. Reopening the console
  recreated the view and could reveal previously cleared entries. Clear now
  removes the selected component's shared history without removing other tabs.
- Only the explicit user Stop service action clears all console history, after
  stopping components. Internal failure cleanup and service destruction do not
  clear it. A paused console snapshot is released when the shared history is
  emptied, so stopped output cannot remain displayed solely in that snapshot.
- Database preparation/readiness and errors now use database tags. Database
  setup, bot-account administration and realm-address messages route to Database;
  legacy `[realm] Database phase:` and `[realm] Authserver phase:` messages route
  to their respective components rather than falling through to World.
- Startup failure routing remembers the operation being attempted, instead of
  inferring it from mutable phase state that a process-exit monitor can already
  have changed to FAILED. The failing component remains marked FAILED after
  cleanup; failure no longer becomes an apparently normal default/stopped state.
- Startup exceptions are also emitted to logcat with stack traces. SQL subprocess
  exceptions include their final output and, for file imports, the input path.
- App startup no longer deletes native log files. File tailing begins at each
  file's existing end, avoiding duplicate replay while retaining the files.
- Database startup messages remain visible on the first-run setup screen.

These are verified code-level causes of lost/misrouted history. The exact cause
of the user's brief on-screen flash was not independently established. History
is still bounded to 500 entries per component and in-memory; Android terminating
the entire app process can discard it. The console fixes do not claim to solve
the remaining module-import failure.

Local validation: ConsoleLogTest, RealmConfigInstallerTest and
RealmForegroundServiceSchemaTest passed, and the debug APK compiled successfully.
Regression coverage checks startup/retry/failure retention, per-component clear,
cross-component eviction isolation, phase routing, ordered concurrent writes,
pause snapshots, and temporary-directory configuration. The console-focused
APK has not been installed or started on the device.

## Update 4: Captured ASCII charset import failure

The user's retained console output now identifies the failing statement:
MariaDB reaches "ready for connections", then imports
`mod-bygdok-collectibles/data/sql/db-world/base/bygdok_collectibles_schema.sql`.
At line 8, creation of `mod_bygdok_collectibles_catalogue` fails with
`ERROR 1115 (42000): Unknown character set: 'ascii'`. The affected column is
`path_hash char(64) CHARACTER SET ascii COLLATE ascii_bin`. The MAC-address
warning and passwordless-login warning are not the fatal errors.

Local inspection confirmed that the APK includes both
`assets/mariadb-share/share/mysql/charsets/Index.xml` and `ascii.xml`.
Both XML files define `ascii_bin`. Installation preserves this provider layout
under `realm/mariadb-provider/share/mysql/charsets`. However, neither the
generated database config nor daemon arguments explicitly configured charset
discovery. The bundled executable contains a compiled Termux installation
prefix and `/data/data/com.termux/files/usr/share/mariadb`, not Bygdok's installed
provider location. The available assets and the failure are consistent with a
charset-discovery path mismatch; the previous temporary-directory fix is working
in this supplied log.

The app now writes `character_sets_dir` into the `[mysqld]` section of `my.cnf`,
pointing to the installed provider's absolute charset directory. Like `tmpdir`,
this app-managed path overrides any saved value. Config installation occurs
after provider assets are copied and checks that both `Index.xml` and `ascii.xml`
are present, readable and nonempty, reporting their paths explicitly otherwise.
Normal startup and first-run bootstrap both load this same defaults file.

No SQL, charset/collation semantics, migration markers, or database data were
changed. No device commands, deployment, or server startup were performed for
this fix.

Local validation passed: 29 targeted tests across ConsoleLogTest,
RealmConfigInstallerTest and RealmForegroundServiceSchemaTest, plus a successful
debug APK build. Regression tests cover initial charset-path installation,
replacement of a saved Termux path, repeated installation, preservation of
unrelated settings, and explicit failures for missing/empty charset assets without
replacing saved config. The packaged XML index and ASCII definition were also
parsed and checked for `ascii_bin`.

Deployment requires only the updated APK; no native server rebuild or addon
change is required. Successful schema import and realm startup still require
validation on the user's device; local tests do not establish that gameplay is
working.

## Update 5: Remove unsolicited dashboard database control

The user clarified that Start Server is an all-or-nothing operation: if startup
fails, started components must be shut down automatically. A separate dashboard
"Stop database" button is unwanted and has been removed, not merely hidden
during startup.

Source inspection confirms that `startRealm()` catches startup failures and
calls `stopRealm(resetState = false)` before marking the failed component.
That cleanup stops the AI bridge and Ollama, terminates and waits for the
worldserver, authserver and MariaDB processes, and clears their process handles.
This cleanup behavior is unchanged; the FAILED indicator reports the failure
and does not mean the component is being deliberately left running.

No device commands or deployment were performed for this dashboard change.

## Update 6: New Appearance label flashes during tooltip refresh

The user confirms that collected items now correctly have no label and
uncollected items show "New Appearance", but the uncollected label repeatedly
appears and disappears.

The addon's `OnTooltipSetItem` handler discarded the tooltip's state and
cleared its label on every item-tooltip rebuild, even for the same item.
Without retaining server-confirmed status, the rebuilt tooltip remained blank
until the next status response. Repeated client/addon tooltip rebuilds can
therefore produce the reported flashing. The exact source of the client's
rebuild events has not been traced.

The addon now briefly caches server-confirmed status in memory and immediately
reapplies it to rebuilt tooltips. Rebuilds share pending requests and respect the
existing three-second per-item refresh interval rather than triggering a query
on every rebuild. Periodic refresh does not clear the last confirmed label
while awaiting a response. Acquisition updates immediately replace cached
uncollected status and invalidate pending responses as before. Explicit server
errors and timeouts replace it with "Appearance status unavailable".

Cached status is reused for less than eight seconds (refresh interval plus
request timeout) and invalidated on entering the world. It is not a saved
collection or an equipment-history inference. No server protocol or collection
eligibility behavior changed.

Lua 5.1 regression validation passed, including repeated same-item rebuilds,
rebuilds while refresh replies are pending, multiple periodic uncollected
responses, collected-state rebuilds, timeout-state rebuilds, acquisition races,
expired cached status, different-item transitions and world-transition
invalidation. Gameplay validation of the flashing fix remains pending.

Deployment requires copying the updated `client-addons/BygdokTransmogTips`
folder into the client's AddOns directory and reloading the UI. No server
rebuild, APK rebuild or client patch is required. No device commands or client
installation changes were performed for this fix.

## Update 7: Closed

Can confirm label is now working as expected. bug closed.