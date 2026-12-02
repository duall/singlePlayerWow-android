# Bug 07 – Seal tooltips are wrong when using glyphs CLOSED

## Description

When Glyph of the Battle Healer is equipped and Seal of Light is active, the
player's Seal of Light buff tooltip should describe the modified Battle Healer
behavior instead of the stock Wrath of the Lich King effect.

The Glyph of the Battle Healer item tooltip also needs the updated client
description. That text comes from the shared client patch, whereas the active
Seal buff tooltip is replaced by the optional Bygdok Glyph Tooltips addon.
These are separate client surfaces and need separate validation.

## Steps to reproduce

1. Install the updated shared client patch and enable Bygdok Glyph Tooltips.
2. Equip Glyph of the Battle Healer and activate Seal of Light.
3. Hover the Glyph item and the player's Seal of Light buff.

## Expected behaviour

- The Glyph item describes its current Battle Healer behavior, not obsolete
  Seal of Wisdom behavior.
- The player's Seal of Light buff describes the conditional Battle Healer
  effects while the glyph is equipped.
- Removing the glyph restores the stock Seal buff description.

## Actual behaviour reported

Initially both tooltips were wrong:

- The Glyph item still described the old Seal of Light / Seal of Wisdom effects.
- The Seal of Light buff still said, “Melee attacks have a chance to heal you.”

After installing the updated shared client patch, the user confirmed the Glyph
item tooltip was updated, but the Seal buff tooltip still showed the stock
text, even after updating the addon.

The addon was confirmed loaded in-game (`IsAddOnLoaded` returned `1`). The
user's glyph socket output then showed the equipped glyph spell ID, `900001`,
in the third `GetGlyphSocketInfo` return value, with the rune texture path in
the fourth return value.

## Investigation and fix

The addon checked the fourth return value of `GetGlyphSocketInfo` as if it
were the glyph spell ID. In the user's 3.3.5a client, that return value is the
icon texture path, so the active glyph was not recognized by the socket check.
The test mock had the same mistaken return ordering and therefore did not
reveal the bug.

Updated `client-addons/BygdokGlyphTooltips/BygdokGlyphTooltips.lua` to read the
third return value as the glyph spell ID. Updated
`scripts/tests/test_glyph_tooltips.py` so the mock supplies glyph ID 900001 in
the third slot and the rune texture path in the fourth. The addon already
checks player glyph auras as a fallback; the corrected socket lookup now
matches the in-game API output supplied by the user.

The current Seal buff description is addon-generated display text. It
describes the 50% damage reduction, 50% increased healing, additional
lowest-health group heal, replacement of Seal of Light's normal proc, free
offensive Paladin spells, and the associated Art of War behavior. This is
display-only and does not change server mechanics.

## Verification

- `python -m unittest scripts.tests.test_glyph_tooltips -v` passed after
  updating the mock to mirror the client's return ordering.
- `git diff --check` passed.
- User confirmed the updated Glyph item description appears after installing
  the shared client patch.
- Pending: copy the corrected addon into the live client's
  `Interface\AddOns\BygdokGlyphTooltips` folder, `/reload`, and verify that
  the player's Seal of Light buff now displays the Battle Healer description.
  Also verify removing the glyph restores the original text. The regression
  test mocks the addon hooks and cannot substitute for this in-client check.

## Relationship to conditional-tooltip feature

The backlog feature `feature-07-conditional-spell-tooltips.md` proposes a
reusable framework for conditional descriptions across custom glyphs,
talents, specializations, and class mechanics. This reported Seal of Light
failure is a concrete acceptance case for that feature, but the feature is
broader than this bug. The addon already attempted this specific replacement;
the immediate bug was the glyph socket return-value mismatch. Keep this bug
open until the corrected addon is verified in the actual client. The broader
feature can then address reusable coverage for future conditional tooltips.

## User Acceptance Testing

Updated addon copied over and can confirm the Seal of Light tooltip is now showing the updated Glyph of the Battle Healer effects. Marking as closed.