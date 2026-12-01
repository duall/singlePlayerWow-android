# Bug 03 – Auction House Is Empty CLOSED

## Description

The Auction House is not being populated with auctions despite `mod-ah-bot-plus` being installed.

No items are appearing when browsing the Auction House, suggesting that the module is either not generating auctions or that generated auctions are not being made available to players.

## Steps to reproduce

1. Start the worldserver with `mod-ah-bot-plus` installed.
2. Log in as a player.
3. Visit an Auction House.
4. Browse or search for available auctions.
5. Observe that no items are listed.

## Expected behaviour

The Auction House should be populated automatically by `mod-ah-bot-plus` in accordance with its configuration.

Available auctions should reflect the intended economy, item availability and progression restrictions of the server.

The module should maintain a healthy supply of auctions over time without requiring manual intervention.

## Actual behaviour

The Auction House is empty.

No items appear to be available for purchase, despite the presence of `mod-ah-bot-plus`.

The underlying cause has not yet been established.

## Investigation requirements

- Verify that `mod-ah-bot-plus` is correctly compiled, installed, enabled and initialised.
- Review the module configuration and verify that auction generation is enabled.
- Review worldserver startup logs and module-specific logging for errors or warnings.
- Verify that all required database migrations have been applied.
- Establish whether auctions are being generated and persisted in the database.
- Verify whether generated auctions are correctly loaded and made available through the Auction House interface.
- Investigate auction generation intervals, population thresholds, item eligibility filters and auction expiration handling.
- Investigate auction ownership, faction restrictions and Auction House identifiers.
- Investigate potential compatibility issues with `mod-individual-progression`, particularly progression-based item eligibility restrictions.
- Investigate potential conflicts with PlayerBots or other installed modules that interact with the Auction House.
- Compare the installed implementation against the upstream `mod-ah-bot-plus` implementation.
- Add temporary diagnostic logging where required.

## Acceptance criteria

- The underlying root cause is identified and documented.
- `mod-ah-bot-plus` successfully generates auctions in accordance with its configuration.
- Generated auctions are visible and purchasable through the Auction House interface.
- Auction population is maintained over time without manual intervention.
- Expired and purchased auctions are replenished in accordance with the module's intended behaviour.
- Auction availability respects applicable Individual Progression restrictions.
- Auction House functionality remains compatible with PlayerBots and other installed modules.
- Auction generation and replenishment continue functioning following a worldserver restart.
- No unrelated functionality is adversely affected.
- Relevant findings, configuration requirements and implementation changes are documented in the Wiki.

## Constraints

Do not assume that `mod-ah-bot-plus` itself is defective without supporting evidence.

Do not manually populate the Auction House as a workaround for failed automated auction generation.

Do not bypass Individual Progression restrictions to resolve auction population issues.

Preserve the existing economic model and pricing configuration unless changes are necessary to resolve the underlying defect.

Do not introduce unrelated changes to auction pricing, item distribution or economic balancing as part of this work item.

Prioritise identifying and resolving the underlying cause rather than masking the symptoms.

### User Acceptance Testing
- Items are correctly apperaing on the auction house.