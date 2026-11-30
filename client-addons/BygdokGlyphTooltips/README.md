# Bygdok Glyph Tooltips

Copy this entire folder into your 3.3.5a client's `Interface/AddOns` folder.
Restart the client and enable **Bygdok Glyph Tooltips** at character selection.
The Seal tooltip changes need no additional server rebuild or MPQ modification.
The remaining shield amount requires the matching updated server module/APK.

With the corresponding glyph equipped in the active specialization:

- Seal of Righteousness (20154 and 21084) shows Divine Protector's threat,
  shield, NPC crit immunity and cleave effects.
- Seal of Light (20165) shows Battle Healer's group healing effect.
- Seal of Wisdom (20166) shows Battle Healer's mana restoration effect.
- Spell tooltips show **0 Mana** for the affected seals.
- Your **Divine Protector Shield** buff tooltip shows **Absorbs X damage**,
  using the server's actual remaining absorption, not the shield cap or an
  estimate from combat logs.

While the shield tooltip is visible, the addon requests your shield amount
through self-only addon whispers at most four times per second. It stops
requesting when the tooltip is hidden. Replies update the tooltip as the shield
is consumed, replenished or removed. Values older than one second are replaced
with an explicit unavailable message; old servers cannot supply the amount.
No messages are sent to other players, and PlayerBots do not poll.

Install the rebuilt server APK and restart the realm for shield amount support,
then `/reload` after updating this addon. The updated shared MPQ also removes
the shield's inherited Divine Aegis wording, but dynamic amounts require this
addon and the server response.

The addon adjusts the standard spell tooltips and the player's Seal buff
tooltips. Removing a glyph or switching specialization restores the original
text, including on an open tooltip. Other units' buff tooltips and unrelated
spells are untouched. Custom tooltip addons that replace Blizzard's tooltip
methods or formatting may require separate compatibility work.

This is display-only: the actual mana cost, healing, shield, threat and cleave
still depend on the matching server implementation. An updated tooltip does
not prove the server mechanics are active. English descriptions match the
currently supported enUS client.

Run `python -m unittest scripts.tests.test_glyph_tooltips -v` with `lupa`
installed to execute the conditional display tests in Lua 5.1. Verify the
spellbook, action bar, chat spell links and buff tooltips in the actual client,
including glyph removal and specialization switching.
