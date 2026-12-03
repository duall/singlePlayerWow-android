# Bygdok Transmog Tips

Copy this folder into your WoW 3.3.5a client's `Interface/AddOns` directory,
enable it, and reload the client. Disable or remove the old `transmogTip`
addon to prevent duplicate or incorrect labels. The optional Transmog UI
addon can remain enabled.

The addon asks the updated Transmog Plus realm for the hovered item's actual
account-wide collection status. It displays **New Appearance** only for an
eligible item not yet collected. It uses item template IDs, matching the
realm's collection; items sharing a model are not necessarily interchangeable.
Equipping an item does not independently change the tooltip's state.

No collection is saved on the client. The latest server-confirmed status is
briefly retained in memory so tooltip rebuilds do not make the label flash.
Tooltips are rechecked every three seconds while open, and new acquisitions
immediately update an open tooltip. Rebuilds share the same pending request
and do not send more than one query per item every three seconds. Cached
statuses expire after eight seconds and are cleared on entering the world.
Queries are self-only addon whispers. If the realm is unavailable, the module
is disabled, or the server has not been updated, the tooltip shows
**Appearance status unavailable** instead of guessing after five seconds.
The server module must be rebuilt and installed for this addon to work.

This addon does not provide the legacy `TransmogTipList` saved variable used
by some MogIt installations. Such integrations require a separate migration.
