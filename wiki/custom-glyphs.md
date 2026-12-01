# Custom glyph implementation guide

This guide is the starting point for adding genuinely new 3.3.5a glyphs.
Bygdok Eternal runs a pinned AzerothCore-based realm on Android; the WoW
client is separate. A server-only spell or an addon cannot make a stock
client understand a new glyph. A complete new glyph needs matching server
data, client DBC data, behavior, packaging, and verification. Do not replace
an existing glyph as a shortcut when the requirement is a new glyph.

## Current status and locations

- Shared server module: [`modules/mod-bygdok-glyphs`](../modules/mod-bygdok-glyphs/README.md),
  registered in [`modules/manifest.json`](../modules/manifest.json).
- Battle Healer behavior: [`GlyphOfWisdom.cpp`](../modules/mod-bygdok-glyphs/src/GlyphOfWisdom.cpp)
  and [`GlyphOfLight.cpp`](../modules/mod-bygdok-glyphs/src/GlyphOfLight.cpp);
  module entry point: [`bygdok_glyphs_loader.cpp`](../modules/mod-bygdok-glyphs/src/bygdok_glyphs_loader.cpp)
  and [`CMakeLists.txt`](../modules/mod-bygdok-glyphs/CMakeLists.txt).
- World DB base data: [`glyph_of_wisdom.sql`](../modules/mod-bygdok-glyphs/data/sql/db-world/base/glyph_of_wisdom.sql),
  [`glyph_of_light.sql`](../modules/mod-bygdok-glyphs/data/sql/db-world/base/glyph_of_light.sql)
  and [`zz_battle_healer_upgrade.sql`](../modules/mod-bygdok-glyphs/data/sql/db-world/base/zz_battle_healer_upgrade.sql).
- Divine Protector: [`GlyphOfDivineProtector.cpp`](../modules/mod-bygdok-glyphs/src/GlyphOfDivineProtector.cpp),
  [`glyph_of_divine_protector.sql`](../modules/mod-bygdok-glyphs/data/sql/db-world/base/glyph_of_divine_protector.sql)
  and [`0021-divine-protector-combat.patch`](../patches/azerothcore-android/0021-divine-protector-combat.patch).
- Client generator: [`build_client_patch.py`](../modules/mod-bygdok-glyphs/build_client_patch.py);
  shared local output: `client-patches/enUS/patch-enUS-4.MPQ`.
- Tests: [`test_glyph_of_wisdom.py`](../scripts/tests/test_glyph_of_wisdom.py),
  [`test_glyph_combat_patch.py`](../scripts/tests/test_glyph_combat_patch.py)
  and [`glyph_test.cpp`](../modules/mod-bygdok-glyphs/tests/glyph_test.cpp).
- The user reported that Glyph of Wisdom returned 50% mana on their melee
  attacks and spells in game on 2026-11-24. This is a user observation, not
  proof that every edge case, locale, client, or deployment path was tested.
  The earlier report of no mana gain was superseded by this confirmation;
  no specific cause or combat-code fix was established.

## How the pieces fit together

```text
item_template + client Item.dbc          item 900001
  -> application spell                   spell 900002
  -> application effect misc value       glyph property 60000
  -> glyphproperties_dbc + client GlyphProperties.dbc
  -> passive glyph aura                  spell 900001
  -> spell_proc + spell_script_names     C++ AuraScript
```

Server `spell_dbc`, `glyphproperties_dbc`, and `item_dbc` rows are loaded as
DB-backed DBC records by the core; the client separately needs corresponding
entries in `Spell.dbc`, `GlyphProperties.dbc`, and `Item.dbc`. The server's
`item_template` supplies the usable item and its application spell. Using the
item opens the glyph window; the player selects a compatible glyph slot. The
core applies the glyph-property aura when the glyph is installed and reloads
it for the active specialization on login.

Each DBC/table has its own ID namespace. Choose unused IDs in **both** the
server and the actual client data, including existing custom patches and
other modules. Character glyph properties are stored and sent as 16-bit
values in this core, so a glyph property ID must fit `uint16`; 60000 was
chosen for this proof of concept. Do not assume the rest of the 900000 range
is free. Existing characters and items depend on stable IDs: never casually
renumber or repurpose them.

The server reads DBC overrides from the world database at startup; changing
client MPQs alone does not update the server, and changing server rows alone
does not update the client. Keep both versions synchronized and restart the
realm after installing server data.

### Glyph of the Battle Healer

| Purpose | ID | Notes |
|---|---:|---|
| Major glyph property | 60000 | Type/slot flags `0`, icon `3124`, aura 900001 |
| Passive aura spell | 900001 | Server dummy aura, passive/hidden attributes `192` |
| Application spell | 900002 | Apply-glyph effect `74`, misc value `60000` |
| Glyph item | 900001 | Paladin item, level 10; `.additem 900001` |
| Stock reference glyph/aura/application | 199 / 54940 / 55124 | Client generator clones these without replacing them |
| Seal of Wisdom / mana log spell | 20166 / 20168 | Stock spells; the existing Seal of Wisdom glyph remains distinct |

Paladin trainers sell this item through **Browse class major glyphs**. The old
Light item 900003 is retained as a compatibility alias whose application
spell 900004 applies property 60000, but is not sold.
It is not a separate effect or a new acquisition source. Property 60001 also
points to the combined aura for compatibility. Character migration
[`battle_healer_character_upgrade.sql`](../modules/mod-bygdok-glyphs/data/sql/db-characters/base/battle_healer_character_upgrade.sql)
converts 60001 to 60000 per specialization and clears duplicate 60000/60001
slots after the first. Back up character databases before migration.

The passive aura's `spell_proc` row uses flags `20` (`0x4` melee auto-attack
plus `0x10` melee-damage-class spell), hit phase `2`, and 100% chance.
The revised design no longer modifies Wisdom. The final replay-safe
[`zzz_battle_healer_light_design.sql`](../modules/mod-bygdok-glyphs/data/sql/db-world/base/zzz_battle_healer_light_design.sql)
removes only `spell_glyph_of_wisdom` on 900001 and
`spell_seal_of_wisdom_glyph` on 20166, after legacy imports.
Compatibility handlers remain safe for previously installed bindings: they
do not generate mana or suppress Wisdom's stock proc. Other scripts are preserved.

These are implementation details, not blanket defaults for other glyphs.
Choose proc flags, conditions, stock-spell interactions, and behavior according
to the new glyph's actual specification. Preserve unglyphed behavior.

The Light effect uses stock Seal of Light aura 20165 and shares Wisdom's
proc flags and damage basis. It chooses the lowest health
**percentage** living other group member within 40 yards (3D center distance,
same map and phase); the caster is excluded, even solo. Ties use group
iteration order. It heals for `damage / 2`, rounded down, and suppresses the
normal seal proc while glyphed even when no member qualifies. It calls
`HealBySpell` and forwards normal Paladin healing threat; because it does not
perform a spell cast, it does not dispatch the standard spell-heal proc
pipeline. Overheal, absorbs, script modifiers and overkill affect observed
results. Under the revised glyph, this conversion heal also receives the
50% healing-done bonus. The revised balance requires gameplay verification.

Only the Light handler remains bound to aura 900001 after migration.
The compatibility Wisdom handler accepts Light if an old binding remains,
so the core's AND-combined proc checks cannot accidentally disable healing.
The core combat patch conditionally removes the cost of casting Light
while the glyph aura is present; Wisdom's cost and all GCDs are unchanged.
While Battle Healer and Seal of Light are both active, mana costs for
offensive Paladin spells are also zero, covering non-positive abilities at
all ranks, including SBA's damage rotation. Positive healing/buff spells,
other spell families and non-mana resources are unchanged. This applies to
manual casts as well as SBA; cooldowns and other cast requirements remain.
Holy Shock is free only for its damage-target cast, not when healing.
The shared client glyph description and optional seal-tooltip addon explain
the free offensive casts. Stock offensive spell tooltips and SBA resource
coloring still use the client's base costs; the server's cast cost is authoritative.

With Battle Healer and Light active, all outgoing combat damage is halved
before absorbs/resists and all healing done is increased by 50% before
healing absorbs. [Core patch 0029](../patches/azerothcore-android/0029-battle-healer-light-stance.patch)
uses the common damage and heal-absorb pipelines, covering physical/spell,
direct/periodic and triggered effects without duplicating redirected
damage adjustments. The healing bonus applies to the **healer**, not the
recipient, and includes the melee-conversion heal. Formula example:
1,000 pre-stance damage -> 500 dealt -> 250 base heal -> 375 boosted heal
(before any target mitigation, heal absorbs or overheal).
Each integer calculation rounds down; large boosted heals are capped at the
core's signed health-change limit. Direct health edits outside these pipelines
are not combat damage or spell healing. Wisdom grants none of the glyph benefits.

### Battle Healer Art of War charges

[GlyphBalance.cpp](../modules/mod-bygdok-glyphs/src/GlyphBalance.cpp) and
[core patch 0028](../patches/azerothcore-android/0028-battle-healer-art-of-war.patch)
allow Art of War procs 53489/59578 to hold up to three **charges**, only for
players with aura 900001 and Light 20165.
Using charges preserves the buff's original modifier rather than multiplying
it as ordinary aura stacks would. The aura packet displays the remaining charges.
The first proc grants one; reapplication adds one up to three and refreshes
the duration even at the cap. One charge expires every 15 seconds, retaining
the remaining charges for another 15 seconds. Long aura ticks account for
elapsed time rather than silently extending the buff.

Successful Crusader Strike hits (35395/56575/66003) grant one charge even
if fully absorbed; misses do not. The talent proc check suppresses its
normal critical-hit generation only for those glyphed Crusader Strikes,
preventing two charges from a single critical hit. Other natural critical
procs are unchanged. Rank-one Art of War retains its normal reduction;
without a rank-one talent or active proc, Crusader Strike grants rank two.
Flash of Light and Exorcism consume one charge via the core's existing
successful-cast modifier consumption, not an additional script removal.
Failed casts preserve charges. Removing the glyph or qualifying seal clamps
remaining charges to one and recalculates the ordinary cast-time modifier.
Switching to Wisdom therefore restores stock Art of War behavior.
These balance changes require deployment and live-client verification.

### Glyph of the Divine Protector

The level-10 item and aura use ID 900005, the application spell is 900006,
the major glyph property is 60002, and the absorb aura is 900007. Paladin
trainers sell the item through **Browse class major glyphs**; `.additem 900005`
also grants it for testing.
While Seal of Righteousness (20154 or 21084) is active, each qualifying hit adds
`damage * 50 / 100` to the remaining absorb, capped at `maxHealth * 20 / 100`
with integer rounding. Existing absorbs are topped up and their 10-second
duration refreshed. The core patch doubles positive generated threat and
prevents critical damage from non-player-controlled enemies while the seal
is active. Player-controlled attackers are not affected. The glyph also
removes the mana cost of activating Righteousness, without changing its GCD.
The new combat behavior and actual absorb still require live-realm testing.
While the glyph and either Righteousness seal are active, total armor is
doubled after normal armor modifiers. Armor is recalculated when the glyph
or seal is applied/removed and during normal stat changes, without stacking
the multiplier on previous results. The character sheet uses that armor value.
The same glyph/seal condition reduces incoming damage in `CalcAbsorbResist`
by 20%, rounding the reduction down. It applies to physical and magic damage,
including periodic damage using that pipeline, before shield consumption and
independently of remaining shield capacity. It does not log as absorption or
affect direct health changes bypassing the damage pipeline.
Both seal IDs must be recognized by the shield, armor, threat, NPC crit immunity,
and conditional mana-cost checks. Individual Progression places 21084 on
starting Paladin action bars; a user screenshot confirmed that active aura.
20184 is Judgement of Justice, not Seal of Righteousness. Earlier builds
checked only 20154 and missed the effects when 21084 was active.

Auto-attacks and single-target direct melee abilities also cleave up to two
additional PvE enemies for `damage * 30 / 100` physical damage each. Targets
must already be in combat with the Paladin or a living party/raid member,
within 8 yards of the primary target, on the same map/phase and in the
Paladin's line of sight. Controlled and damage-breakable CC targets are
excluded. The nearest eligible enemies are chosen; GUID breaks distance
ties. Area-targeting and chain/multi-target abilities do not trigger cleave.
The original shield still triggers on all of its original qualifying hits.
Cleave uses normal armor, absorb, immunity, damage and threat handling;
its 30% base amount is before the secondary target's mitigation. It cannot
crit again or dispatch another melee proc, and does not add extra shield
amounts. Its combat log is attributed to Glyph of the Divine Protector.
The existing threat multiplier applies to this damage. This additional
effect still needs live dungeon verification.

Divine Storm additionally restores `maxHealth / 4` to the Paladin once per
successful cast while the glyph and either Righteousness aura are active.
The independent AfterCast script does not replace stock per-hit group healing
and cannot multiply the self-heal by the number of enemies hit.
It reports visible Holy heal **Divine Protector** (900009), with no spell-power
scaling, critical roll or additional heal-proc dispatch. Heal absorbs, overheal
and assisting threat use the same direct-heal flow as Battle Healer.
[glyph_balance.sql](../modules/mod-bygdok-glyphs/data/sql/db-world/base/glyph_balance.sql)
adds the replay-safe spell record and additive spell-script bindings;
the Protector client generator adds its matching record on both creation and
description-update paths. The 25% heal bypasses Individual Progression healing
adjustments because maximum health is already progression-adjusted.

After installing the rebuilt APK and restarting the realm, verify aura
900005 plus either seal aura (including `.list auras id 21084` for the
Individual Progression version). Compare threat gained per original hit
with and without the glyph; the multiplier should be 2. Cleave can be
observed in the combat log as damage from Glyph of the Divine Protector.
Test one, two and three additional engaged enemies, unengaged nearby mobs,
CC, range, changing seals and removing the glyph. Cleave should stop when
the glyph or Righteousness is absent. The client tooltip update is separate
from the server mechanics; install both outputs for matching descriptions.

To update only the existing client glyph descriptions, use
`build_divine_protector_patch.py INPUT.MPQ OUTPUT.MPQ --update-description`.
Use a new output, verify unchanged records and entries, then replace the
shared patch. The normal stock rebuild includes the new description.

### Targeted runtime diagnostics

The existing Server Stall Diagnostics toggle also enables glyph-specific
server logs, without changing proc or targeting behavior. Both Light and
Divine Protector sample one proc per second per aura. Search `Server.log` for
`BYGDOK_GLYPH_LIGHT_` and `BYGDOK_GLYPH_SHIELD_`.
Light logs check/handler entry, grouped status, target exclusion counts and
requested/modified/effective/absorbed/overheal values.
Shield logs check/handler calculation with source ID, proc damage, previous
amount, 50% addition, max-health cap, requested and actual aura amount.
Use a short combat capture with diagnostics enabled after installing the
updated server, then retrieve these logs via ADB. Missing result lines after
a passing check and missing shields (`present=false`) are explicit evidence,
not successful-generation reports. These diagnostics do not establish a
gameplay fix for the unresolved Light healing issue.

### Individual Progression scaling

The glyph formulas use actual damage already adjusted for progression.
Individual Progression therefore exempts Light healing IDs 900001/900003/900008
from its healing and previous-gear reductions, and cleave ID 900005 from its
spell-damage and previous-gear reductions. Ordinary Paladin attacks and heals
remain scaled, even with these glyphs equipped. Cleave still passes through
normal secondary-target mitigation.

[Core patch 0027](../patches/azerothcore-android/0027-glyph-progression-scaling.patch)
exempts shield ID 900007 only from aura 89505's percentage all-effects/effect-1
spell modifier. Other spell modifiers are preserved. This makes fresh shield
generation use the same unscaled damage-derived amount as existing top-ups.
The 20%-max-health cap still uses the player's actual, potentially scaled
maximum health. Healing absorbs and overheal still apply normally.
No realm tuning setting or client DBC needs changing.
The same patch exempts Art of War procs 53489/59578 from aura 89505's percentage
effect modifier. Otherwise a -23% progression effect adjustment reduces its
-100% cast-time modifier to -77%, leaving a 345 ms cast from a 1500 ms base.
The exemption preserves instant Flash of Light and Exorcism while the proc
is active **only while Battle Healer and Light are active**, without
changing normal casts, GCD or cooldowns. Removing either condition recalculates
the proc to its ordinary progression-adjusted amount.

After rebuilding and installing the server, diagnostics should show
`damage=204 requested=102 modified=153` for Light in the absence of heal
absorbs or other modifying hooks, and `damage=370 requested=185 actual=185`
for a fresh uncapped shield in the absence of other spell modifiers.
These exemptions address double scaling; they do not guarantee survival
or remove normal mitigation.

Judgements also require unmodified **spell identities** when resolving their
seal-specific damage spells. The separate
[Judgement identity fix](realm-progression.md#judgement-spell-identities-and-power-scaling)
prevents progression modifiers from turning those IDs into Tea with Sugar or
Summon Ice Totem. It does not change either glyph or remove combat scaling.

### Light healing combat-log identity

The passive glyph spell has `SPELL_ATTR0_DO_NOT_DISPLAY` (0x80), which hides
it from the client's combat log. Reporting `SMSG_SPELLHEALLOG` under that
glyph ID restored server health but produced no custom healing events in
the supplied client log. Light now uses visible, non-passive Holy heal spell
**Battle Healer** (900008) for the heal notification and assisting threat.
The glyph aura stays hidden. No extra cast, spell-power scaling, critical
roll or additional proc dispatch is introduced.

The replay-safe `glyph_battle_healer_heal.sql` adds the server spell.
`build_battle_healer_patch.py` adds the matching client record to an existing
combined MPQ and rejects a conflicting reserved ID. Install both the rebuilt
server and updated MPQ, then fully restart the client (not just `/reload`).
Client verification must show `SPELL_HEAL` for 900008 with the player as
source and the selected party member as destination. Check effective heals
and full overheals separately; Recount should receive the same event, though
its settings/version are not validated by server tests.
This does not add Recount attribution for the custom absorb shield.

### Conditional Seal tooltips and remaining shield amount

The optional [Bygdok Glyph Tooltips addon](../client-addons/BygdokGlyphTooltips/README.md)
updates standard Seal spell and player-buff tooltips while the corresponding
glyph is equipped. It checks the active glyph sockets and player glyph auras,
supports both Righteousness IDs, and displays zero mana for the affected Seal
spells. Removing the glyph or switching specialization restores stock text.
The addon does not modify Blizzard UI files, spell costs, or server mechanics.
Install it separately in `Interface/AddOns` and enable it at character
selection; the MPQ and APK do not install it automatically. Descriptions are
enUS, and custom tooltip replacements need independent compatibility testing.
Lua 5.1 regression coverage is in
[`test_glyph_tooltips.py`](../scripts/tests/test_glyph_tooltips.py).

The player's **Divine Protector Shield** buff (900007) additionally displays
`Absorbs X damage`, using the actual remaining server absorb effect amount.
The updated module handles `BYGDOK_GLYPH` / `SHIELD` addon whispers only when
sender and receiver are the same player, returning `SHIELD:<amount>` to that
player. Missing shields return zero. The addon accepts only matching self
whisper replies to a recent request and never estimates from combat logs.
It polls at most every 250 ms, only while the shield tooltip is visible;
PlayerBots have no periodic update work. Replies older than one second are
not displayed as current, and missing support shows an explicit unavailable
message. This is a sampled server amount, not a prediction between replies.

This feature requires both the rebuilt server APK (restart the realm) and the
updated addon (`/reload` after copying). The shared MPQ's shield description
also removes inherited Divine Aegis/critical-heal wording without using a
static DBC value as the remaining absorption. Core aura packets and shield
gameplay are unchanged. Test topping up, absorbing damage and expiration in
the actual client; automated protocol and Lua tests do not prove live display.

### Glyph slot progression

The server patch `0019-glyph-slot-progression.patch` changes the first
major slot to level 10 and the second major slot to level 15 for all
classes. The first minor slot remains at 15, with the remaining slots
unchanged at 50, 70 and 80. The server checks both the enabled-slot mask
and the glyph-application level requirement. PlayerBots use the same
progression for automatic and manually selected glyphs.
The client also needs the normal
[`BygdokGlyphProgression` addon](../client-addons/BygdokGlyphProgression/BygdokGlyphProgression.toc),
which changes `SHOW_INSCRIPTION_LEVEL` from 15 to 10. Both the stock talent
tab and UIParent's glyph-opening functions use this global; changing only the
tab check leaves other entry points locked. The addon must be enabled for
each character. The server still determines which individual slots are usable.

An earlier MPQ replaced `Blizzard_TalentUI.lua`, which can cause a corrupt
Blizzard UI error on clients that verify the Blizzard addon. The shared MPQ
no longer overrides that file. `build_glyph_progression_patch.py` removes
only the exact known obsolete override (or leaves a patch with no override
unchanged), and rejects any different override rather than discarding it.
This replacement has not yet been confirmed in the affected client.

Run `scripts.tests.test_glyph_slot_progression` with `GLYPH_TEST_CORE`
pointing to the pinned core checkout and a C++17 compiler available to
verify every level and both server and bot thresholds. This does not replace
in-client or live-realm verification.

### Paladin seal training levels

The `0020-paladin-seal-levels.patch` core patch changes the server-side base
and spell levels for Seal of Light (20165) to 10 and Seal of Wisdom (20166)
to 14. `paladin_seal_level_requirements.sql` updates trainer requirements for
those two spell IDs and is replayable by the app and core updater. The shared
client patch changes the matching `Spell.dbc` fields; the merge tool is
`build_seal_level_patch.py`. No other seal is altered. Rebuild and install
both server and client artifacts together and test training on a live realm.

## Adding another glyph

1. Define the desired behavior and acquisition, class, level, slot type, and
   replacement-versus-stacking rules. Choose and document collision-free item,
   glyph property, application spell, and aura IDs. Check existing server
   tables, bundled modules, stock DBCs, and all relevant client custom patches.
2. Add behavior under the **existing** `mod-bygdok-glyphs` module. Register
   each script with `RegisterSpellScript`, call its registration function
   from `Addmod_bygdok_glyphsScripts`, and include the source in the module's
   CMake file. Add `spell_script_names` bindings that match the script names.
   Never rely on compiling a source alone to register its scripts.
3. Add world SQL for the application spell, passive aura, glyph property,
   item DBC and item template, and any needed `spell_proc` and script
   bindings. Use a suitable stock template and verify class, slot, effect,
   level, icon, and all relevant spell fields rather than blindly copying
   Wisdom's data. If a normal stock proc must be replaced, suppress it only
   when the new glyph is active, including after spec changes.
4. Add corresponding client `Spell.dbc`, `GlyphProperties.dbc`, and
   `Item.dbc` entries with the same IDs and player-facing name/description.
   Adapt or extend the generator to include **all** existing intended client
   changes, as described below. Keep original stock records unchanged.
5. Add focused tests for the new C++ behavior, loader registration, SQL
   replay/collisions, client records and archive round-trip; update this
   guide, the module README, and the wiki index when appropriate.
6. Build the APK and install it as an update; install the matching client
   patch separately. Verify applying, switching/removing, relogging, and
   combat on a running realm. Document actual tested outcomes and gaps.

### SQL bootstrap and updates: important

The Android app imports module `data/sql/db-world/base` files once per
module/database marker. AzerothCore's updater also discovers the module SQL;
it tracks update filenames and hashes and can reapply changed files. That
means a plain insert can succeed during app bootstrap and then fail on the
updater's second import, preventing worldserver startup. The Wisdom base SQL
checks key identity fields, inserts missing records, rejects detected
reserved-ID conflicts, and uses a transaction; it is deliberately replayable.
Its checks cover selected fields, not every possible semantic difference:
do not treat a partial match as proof that an arbitrary existing row is safe.

For future additions and changes, account for fresh installs, an already
marked module (whose base files may be skipped by app bootstrap), updater
history and hash settings, partially installed data, retries, and imported
backups. Use uniquely named, replay-safe migrations appropriate to the
existing core updater. Do not blindly overwrite, `REPLACE`, or delete
unrelated records; fail explicitly on collisions. Test against a disposable
database, including the actual startup/update path where possible. Do not
modify a user's live database or erase character data as a shortcut.

Backup import currently marks module bases installed. A backup from before
this module may need its world and character SQL applied or migrated before
starting worldserver. The module was formerly named `mod-glyph-of-wisdom`;
its renamed base marker is separate, so existing records must survive a
replay. Apply the original glyph world files before the Battle Healer upgrade,
and character migration before characters log in. Preserve original SQL
identities and verify updater behavior when planning future upgrades.

## Client patch and distribution

The shared patch location is `client-patches/enUS/patch-enUS-4.MPQ`. The
locally generated file contains client-derived data and may not be present
in another checkout; copy or generate it on the target device as appropriate.
Do not assume it has been committed, pushed, or installed. Do not distribute
client data without the necessary rights.

The generators preserve listed input entries, validate their expected inputs,
and refuse to overwrite an output. They emit whole `DBFilesClient/Spell.dbc`,
`GlyphProperties.dbc`, and `Item.dbc` files in an MPQ. They do not merge
multiple arbitrary MPQs or automatically include future changes. Client MPQs
replace whole DBC files, not individual rows: competing patches that contain
the same DBC can mask each other. Future glyphs and other custom client data
must be merged into the same effective DBCs, with all prior modifications
retained and collision checks in place. Do not overwrite another patch or
assume a different locale/client version is compatible.

The generator's `build_records` uses 234-field `Spell.dbc`, four-field
`GlyphProperties.dbc`, and eight-field `Item.dbc` records; its field indexes
are zero-based. For Wisdom, it clones aura 54940, changes spell proc fields
34/35 and effect fields 80/81/95/110, clears class-mask fields 122-130,
and clones application spell 55124 with glyph property at field 110. It
clones glyph property 199 with aura ID at field 1, and item 41109 with
the new item ID. Name and description strings are appended to the DBC
string block and referenced in the localized spell fields. These indexes and
template assumptions are specific to this 3.3.5a format and should be
validated against the inputs before adding another record.

To reproduce the current changes from stock **3.3.5a enUS** data, install
`mpyq==0.2.5`, then run each stage with new, unused output paths:

```powershell
python modules\mod-bygdok-glyphs\build_client_patch.py "C:\World of Warcraft\Data\enUS" "C:\Temp\glyph-1.MPQ"
python modules\mod-bygdok-glyphs\build_glyph_progression_patch.py "C:\World of Warcraft\Data\enUS" "C:\Temp\glyph-1.MPQ" "C:\Temp\glyph-2.MPQ"
python modules\mod-bygdok-glyphs\build_seal_level_patch.py "C:\Temp\glyph-2.MPQ" "C:\Temp\glyph-3.MPQ"
python modules\mod-bygdok-glyphs\build_divine_protector_patch.py "C:\Temp\glyph-3.MPQ" "C:\Temp\glyph-4.MPQ"
python modules\mod-bygdok-glyphs\build_battle_healer_patch.py "C:\Temp\glyph-4.MPQ" "C:\Temp\patch-enUS-4.MPQ"
```

This stock-based pipeline does not preserve unrelated custom changes; merge
those separately, starting from the actual shared patch when possible. Glyph
and seal stages are one-time migrations and reject incompatible or
already-applied records. The progression stage removes only the known old
UI override, and is safe on a patch without it. Back up inputs and compare
archive contents before replacing them.

The generator refuses to overwrite an existing output. Close the client and
copy the verified patch into its `Data\enUS` folder, without overwriting an
unrelated existing patch. Back up files first. Removing the patch while a
character still has a custom glyph can leave the client with an unknown
glyph ID; remove the glyph first. Also copy the complete
`client-addons/BygdokGlyphProgression` folder into the client's
`Interface/AddOns` directory and enable it on the character selection
screen. Rebuild and install the server APK
separately (`npm run build`, then `npm run deploy`); an APK update does not
install an MPQ into the WoW client.

## Verification and diagnosis

- `python -m unittest scripts.tests.test_glyph_of_wisdom -v` checks client
  records/MPQ and runs C++ tests if a compiler is available. Tests explicitly
  skip unavailable dependencies; a skipped test is not a pass. Run the
  `GlyphLogicTest` under WSL with a C++17 compiler for the proc and loader.
- `python -m unittest scripts.tests.test_glyph_combat_patch -v` compiles the
  patch conditions into a C++ matrix for threat, seal costs and
  player-controlled versus NPC critical hits. It is not a live combat test.
- SQL integration tests require `GLYPH_TEST_MYSQL`,
  `GLYPH_TEST_WORLD_SCHEMA` (the pinned core's `data/sql/base/db_world`),
  and optionally `GLYPH_TEST_MYSQL_ARGS` (JSON array of connection arguments).
  They create and drop temporary databases on the configured server. Use a
  dedicated disposable MariaDB instance, not the live realm. They cover
  duplicate application, missing data/retry, conflicts and rollback.
- `python -m unittest scripts.tests.test_stage_server_modules -v` checks the
  manifest and staging. Check the rebuilt APK contains the renamed module's
  SQL and that the worldserver includes the loader; build success alone does
  not prove actual gameplay.
- Test below maximum mana with the correct seal and active spec. Compare
  observed mana gained against each qualifying hit's damage; test auto
  attacks, melee abilities, crits, misses, absorbs, multiple targets,
  removal, relog/spec switching, other seals, and no glyph. Confirm the
  original glyph and normal seal still work.
- If an item applies but the effect seems absent, inspect active auras with
  the selected character and GM commands `.list auras id 900001` and
  `.list auras id 20166`. Check the installed server/client versions,
  `spell_dbc`, glyph property, `spell_proc`, `spell_script_names`, module
  registration, and worldserver startup logs. Seeing an item or glyph in
  the UI alone does not establish that the C++ proc ran.
- `Duplicate entry '900001'` during `glyph_of_wisdom.sql` was previously a
  double-import startup failure, not evidence of a native combat crash.
  Investigate real ID conflicts before repair; never assume every duplicate
  belongs to this module.
