# Realm-wide progression

The existing Individual Progression module supports an optional realm-wide
mode. Bygdok's bundled settings enable it at stage 0; the module's upstream-style
`.dist` default remains individual mode. The settings are in Mods under
Individual Progression:

```ini
IndividualProgression.Enable = 1
IndividualProgression.RealmWideProgression = 1
IndividualProgression.RealmProgressionStage = 0
```

Set the stage to an integer from 0 to 18 and restart the worldserver to apply
either realm-wide setting. Configuration reload does not change them. Invalid
stage values are rejected by the app and out-of-range values fail server
startup. With realm-wide mode disabled, the original per-character behavior
and group restrictions remain in effect. Disabling the module does not undo
its world SQL.

The stage is the **last completed milestone**, not the next boss to kill.
It is the authoritative value for progression checks, account creation,
PlayerBots and Dungeon Finder integration; account exclusions and the individual
progression limit do not override it. Boss kills, achievements, quests, custom
triggers, starting settings and the individual progression GM command cannot
advance a character while the mode is enabled. Progression-based invite and
group-accept checks are bypassed. Existing non-progression restrictions,
including attunements and the world's configured maximum level, still apply.

On login each character's existing progression setting is synchronized to the
realm value. The module's hidden progression quest flags 66001–66018 are
synchronized too, including when lowering a stage; other quests, achievements,
levels, equipment and character data are not reset. These flags are set
directly without occupying quest-log slots or granting quest rewards. Existing
character settings require `EnablePlayerSettings = 1` in worldserver.conf;
the module's default `SimpleConfigOverride` also enables it. Existing
characters above a newly lowered level cap are not delevelled or forcibly
relocated. Take a backup before enabling this mode or lowering a stage:
synchronization overwrites individual progression and removes later hidden
flags. Disabling realm mode later resumes individual progression from the
synchronized value; it does not restore each character's former stage.
Characters not logged in are synchronized when they next log in.

King Varian Wrynn remains hidden until stage 13 while the module is enabled,
except for players in GM mode. His normal quest and combat script is retained.
The bundled module database update installs this visibility condition for both
new and existing realms; rebuilding and restarting the server is required.

The overview shows the **active era** rather than the completed milestone.
When the server is running it uses the installed runtime config; otherwise it
shows the saved config for the next start. No artwork is bundled for later TBC
or Wrath eras, so those show their label without a misleading image.

| Stage | Last completed | Overview active era |
|---:|---|---|
| 0 | None | Molten Core |
| 1 | Molten Core | Blackwing Lair and Onyxia |
| 2 | Onyxia | Blackwing Lair and Onyxia |
| 3 | Blackwing Lair | Ahn'Qiraj War Effort |
| 4 | Pre-AQ | Ahn'Qiraj War |
| 5 | AQ War | Ahn'Qiraj |
| 6 | Ahn'Qiraj | Naxxramas |
| 7 | Naxxramas 40 | The Dark Portal |
| 8 | Pre-TBC | Karazhan |
| 9 | TBC tier 1 | Serpentshrine Cavern and Tempest Keep |
| 10 | TBC tier 2 | Hyjal Summit and Black Temple |
| 11 | TBC tier 3 | Zul'Aman |
| 12 | TBC tier 4 | Sunwell Plateau |
| 13 | TBC tier 5 | Wrath: Naxxramas, Eye of Eternity and Obsidian Sanctum |
| 14 | Wrath tier 1 | Ulduar |
| 15 | Wrath tier 2 | Trial of the Crusader |
| 16 | Wrath tier 3 | Icecrown Citadel |
| 17 | Wrath tier 4 | Ruby Sanctum |
| 18 | Wrath tier 5 | Wrath completed |

These are display labels for the module's existing progression states; they
do not introduce new stages or change the module's individual encounter rules.

## Auction House Bot level restriction

When Individual Progression and realm-wide mode are enabled, the Auction House
Bot excludes new listings whose `RequiredLevel` exceeds the lower of the
configured `MaxPlayerLevel` and the active expansion's level cap: 60 for
stages 0–7, 70 for stages 8–12 and 80 for stages 13–18. This follows the
same expansion boundaries as Dungeon Finder Expansion. An item-level
exception does not override this requirement. With Individual Progression
disabled or in per-character mode, the bot's previous filtering is unchanged.
The bot refreshes its candidate list when the effective cap changes.

This is a **level restriction, not a complete progression classification**:
items with a low or zero required level can still belong to later expansions
or raid tiers. Neither item level nor required level identifies an item's
release tier reliably, and Individual Progression does not provide an item
tier catalog. Existing auctions, including those with bids and listings from
players or Playerbots, are not cancelled or hidden; existing bot listings
remain until they sell or expire. Rebuild and deploy the server runtime and
restart it to apply the change. Tier-specific filtering and in-game validation
remain outstanding.

The Android unit tests and progression/grouping harnesses cover configuration,
era mapping and synchronization. The Android native server also builds against
the pinned core with PlayerBots and Dungeon Finder Expansion. An in-game
transition and invite check on an installed realm has not yet been performed.

## Judgement spell identities and power scaling

Individual Progression's power adjustment also installs aura 89505, a
percentage all-effects spell modifier. Some stock Paladin dummy effects encode
spell IDs rather than numeric damage or healing. Reading those effects after
caster modifiers corrupts the identity: at -6%, Command's Judgement ID 20425
becomes 19199 (Tea with Sugar), and Righteousness's 20187 becomes 18975
(Summon Ice Totem). These are deterministic ID calculations, not intended
Judgement of Wisdom or custom-glyph procs.

[Core patch 0032](../patches/azerothcore-android/0032-judgement-unmodified-spell-identities.patch)
reads the seal's Judgement identity and Judgement of Command's downstream
identity from `SpellEffectInfo::CalcValue()` without a caster. This preserves
DBC decoding but excludes caster modifiers from the IDs. All three Judgements
share the selector. Actual damage/healing scaling, Wisdom's normal mana proc
20268, and the custom glyph stance requirements remain unchanged. No tuning
setting, SQL migration or client MPQ change is needed; rebuild and install the
server runtime.

The old selector's Tea/ice-totem results and the fixed identity chain are covered
by [regression tests](../scripts/tests/test_judgement_spell_identity.py).
The patch was applied/reversed against the pinned core, and the complete
patched Paladin translation unit compiled with the Android build configuration.
Related glyph regressions pass. Deployment and in-game retesting remain
outstanding; the older ice-totem session's exact seal/aura state is unverified.
Other scripts also use identity-valued effects, but no other class's failure
has been reproduced or fixed by this targeted patch. See
[Bug 02](../todo/bugs/bug-02-judgement-of-wisdom-proccing-random-spells.md)
for the trace and remaining acceptance checks.
