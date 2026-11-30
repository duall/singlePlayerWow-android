# Single Button Assistant

The SBA uses a generic, data-driven evaluator; packaged fallbacks now contain
first-pass editable priorities for all 30 WotLK class/spec combinations.
These are conservative starter suggestions, not complete or optimized class
rotations, and should be validated in-game before relying on them. The addon
sends `PRESS` requests over the AzerothCore addon whisper channel. The server
uses one rotation evaluator for the preview and execution; Lua does not choose
spells.

The server never selects a target or starts auto-attack. It casts only against
the player's selected living attackable target, including attackable neutral
creatures. An existing target is never replaced. For target acquisition and
auto-attack, put this macro on an action bar:

```
#showtooltip
/cleartarget [dead][help]
/targetenemy [noexists][noharm]
/startattack
/click BygdokAssistantAction
```

The addon does not alter action-bar macro icons. A `CLICK BygdokAssistantAction:LeftButton`
binding is declared in the addon bindings. The movable icon, macro action, and
keybinding use the same server request. Shift-drag to move the icon; shift-scroll
to resize it. Its position and size are saved per character. `/sba` toggles its
visibility.

The server re-evaluates subscribed players every 250 ms and after a press,
sending only changed spell and target state. It selects the first learned,
condition-matching ability that is not on spell cooldown, even if it is
currently out of range, lacks resources, or otherwise cannot be cast. A press
attempts that ability; the normal core cast checks still prevent invalid casts.
The debugger reports strict cast-check failures without skipping the recommendation.
If all matching abilities are on spell cooldown, the preview shows the first
one, while execution attempts none. With no target selected, the preview can show the first
learned, condition-matching current-target ability in the single-target stack,
preferring ready abilities over cooldown-blocked ones. This is provisional:
target and core cast eligibility cannot be checked without a target, and
target-dependent conditions use the actual missing target. A selected invalid
target is not treated as an absent target. The client displays cooldown, resource usability
and target range using the 3.3.5a spell APIs. These checks are advisory; the
normal core cast checks remain authoritative, including global cooldown and
equipment. The server sends the recommended entry's target type so the addon
uses the corresponding player, pet or current-target token for its range tint.

The shipped Retribution Paladin default prioritizes Hammer of Wrath at or below
20% target health, Divine Storm, Crusader Strike, Judgement of Wisdom, Exorcism
with Art of War, and Consecration. Only learned spells are considered; the
core's spell-rank chain is followed for learned higher ranks, including
additional linked ranks supplied by modules. A recommendation is not a
guarantee of castability, and area attacks may hit additional enemies.

## Rotation profiles

Rotations use schema version 1 JSON, defined by
[`data/rotation.schema.json`](data/rotation.schema.json). Defaults are bundled
under `data/rotation-defaults`; custom profiles under
`SingleButtonAssistant.RotationDirectory/custom` override the matching
`defaults/class-N/spec-N.json` file. The runtime validates profiles and spell
references, checks for updates during evaluation, and keeps the last valid
configuration active if a replacement is rejected. Explicit ranks must belong
to the configured spell's server rank chain, and glyph, talent, item, and
item-set references are checked against server data. It writes `applied` or
`rejected` revision status under `status/class-N/spec-N.json`. The Android
editor stages candidates under `pending/`; they replace the custom file only
after server-side validation.

The Android Mods screen includes a rotation editor for packaged class and
specialization defaults. It supports ordered profiles, nested activation and
ability conditions, per-scenario priorities, spell search, persistent save,
server revision acknowledgment, and restoring the default. Ability selection
uses the server-exported spell catalog when available, filters passive and
invalid spells, and constrains explicit-rank choices to the selected spell's
rank chain. The catalog includes server spell IDs, names, ranks, icons, spell
families, required levels, resource costs, cooldowns and passive state. Search
supports class spell-family, power-type and cooldown filters when authoritative
server catalog data is available. Client `dbc/Spell.dbc` remains the catalog fallback
until the realm has exported its data and supplements matching server entries
with descriptions; server-only spells without a client DBC entry have no
description. The running server checks for pending rotations every second for
all supported class/spec pairs, even when no matching player is online. It
validates candidates against authoritative server spell data and atomically
installs accepted revisions. Online restore requests are also acknowledged
after the server has validated the bundled default and removed the custom
override.
The server also exports searchable item, item-set, talent, and glyph references
for condition editing and condition metadata consumed by the editor. Condition
metadata includes supported subjects and operators, required parameter types,
valid numeric ranges, and the relevant searchable reference catalog.
The editor validates the current draft as it changes and shows local validation
errors inline; the running server remains authoritative for game-data checks.
Rejected candidates do not replace the last valid custom file; an unacknowledged
or rejected revision remains available in the editor. Profiles and abilities
can be reordered with long-press drag or the adjacent move controls.

The evaluator currently supports `auraPresent`, `auraStacks`, `auraCharges`,
``auraRemaining`, `cooldownRemaining`, `isCasting`, `isChanneling`,
`isHostile`, `isMoving`, `targetCreatureType`, `targetDistance`,
`targetInMeleeRange`, `targetInFront`, `targetBehind`, `itemEquipped`,
`itemSetBonus`, `weaponSubclass`,
`glyphEquipped`, `spellLearned`, `lastSuccessfulCast`, `timeSinceSuccessfulCast`,
`combatDuration`,
`talentLearned`, `talentRank`, `healthPercent`, `health`, `maxHealth`,
`missingHealth`, `resource`, `maxResource`, `resourcePercent`,
`missingResource`, `level`, `classId`, `specialisationIndex`,
`shapeshiftForm`, `inCombat`, `petPresent`, `petAlive`, `targetExists`,
`targetValid`, and `enemyCount` conditions. `enemyCount` compares the actual
count of relevant nearby enemies; the separate rotation scenario still groups
three or more enemies into AoE.
`itemEquipped` checks whether an item ID is present in any equipment slot;
`itemSetBonus` checks whether the specified item set currently has an active
bonus; and `glyphEquipped` checks the character's equipped glyph slots. These
references are validated against authoritative server data. `talentRank` reads the
highest rank learned in the active talent specialization. `weaponSubclass`
compares the main-hand weapon's core item subclass ID.
`combatDuration` measures elapsed milliseconds from the core combat-entry event
for an addon-watched player. If the addon starts watching during an existing
combat, tracking begins when that combat is first observed. Health and resource
predicates include current and maximum values for the player, current target,
or pet.
`enemyCount` compares against the number of valid attackable enemies currently
found within the configured range; its supported threshold values are 1, 2,
and 3 (meaning 3 or more).
Runtime stack selection counts valid attackable enemies within the configured
range, using the current selected target as the minimum encounter count: one
enemy selects single-target, two selects cleave, and three or more selects AoE.
The radius defaults to 10 yards and is configurable with `SingleButtonAssistant.EnemyDetectionRange`
(1-100 yards); additional enemies must be engaged with the player or selected
target and visible in line of sight. SBA still never changes the selected
target or pulls additional enemies. Administrators can run `.sba reload` to
clear cached profiles; each profile is reloaded and validated on its next
evaluation.
Packaged starter fallbacks cover all 30 WotLK class/spec combinations. Each
has configured ability priorities to edit, but the profiles are not complete
or optimized rotations and need live validation. SBA is for human players and
does not integrate with PlayerBots.

The module emits no SBA notification on failed presses, and the addon does not
display missing-acknowledgment warnings. A scoped AzerothCore patch provides a
silent normal-cast flag for SBA, without bypassing normal cast checks or
suppressing errors from other casts. Server debug logging records failed cast
results when enabled. The core retains its special GM/invisibility error.

Toggle the module with `SingleButtonAssistant.Enable` in
`mod_single_button_assistant.conf`. The old `SingleButtonAssistant.EngagementRange`
setting is unused and can be removed from existing saved configurations. No SQL
changes are needed.

## Build and installation

Run `npm run build` at the repository root and install
`android/app/build/outputs/apk/debug/app-debug.apk` as an update, then restart
the realm. Separately install [`client-addons/BygdokAssistant`](../../client-addons/BygdokAssistant)
under the WoW client's
`Interface/AddOns` directory, or package that path in an MPQ patch. Reload the
client UI or restart the client. The APK does not update the client addon. A
separately built server must also apply
`patches/azerothcore-android/0016-silent-normal-spell-casts.patch` and
`patches/azerothcore-android/0030-sba-preview-ignore-global-cooldown.patch` and
`patches/azerothcore-android/0031-sba-preview-ignore-spell-cooldown.patch` to
the matching AzerothCore revision before building this module.

## Tests

Run `python3 -m unittest scripts.tests.test_single_button_assistant -v` on a
system with a C++17 compiler. Run the addon test with Lua 5.1:

```
lua5.1 modules\mod-single-button-assistant\tests\addon_test.lua client-addons\BygdokAssistant\BygdokAssistant.lua
```

For the Android rotation store, spell and reference catalog, and realm configuration tests,
run `.\gradlew.bat :app:testDebugUnitTest --tests
'com.denartes.bygdoketernal.realm.RealmSbaRotationStoreTest' --tests
'com.denartes.bygdoketernal.realm.RealmSbaSpellCatalogTest' --tests
'com.denartes.bygdoketernal.realm.RealmSbaReferenceCatalogTest' --tests
'com.denartes.bygdoketernal.realm.RealmConfigInstallerTest'` from `android`.

In game, test a Retribution Paladin's default priority, including cooldown,
Art of War, Hammer of Wrath's target-health condition, and behavior without a
valid target. Verify that only the selected target is used by current-target
entries.
Check the icon's cooldown, range and mana colors, its tooltip, shift-drag,
shift-scroll, and persistence across reload and relog. Test the macro using
clicks and keybinds in and out of combat. Confirm that SBA alone never changes
the selection, and that hostile and attackable neutral targets both work.
Test failed casts and verify unrelated game errors are unaffected.
