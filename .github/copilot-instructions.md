# Repository guidance

## Before making changes

- Start with the [wiki index](../wiki/README.md) and read all documentation relevant to the task.
- Inspect existing implementations before modifying or extending functionality.
- Follow established architecture, patterns and conventions. Reuse existing implementations wherever practical.
- Do not assume functionality is missing or incomplete without verifying the repository.

## Backlog and work items

- The `todo/` directory at the repository root contains outstanding bugs and planned features.
- Bug reports are maintained in `todo/bug/`.
- Feature specifications are maintained in `todo/feature/`.
- Follow the established naming convention:
  - `bug-NN-short-description.md`
  - `feature-NN-short-description.md`
- Each file represents an independent work item and may contain requirements, diagnostic information, implementation constraints and acceptance criteria.
- When instructed to implement a work item, read the entire file and all relevant wiki documentation before making changes.
- Treat the requirements and acceptance criteria within the work item as the intended scope of implementation.
- Investigate and resolve the underlying causes of bugs rather than implementing superficial workarounds.
- Consider whether identified defects affect other modules or systems.
- Do not implement unrelated backlog items without explicit instruction.
- Record newly discovered, unrelated defects as separate bug reports rather than expanding the scope of the current work item.
- Update the work item with implementation details, verification results and any outstanding issues.
- Do not mark a work item as complete until its acceptance criteria have been satisfied and verified.
- Do not delete work items without explicit approval.

## Implementation

- Preserve existing functionality unless changes are explicitly requested.
- Keep changes focused on the requested scope.
- Consider compatibility with existing modules, systems and client modifications.
- Do not overwrite, remove or regenerate existing client patches without first inspecting and preserving their contents.
- Distinguish between implemented, tested and unverified functionality. Do not claim successful verification without evidence.

## Build guidance

- When a user needs to build, name the exact command and scope: full `npm run build`, server-only `npm run build:server`, or APK-only `npm run build:apk`. See the [build guide](../README.md#get-a-build).
- A server-only build does not produce an APK; to deploy its changes, follow it with `npm run build:apk` and `npm run deploy`. APK-only uses existing native runtimes and cannot compile server changes. Use the full build when other native components such as Ollama also need rebuilding or their runtimes are missing.

## Individual Progression and gameplay scaling

- Treat `mod-individual-progression` as a foundational component of the repository's gameplay architecture, not an optional or isolated module.
- Consider the interaction with Individual Progression when implementing, modifying, balancing or investigating any gameplay functionality.
- Inspect the actual Individual Progression implementation and configuration to understand applicable scaling rules, progression restrictions and modifications to native AzerothCore behaviour.
- Do not assume that native WotLK spell values, calculations or behaviours remain unchanged at earlier progression tiers.
- Trace how Individual Progression modifies relevant values throughout their execution lifecycle, including spell calculation, aura application, proc handling and triggered spell execution.
- Distinguish between scalable numerical magnitudes and values that represent identifiers, discrete quantities or structural game mechanics.
- Do not apply numerical scaling to values representing spell IDs, item IDs, creature IDs, effect indices, bitmasks, enumerations, talent group counts or other non-scalable parameters.
- Determine the semantic purpose of a spell effect value before applying or consuming a scaled value. The numerical data type alone does not establish whether a value is appropriate for scaling.
- Prefer explicit identification of scalable effects over indiscriminate scaling or reactive exclusion of individual problematic spells.
- Ensure custom functionality participates in progression scaling where appropriate and does not inadvertently bypass, duplicate or compound existing scaling.
- Do not introduce compensatory modifiers solely to offset reduced effectiveness observed at earlier progression tiers.
- Unless explicitly specified otherwise, use unscaled WotLK mechanics as the baseline when balancing custom gameplay functionality, then assess its effectiveness across earlier progression tiers.
- Consider the impact of character level, available abilities, talents, equipment, progression tier and applicable scaling modifiers when assessing gameplay balance.
- Do not treat observed performance at a single progression tier as representative of performance across all progression tiers.
- Where practical, verify gameplay changes across representative Vanilla, TBC and WotLK progression tiers, including the final unscaled progression state.
- When investigating unexpected gameplay behaviour, explicitly consider Individual Progression scaling as a potential contributing factor before attributing the behaviour to native AzerothCore, custom implementations or other modules.
- Where a scaling-related defect is identified, consider whether the underlying mechanism affects other spells, classes, items or game systems.
- Document relevant scaling interactions, balancing assumptions, progression-specific behaviour and verification results in the wiki.
- Record any progression tiers or scaling scenarios that have not been verified. Do not imply compatibility across all progression tiers without supporting evidence.

## Custom glyphs and client patches

- Before modifying custom glyphs or shared client DBC patches, read the [custom glyph implementation guide](../wiki/custom-glyphs.md).
- Inspect the existing Glyph of Wisdom implementation as the reference for new custom glyphs.
- Reuse established item, spell, DBC, server-side and client patch conventions.
- Preserve all existing custom glyphs and shared client patch contents.
- Ensure new glyphs integrate with the native WotLK 3.3.5a glyph interface.
- Evaluate custom glyph functionality against the Individual Progression and gameplay scaling requirements above.
- Consider how custom glyphs interact with existing spell scaling, resource management, talents, equipment and abilities unlocked at later progression tiers.
- Ensure custom glyphs do not become disproportionately powerful as progression-related scaling reductions are removed.
- Distinguish intended glyph functionality from unintended behaviour introduced by progression scaling, incorrect spell resolution or interactions with other modules.
- Document the intended balance, progression interactions and known limitations of each custom glyph.

## Documentation

- Treat the wiki as the authoritative technical documentation for the repository.
- Treat the backlog as the authoritative record of outstanding work, not as documentation of currently implemented functionality.
- Update relevant wiki pages whenever implementation, configuration, dependencies, APIs, UI/UX, build processes or verification status changes.
- Update examples when the associated functionality changes.
- Document new features, significant architectural decisions, implementation details and testing procedures.
- Keep the [wiki index](../wiki/README.md) current when pages are added, removed or reorganised.
- Ensure documentation accurately distinguishes between planned, implemented and verified functionality.
- When working or discussing a bug or feature that has an associated markdown file, ensure that the file is updated to reflect the current status, relevant details and any changes made during implementation or verification.