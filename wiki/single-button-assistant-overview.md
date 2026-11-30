# Single-Button Assistant: Work Overview

This page records the Single-Button Assistant (SBA) work, current behavior,
verification, and limitations. The data-driven runtime and Android editor are
implemented. All 30 WotLK class/spec combinations have a configured first-pass
starter priority, including the original **Retribution Paladin** rotation.
These are editable suggestions, not complete or optimized class rotations,
and their behavior requires live in-game validation. This is not a complete
Retail rotation system.

## Background and decisions

The goal was a Retail-style single-button assistant for the AzerothCore 3.3.5a
realm, initially targeting Retribution Paladins. Bygdok Eternal runs the realm
on Android; the WoW client is separate. The chosen design therefore combines a
client addon with a server module. The client presents the action, while the
server chooses and attempts to cast the spell. An addon folder or MPQ patch can
deliver the client-side files; the APK alone does not update the WoW client.

The work progressed through these stages:

1. Implemented the initial server module, addon, Android module configuration,
   tests, and build integration.
2. The initial local build used an older core because the assistant branch had
   not yet incorporated the merged AzerothCore upgrade. The assistant work was
   subsequently integrated with the merged main branch, including LLM Chatter
   and full realm backup functionality, and rebuilt. The user had made a full
   realm backup before that integration.
3. Investigated a report that the visible button did nothing with an attackable
   target selected. An in-combat requirement was identified and removed; this
   was a concrete issue, not proof of the only possible cause.
4. Added server-driven recommendations and an action-bar macro integration.
   Smart targeting was initially added, then **removed** at the user's request:
   targeting and auto-attack are now the macro's responsibility.
5. Replaced the rectangular Assist button with a movable, resizable spell icon,
   retained the existing macro action, and added a scoped core patch for silent
   SBA cast errors without making the cast a triggered spell.
6. Replaced the hardcoded priority with a validated schema-v1 JSON evaluator,
   persistent Android-managed rotation files, a graphical editor, and hot
   reload with revision status.

## Architecture

```text
WoW macro (optional targeting and auto-attack)
        |
        v
BygdokAssistant addon  -- addon self-whisper -->  AzerothCore SBA module
        ^                                           |
        |                                           v
        +---------- recommendation / ACK -------- shared rotation evaluator
                                                    |
                                                    v
                                            normal server spell cast
```

- The addon sends requests and displays the server's recommendation. It does
  not calculate the rotation or choose a spell locally.
- The server uses the same evaluator for the preview and an activation. Normal
  core cast validation remains authoritative.
- The floating icon and `/click BygdokAssistantAction` use the same request
  mechanism. The named action remains available to macros and keybindings.
- `Bindings.xml` exposes `CLICK BygdokAssistantAction:LeftButton` in the
  client's keybinding UI; it invokes the same named action as the macro.
- SBA is a player-facing feature. It does not integrate with or control
  PlayerBots.

### Communication and updates

The addon uses the `BygdokSBA` addon-message prefix over a self-whisper. On
entering the world it sends `WATCH`; activation sends `PRESS`, and the server
responds with `ACK`. Acknowledgment indicates that the request was received,
not that a spell was successfully cast. The server sends `SPELL:<id>`,
`CASTTARGET:<type>`, and `TARGET:<name>` state to subscribed clients, including
empty states. The addon uses the recommendation target type to check range
against the player, pet, or current target as appropriate.

The server evaluates watched players every 250 ms and after activation. It
only sends a recommendation or target update when the corresponding value
changes, apart from the initial subscription update. Presses are limited to
one per 250 ms per player. Per-player subscription state is cleared on logout.

### Targeting and combat

SBA does not acquire or switch targets, start melee auto-attack or Auto Shot,
or control pets. It checks the player's selected living attackable target and
attempts a cast only when that target is valid. Attackable neutral and hostile
targets are treated using the core's attack-target validation. The macro below
handles target selection and melee auto-attack independently:

```text
#showtooltip
/cleartarget [dead][help]
/targetenemy [noexists][noharm]
/startattack
/click BygdokAssistantAction
```

The macro itself may change targets; SBA does not. Area abilities may still hit
other enemies according to normal game rules.

## Rotation and preview

The evaluator loads a class/spec JSON document and uses the same profile,
condition, rank-resolution, target-selection, and priority logic for SBA
preview and execution. Schema version 1 is described in
[`rotation.schema.json`](../modules/mod-single-button-assistant/data/rotation.schema.json).
The shipped Retribution default preserves the previous order: Hammer of Wrath
at or below 20% target health, Divine Storm, Crusader Strike, Judgement of
Wisdom (53408), Exorcism with Art of War, and Consecration.

The JSON model supports ordered profiles with an enabled fallback, nested
AND/OR activation and ability conditions, and separate single-target, cleave,
and AoE priority arrays. Supported conditions are `auraPresent`, `auraStacks`,
`auraCharges`,
`auraRemaining`, `cooldownRemaining`, `isCasting`, `isChanneling`,
`isHostile`, `isMoving`, `targetCreatureType`, `targetDistance`,
`targetInMeleeRange`, `targetInFront`, `targetBehind`, `itemEquipped`,
`itemSetBonus`, `weaponSubclass`,
`glyphEquipped`, `spellLearned`, `lastSuccessfulCast`, `timeSinceSuccessfulCast`,
`talentLearned`, `talentRank`, `healthPercent`, `health`, `maxHealth`,
`missingHealth`, `resource`, `maxResource`, `resourcePercent`, `missingResource`,
`combatDuration`, `level`, `classId`, `specialisationIndex`,
`shapeshiftForm`, `comboPoints`, `inCombat`, `petPresent`, `petAlive`, `targetExists`,
`targetValid`, and `enemyCount`. `itemEquipped`
matches a server-validated item ID in any equipment slot; `itemSetBonus` checks
for an active server-tracked bonus spell from the specified set; and
`glyphEquipped` validates its ID against the server glyph catalog before
testing the player's glyph slots. `talentRank` compares the highest rank
learned in the active talent specialization.
Cast-history conditions track successful casts while the addon is watched and
keep them in memory until logout; the server retains up to 256 distinct spell
timestamps per player and 8,192 players globally, evicting the oldest history
if a bound is reached.
`lastSuccessfulCast` compares the most recent ability, and
`timeSinceSuccessfulCast` compares elapsed milliseconds for a referenced ability.
`combatDuration` tracks elapsed milliseconds from the core combat-entry event
while the player addon is watched. If the addon starts watching during an
existing combat, tracking starts when that combat is first observed.
`weaponSubclass` compares the subclass ID of the equipped main-hand weapon.
The server condition catalog includes each condition's allowed subjects and
operators, required parameter types, numeric ranges, and searchable game-data
reference catalogs; the editor builds its controls from that metadata.
Resource conditions read the subject's current power type; percentage conditions require a positive maximum
power. `enemyCount` compares the actual number of attackable enemies within the
configured range. Only known spells
are selected, spell chains resolve to the highest learned rank by default, and
explicit ranks are supported only when they belong to the configured spell's
server rank chain.

Enemy stack selection counts attackable enemies within the configured range
(10 yards by default), using the selected target as a minimum count of one: one
selects single-target, two selects cleave, and three or more selects AoE.
The search radius is configurable from 1 to 100 yards. Additional enemies are
counted only when alive, attackable, in line of sight, and engaged with the
player or current target. Administrators can use `.sba reload` to clear cached
profiles so the next SBA evaluation reloads and validates the files.

**Current limits:** all 30 class/spec combinations have configured first-pass
starter priorities. They are conservative suggestions, not optimized
rotations; spell IDs and behavior should be checked in-game before relying on
them. The condition library and catalogue metadata are still narrower than
the full specification. The first learned, condition-matching ability that is
not on spell cooldown is recommended and attempted on a press, even if it is
out of range, lacks resources, or fails another normal cast check. The debugger
reports those failures without skipping the recommendation. If no ready ability
qualifies, the preview can show the first matching ability on spell cooldown;
execution still skips cooldown-blocked abilities, and the final normal cast
check remains authoritative. With no selected target, the preview can instead show a learned,
condition-matching single-target ability without performing the target and core
cast checks; this is provisional and does not change execution. Target-dependent
conditions still use the actual missing target. The server exports its spell IDs, names, ranks,
icons, spell-family IDs, required levels, resource cost, cooldown and passive
state when the module loads. For ability selection, the editor defaults to a
class filter derived from client skill-line and class-mask data, supplemented
by the bundled base player skill assignments. It includes ranks in the same
known chain. Users can disable that filter for custom or unclassified spells;
those still require server validation. If the class data is missing, the UI
reports that it is showing spell-family matches instead. The editor also
supports power-type filters and falls back to client `Spell.dbc` data before
the server catalogue is available. Client DBC descriptions are shown for matching spells, but a
server-only custom spell may not have a client description. Item, item-set,
talent, and glyph references are also exported for condition editing. Rendered
tooltips with computed values, specialization-specific spell filters, and
server-exported creature-type or class/specialisation catalogs are not yet
available. The editor labels the supported WotLK creature-type, class, and
specialization IDs from its built-in 3.3.5a lists. The one-shot debugger
translates common core cast failures into actionable labels such as out of
range, insufficient resources, line of sight, and movement restriction.
Condition trace entries include their configured subject, reference, operator,
comparison value, and observed value where available. These gaps mean the
editor is a rotation configuration platform, not a complete rotation library or
full-featured debugger.

Battle Healer with Seal of Wisdom active makes the offensive Paladin spells in
this rotation mana-free on the server. The stock client still calculates
offensive spell tooltip costs and resource coloring from its original spell
data; that display does not override the server's actual zero-cost cast.

## Client interface

- The floating button is a square spell icon, approximately 40 x 40 by default.
- It displays the recommended spell texture, cooldown overlay, range and
  resource/usability coloring, and a spell tooltip. Range tint follows the
  server-selected entry target (self, pet, or current target).
- Normal click requests SBA activation. Shift-drag moves the icon; shift-scroll
  resizes it. Position and size are saved per character.
- `/sba` toggles the floating icon.
- The 3.3.5a addon uses the legacy addon-message API without prefix registration.
- The addon does not modify macro or action-bar icons; the floating icon has the detailed cooldown
  and usability visuals.

The module avoids its own player-facing failure notifications, and the addon
silently clears a missing acknowledgment after a timeout. The
[silent-cast patch](../patches/azerothcore-android/0016-silent-normal-spell-casts.patch)
adds a flag used for SBA normal casts to suppress ordinary cast-error reporting
without changing the cast into a triggered spell or suppressing unrelated
casts. The core retains its special GM/invisibility error. A second
[GCD-preview patch](../patches/azerothcore-android/0030-sba-preview-ignore-global-cooldown.patch)
and [spell-cooldown preview patch](../patches/azerothcore-android/0031-sba-preview-ignore-spell-cooldown.patch)
allow debugger cast-check diagnostics to bypass those cooldown gates while
reporting other strict cast-check failures. These checks do not filter the
recommendation. Failed casts are available in server debug logging when enabled.
Real-client behavior of these patches and the interface still needs testing.

## Configuration and installation

`SingleButtonAssistant.Enable` controls the module and defaults to enabled in
the [configuration template](../modules/mod-single-button-assistant/conf/mod_single_button_assistant.conf.dist).
The Android Mods configuration also includes SBA. The former
`SingleButtonAssistant.EngagementRange` setting is unused; it can be removed
from older saved configuration overrides. No SBA SQL migration was added.
`SingleButtonAssistant.RotationDirectory` points to the writable rotation
directory. Android provisions bundled files into persistent realm storage.
For each class/spec, `custom/class-N/spec-N.json` is the active custom
configuration and `pending/class-N/spec-N.json` is a candidate awaiting server
validation; accepted candidates are atomically moved into `custom/`.
`custom/class-N/spec-N.json` overrides
`defaults/class-N/spec-N.json`; runtime status is written under
`status/class-N/spec-N.json`. A valid changed revision is acknowledged as
`applied`; invalid content is reported as `rejected` and neither the active
configuration nor the previous custom file is replaced. Reload checks occur
during eligible player evaluations and checks staged updates every second even
when no matching player is online; administrators can also clear the cache
with `.sba reload`. Online restore requests are validated and acknowledged by
the server before the editor reports that defaults have been restored.

1. Keep a current realm backup. From the repository root, build with:

   ```text
   npm run build
   ```

2. Install `android/app/build/outputs/apk/debug/app-debug.apk` as an update and
   restart the realm. If using the repository deploy script with multiple
   connected devices, select the device explicitly:

   ```text
   npm run deploy -- --serial <device-id>
   ```

   The deploy script uses an update install; do not uninstall or clear app data
   to work around signing or installation errors if the realm must be retained.
3. Separately install [BygdokAssistant](../client-addons/BygdokAssistant)
   under the WoW client's `Interface/AddOns` directory, or package those files
   in an appropriate client MPQ patch. Reload the UI or restart the client.
4. Create the macro above and place it on an action bar, or use the floating
   icon without the macro's targeting and auto-attack behavior.

A separately built server must apply the scoped core patches to the matching
AzerothCore revision before building this module. The repository build applies
the patches in `patches/azerothcore-android`.

## Verification and outstanding tests

The SBA native evaluator/server tests, Android unit-test suite, and debug APK
build pass. The native tests cover learned-rank resolution, GCD recommendation
behavior, pet-alive conditions, enemy thresholds, profile ordering, and the
human-only PlayerBots regression. Addon regression tests pass under Fengari,
including icon updates, the macro action, and click behavior. The full local
realm build is being verified separately; compilation against cached headers
alone is not treated as a complete realm build.

**Not yet verified:** installation and end-to-end gameplay on a device/client.
Automated core stubs and Lua mocks are not substitutes for the actual client
and realm. The addon keybinding is declared through the standard WoW
`Bindings.xml` mechanism, but must still be confirmed in the 3.3.5a client's
Key Bindings panel. The full `npm run build` was attempted but is blocked by
an unrelated compile error in the current PlayerBots checkout:
`RandomPlayerbotMgr.cpp:2829` assigns a two-argument member function to a
one-argument callback type. No PlayerBots source was changed for SBA. The
SBA module translation unit compiles independently against the cached
AzerothCore headers.

Suggested in-game checks:

1. With a Retribution Paladin, check target selection, the priority order,
   spell cooldown transitions, Art of War, and the Hammer of Wrath health
   condition. Also check the no-target recommendation behavior.
2. Learn another listed ability; check priority changes as cooldowns expire,
   Art of War changes, and target health crosses the execute threshold.
3. Check range and mana colors, cooldown overlay, tooltip, shift-drag,
   shift-scroll, and position/size after UI reload and relog.
4. Verify the macro by click and keybinding, in and out of combat. Confirm
   SBA alone does not change the selected target or start attacks, and test
   both hostile and attackable neutral targets.
5. Test failed SBA casts and verify that normal cast restrictions still apply
   and unrelated game errors remain visible. Confirm no spell is cast merely
   by moving or resizing the icon.

## Android rotation editor

Open **Mods → Single Button Assistant → Edit rotations** to edit the
class/specialisation configurations installed with the realm. Choose a class,
specialisation, profile and combat scenario; selecting a profile in the editor
does not select it for the server. Profiles are evaluated in order, with the
enabled Default fallback last. The profile menu opens profile management,
rotation copying, import/export, factory restore and the debugger. Edit profile
activation conditions, scenario priorities and ability conditions with nested
AND/OR groups. Copying a rotation replaces only the chosen destination list,
after confirmation. Spell
search uses the server-exported `catalog/spells.json` data when available, and
otherwise uses the imported `dbc/Spell.dbc` client data. Item, item-set,
talent, and glyph condition references use the server-exported
`catalog/references.json` catalog. Condition names, descriptions, supported
subjects, and operators come from `catalog/conditions.json`.
The server exports these catalogs after loading its game data at world startup.
After installing an updated app, restart the realm server and refresh the picker.
If the reference catalog remains missing, check the worldserver log for
Single Button Assistant catalog export errors.
Drafts are validated as edits are made, with local structural errors shown inline; the
running server still performs authoritative game-data validation. The ability picker
groups ranks using the server catalogue when available, or the bundled base
server rank table before the live catalogue has been exported. Database
updates and custom rank chains are reflected only in the live catalogue.
Some internal effects have the same names as player-cast abilities. In the
ability picker, Judgement of Light (20271) and Judgement of Wisdom (53408)
are listed ahead of their similarly named effect spells (20185 and 20186).
The editor warns about these effects in existing rotation entries and debugger
results; it does not automatically replace them. They remain available for
condition references and custom configurations.

Save & Apply stages a persistent candidate. The running server checks all
supported class/spec pairs every second, validates and installs candidates
without requiring an eligible character to evaluate SBA, and writes an applied
or rejected status for the exact revision. If no acknowledgement arrives, the
editor retains the draft and reports a timeout. Rejections also retain the
draft and include the server's reason. When stopped, the staged profile is
submitted for validation after startup. Restore Default replaces only the
fallback in the draft with the bundled factory profile, preserving custom
profiles; Save & Apply submits that change using the normal revisioned flow.
Reopening the editor while a submission is pending loads that working
configuration rather than silently reverting to the last applied profile.
Importing a whole specialisation requires confirmation before replacing the
draft. Individual profile imports are merged into the draft and duplicate IDs
are rejected; importing a Default replaces the draft's existing fallback.
To copy between specialisations of the same class, select the destination
specialisation first, then choose Copy rotation and select a saved source
specialisation, profile, and scenario. The copy replaces only the selected
destination scenario in the current draft; profile activation conditions are
preserved and the change still requires Save & Apply.
### Spell icons

The app does not bundle WoW artwork. To display actual ability icons, use icons
from a client installation you are entitled to use. Extract the client's icon
textures and convert them to PNG while preserving their original filenames.
Then run the following command from the repository root, substituting your
own paths:

```powershell
python scripts\create-sba-icon-pack.py "C:\path\to\SpellIcon.dbc" "C:\path\to\converted-icons" "C:\path\to\sba-icons.zip"
```

`SpellIcon.dbc` maps the original icon names to the IDs in the spell catalog;
the script creates a ZIP of PNG files named by those IDs. It reports missing
matches and will not overwrite an existing output file. Transfer the ZIP to the
phone and select **Import spell icons** in the rotation profile menu. Import
validates the pack before replacing any previously imported pack. Individual
missing icons are shown as placeholders. The app does not extract MPQs or
convert BLP textures.

All class/spec starter profiles are packaged with configured first-pass
priorities. These are editable suggestions and require live validation.

## Remaining scope

The editor and JSON runtime cover profile ordering, fallback behavior, nested
conditions, rank selection, targets, per-scenario stacks, persistence, hot
reload, and revision status. The editor supports JSON import/export, undo/redo,
copying stacks/entries, server-backed item/item-set/talent/glyph condition
pickers, and long-press drag reordering. Its one-shot debugger
traces the next matching SBA evaluation, when a class/spec character is online
and uses SBA, including the configured expression for each evaluated condition.
Condition coverage and catalogue metadata remain a subset of the full
specification. Spell search supports class-skill, spell-family, power-type, and
cooldown filters; offline rank grouping uses bundled base data until the server catalog
provides its live rank chains.
Android thumbnails require a separately imported icon pack, while the
in-game addon obtains rendered spell textures through the WoW client API. The
client DBC fallback may not contain server-only custom spells until the server
catalog has been exported.
Device/client gameplay and the full native module build still require
end-to-end validation.

## Source map

- [Module README](../modules/mod-single-button-assistant/README.md) - concise
  module behavior, install instructions, and tests.
- [Server evaluator and protocol](../modules/mod-single-button-assistant/src/SingleButtonAssistant.cpp)
  and [rotation engine](../modules/mod-single-button-assistant/src/RotationEngine.h),
  plus [loader](../modules/mod-single-button-assistant/src/single_button_assistant_loader.cpp).
- [Rotation schema](../modules/mod-single-button-assistant/data/rotation.schema.json),
  [shipped defaults](../modules/mod-single-button-assistant/data/rotation-defaults),
  and [Android editor](../android/app/src/main/java/com/denartes/bygdoketernal/SbaRotationEditor.kt).
- [Persistent rotation store](../android/app/src/main/java/com/denartes/bygdoketernal/realm/RealmSbaRotationStore.kt),
  [spell catalog](../android/app/src/main/java/com/denartes/bygdoketernal/realm/RealmSbaSpellCatalog.kt),
  and [reference catalog](../android/app/src/main/java/com/denartes/bygdoketernal/realm/RealmSbaReferenceCatalog.kt).
- [Addon Lua](../client-addons/BygdokAssistant/BygdokAssistant.lua)
  and [addon bindings](../client-addons/BygdokAssistant/Bindings.xml)
  and [addon manifest](../client-addons/BygdokAssistant/BygdokAssistant.toc).
- [Server and addon tests](../modules/mod-single-button-assistant/tests/) and
  [C++ test runner](../scripts/tests/test_single_button_assistant.py).
- [Android module configuration](../android/app/src/main/java/com/denartes/bygdoketernal/realm/RealmModConfig.kt),
  [module manifest](../modules/manifest.json), and
  [core cast-error patch](../patches/azerothcore-android/0016-silent-normal-spell-casts.patch).
