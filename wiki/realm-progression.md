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

The Android unit tests and progression/grouping harnesses cover configuration,
era mapping and synchronization. The Android native server also builds against
the pinned core with PlayerBots and Dungeon Finder Expansion. An in-game
transition and invite check on an installed realm has not yet been performed.
