# Dungeon Finder Expansion

Bygdok vendors `mod-lfg-expansion` at the revision in
[`modules/manifest.json`](../modules/manifest.json). Builds stage the local
source together with PlayerBots and Individual Progression. The local
adaptation shares Individual Progression's account-exclusion check with the
module; it does not change the exclusion rules.

The Android Mods screen exposes **Dungeon Finder Expansion**. Its defaults come
from [`mod_lfg_expansion.conf.dist`](../modules/mod-lfg-expansion/conf/mod_lfg_expansion.conf.dist),
are enabled by default, and can be edited in the app. PlayerBots is optional:
disabling it does not turn off player dungeon restrictions. Restart the realm
after changing module settings.

## Behavior

- For a group, a later-expansion random dungeon is swapped down to the lowest
  player expansion. The dropdown can still display the client-provided later
  expansion before queueing. Specific later-expansion dungeons are locked.
- Individual Progression supplies the tier for included accounts. Excluded
  accounts and accounts without active Individual Progression use their level.
  The module uses level as a floor even for included accounts.
- Matched random bots are limited by the players' expansion: level 60 for
  Classic, 70 for TBC, and no expansion cap for WotLK by default. Player-invited
  bots and seasonal queues have exceptions. Guildmates are not treated as
  random bots unless their accounts are in the PlayerBots random-account list.
- `LfgExpansion.BotLock` controls the random-bot rule; `BotTier` chooses the
  lowest or highest player tier for mixed groups. `ClassicMaxLevel` and
  `TbcMaxLevel` set the boundaries. The full settings and rule details are in
  the [module README](../modules/mod-lfg-expansion/README.md).
- With Dungeon Finder Expansion enabled, PlayerBots uses progression-aligned
  **normal random** queue brackets: Classic **15-60**, TBC **61-70**, and
  WotLK **71-80** by default. `ClassicMaxLevel` and `TbcMaxLevel` also supply
  these boundaries. This fixes level 59-60 bots being rejected by the stock
  Classic 15-58 category, and level 69-70 bots by the stock TBC 59-68 category.
  Heroic categories, seasonal queues and specific dungeon requirements are
  unchanged. Core dungeon locks still filter the expanded random pool.
- These are bot selection brackets, not a client dropdown patch or a new
  restriction on progression-unlocked players. A level-60 player who has
  unlocked TBC can still use the existing TBC queue behavior. Disabling
  Dungeon Finder Expansion restores the stock bot random-category ranges.

Do not also install `mod-rdf-expansion`: it globally changes random queues
and can conflict with this per-group selection. The old project configuration
file alone does not install that module.

## PlayerBots role stability

Random-bot maintenance is paused while a bot has an active LFG state, so idle
randomization and teleport refreshes cannot change its queued level or spec.
When accepting a proposal, bots still refresh supplies, repair, and restore
health/power, but do not reset or rebuild talents. Combat strategies are then
rebuilt from the preserved spec. Ordinary non-LFG refreshes retain their
existing talent-refresh behavior and equipment/spec-persistence settings.

Previously, a refresh after matching could invalidate the queued role. In
particular, the talent builder can reroll a level-20 feral bear into a cat.
Feral alone does not imply a tank: the bear talent setup selects tank behavior,
whereas the cat setup selects damage behavior; Arms warriors queue as damage.
This fix prevents role changes during matching, rather than converting damage
bots into tanks after the group forms. An already affected group should requeue
after installing the rebuilt server.

## Verification

The rule tests cover expansion boundaries, queue swaps, locks, bot proposal
decisions and normal random bot brackets (including disabled/custom settings
and unchanged heroic categories). The app tests cover saved settings and runtime deployment.
These do not replace an in-game check: after rebuilding and installing the
server, verify the `LfgExpansion` startup log reports both integrations,
queue a Classic-progression level 60 for Random Burning Crusade and confirm the
queue changes to Random Classic, then check specific TBC locks and matched bot
levels. Also test TBC/WotLK progression and a manually invited guildmate. Live
behavior and phone performance have not been verified by this documentation.

With a C++17 compiler available, run:

```sh
python3 -m unittest \
  scripts.tests.test_lfg_role_stability \
  scripts.tests.test_lfg_proposal_response \
  scripts.tests.test_lfg_expansion -v
```

The role-stability tests exercise the actual
refresh and maintenance methods, and the proposal test checks that acceptance
does not request a talent refresh. For an in-game regression check, queue as
healer with random bots (including a level-20 bear tank), confirm the tank role,
spec and bear combat behavior survive acceptance, and leave bots queued long
enough for their normal maintenance timers to expire. These checks require a
rebuilt server; live tank behavior has not yet been verified.
