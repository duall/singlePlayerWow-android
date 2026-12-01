# Bygdok Enchanting (experimental)

This original module is being developed independently of NPC enchanting
modules. Its progression mapping is deliberately an allowlist: a spell not
explicitly classified is unavailable, even when Individual Progression is
disabled or the account is excluded.

The initial Classic-stage entries are 7418, 7420, 7454, 7457, 7745, 7748,
7779, 7861, and 7863: the original early-game enchants Minor Health (bracer),
Minor Health (chest), Minor Resistance (cloak), Minor Stamina (bracer), Minor
Impact (two-handed weapon), Lesser Health (chest), Minor Agility (bracer),
Lesser Fire Resistance (cloak), and Minor Stamina (boots).
Their spell IDs and names appear in the original [0.5.3 data for
7418](https://db.thealphaproject.eu/?action=show_spell&id=7418),
[7420](https://db.thealphaproject.eu/?action=show_spell&id=7420),
[7454](https://db.thealphaproject.eu/?action=show_spell&id=7454),
[7457](https://db.thealphaproject.eu/?action=show_spell&id=7457),
[7745](https://db.thealphaproject.eu/?action=show_spell&id=7745),
[7748](https://db.thealphaproject.eu/?action=show_spell&id=7748),
[7779](https://db.thealphaproject.eu/?action=show_spell&id=7779),
[7861](https://db.thealphaproject.eu/?action=show_spell&id=7861),
and [7863](https://db.thealphaproject.eu/?action=show_spell&id=7863).
Classic-era evidence includes [7418](https://classicdb.com/?spell=7418),
[7420](https://keldurn.com/en/classic/db/spell/7420-enchant-chest-minor-health),
[7454](https://wowclassicdb.com/spell/7454),
[7748](https://www.wowhead.com/classic/spell=7748/enchant-chest-lesser-health),
[7861](https://www.wowhead.com/classic/spell=7861/enchant-cloak-lesser-fire-resistance),
and the repository's
[apprentice and journeyman trainer data](../mod-individual-progression/sql/world/base/professions.sql)
for all of these except 7418. Alpha data alone is not proof of release
availability; it is considered alongside Classic trainer evidence.
Other recipes remain unavailable until independently reviewed for their
earliest progression stage. Trainer rank, character level, and reagent level
are not substitutes for that review.

At stage 8, Outland and its instances become available. Two formulas
available there in the first TBC content phase are:

- 27975, Major Spellpower: a Blade's Edge Mountains drop
  ([spell and source](https://www.wowhead.com/tbc/spell=27975/enchant-weapon-major-spellpower)).
- 34010, Major Healing: sold by the Sha'tar quartermaster; reputation is
  required to acquire the formula, not to receive the enchantment
  ([spell](https://www.wowhead.com/tbc/spell=34010/enchant-weapon-major-healing),
  [formula](https://www.wowhead.com/tbc/item=28281/formula-enchant-weapon-major-healing)).

Reviewed raid formulas use the stage at which the raid becomes available,
not the stage reached after completing it:

- 27984, Mongoose: Moroes in Karazhan, stage 8
  ([spell and source](https://www.wowhead.com/tbc/spell=27984/enchant-weapon-mongoose)).
- 27981, Sunfire, and 27982, Soulfrost: Karazhan, stage 8
  ([Sunfire spell and source](https://www.wowhead.com/tbc/spell=27981/enchant-weapon-sunfire),
  [Soulfrost spell](https://www.wowhead.com/tbc/spell=27982/enchant-weapon-soulfrost),
  [Soulfrost formula](https://www.wowhead.com/tbc/item=22561/formula-enchant-weapon-soulfrost)).
- 42974, Executioner: Zul'Aman, stage 11
  ([spell](https://www.wowhead.com/tbc/spell=42974/enchant-weapon-executioner),
  [formula](https://www.wowhead.com/tbc/item=33307/formula-enchant-weapon-executioner)).
- 64441, Blade Ward: Ulduar, stage 14
  ([spell](https://www.wowhead.com/wotlk/spell=64441/enchant-weapon-blade-ward),
  [formula](https://www.wowhead.com/wotlk/item=46027/formula-enchant-weapon-blade-ward)).
- 64579, Blood Draining: Ulduar, stage 14
  ([spell](https://www.wowhead.com/wotlk/spell=64579/enchant-weapon-blood-draining),
  [formula](https://www.wowhead.com/wotlk/item=46348/formula-enchant-weapon-blood-draining)).

When enabled, Enchanting trainers offer a paginated equipment and enchantment
menu. Customers can provide all materials and pay the service fee, or pay
the fee plus the vendor sell value of the materials with a configurable markup.
Prices are calculated in copper and shown in gold, silver and copper. Neither
option uses auction prices or requires the AH bot. The service rechecks progression,
equipment, the existing enchantment, money, materials and price at purchase.
It does not train or advance the customer's profession.

Item names use their native quality colours and indicate any existing permanent
enchantment. Enchantment choices include the game's enchantment description
when available; some descriptions identify an effect by name rather than
explaining its full proc. Required materials and quantities appear beside the
player-supplied payment option and in the confirmation.

Set `BygdokEnchanting.Enable = 1` in `mod_bygdok_enchanting.conf` to opt in;
it defaults to disabled. The pricing defaults are:

```ini
EnchanterNPC.ServiceMarkup = 1.30
EnchanterNPC.MaterialMarkup = 300.0
EnchanterNPC.ReagentFallbackPrice = 1
```

The fee is the trainer's `MoneyCost`, or the formula item's `BuyPrice` when
there is no trainer source, multiplied by the service markup. Trainer sources
take precedence even if their cost is zero. When there are multiple sources
of the same kind, the lowest nonzero cost is used. Missing or zero acquisition
prices exclude the recipe and are logged at startup. Each trainer-supplied
reagent is priced from its item `SellPrice` and required quantity; the sum is
multiplied by the material markup and added to the fee. A zero sell price uses
`ReagentFallbackPrice` copper per item instead, before applying the markup.
The fallback must be a positive integer no greater than 2147483647. Missing item
templates, invalid fallback configuration for a zero-priced item, and price
overflow disable the trainer-supplied option rather than charging nothing.

This is a substantial limitation with the pinned core's base data: Strange
Dust (10940), Large Prismatic Shards (22449) and Abyss Crystals (34057), among
other enchanting materials, all have zero `SellPrice`, so the fallback affects
many Classic, TBC and Wrath enchants. For example, spell 7420 has a 50-copper trainer
cost and a 65-copper fee; one Strange Dust adds 300 copper at the defaults.
Formula items 22561 (Soulfrost) and 46027 (Blade Ward) each have a
60,000-copper `BuyPrice`, giving a 78,000-copper fee at the default markup;
their associated enchanting materials include zero-sell-price items. Installed
world database overrides can change these values.

Multipliers must be positive decimals no greater than 2147483647, with at most
six digits after the decimal point. The fee and the total material charge are
each rounded up to the next copper after multiplication; the latter is rounded
once after summing all reagent values. Prices exceeding 2147483647 copper or
invalid configuration disable the affected option instead of wrapping or
charging zero. The module reads the effective unscaled trainer and item
template data and the spell's reagent data, without progression-based economic
multipliers. Other installed SQL or spell overrides can change those inputs.
Restart the realm after changing the enable setting so existing trainers'
gossip flags are refreshed.
Only seventeen historically reviewed recipes are currently mapped, so this is not a
replacement for a complete profession service. Disenchanting is not available.
The existing NPC enchanter is neither disabled nor removed.
