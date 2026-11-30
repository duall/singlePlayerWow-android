# Repository guidance

## Before making changes

- Start with the [wiki index](../wiki/README.md) and read all documentation relevant to the task.
- Inspect existing implementations before modifying or extending functionality.
- Follow established architecture, patterns and conventions. Reuse existing implementations wherever practical.
- Do not assume functionality is missing or incomplete without verifying the repository.

## Implementation

- Preserve existing functionality unless changes are explicitly requested.
- Keep changes focused on the requested scope.
- Consider compatibility with existing modules, systems and client modifications.
- Do not overwrite, remove or regenerate existing client patches without first inspecting and preserving their contents.
- Distinguish between implemented, tested and unverified functionality. Do not claim successful verification without evidence.

## Custom glyphs and client patches

- Before modifying custom glyphs or shared client DBC patches, read the [custom glyph implementation guide](../wiki/custom-glyphs.md).
- Inspect the existing Glyph of Wisdom implementation as the reference for new custom glyphs.
- Reuse established item, spell, DBC, server-side and client patch conventions.
- Preserve all existing custom glyphs and shared client patch contents.
- Ensure new glyphs integrate with the native WotLK 3.3.5a glyph interface.

## Documentation

- Treat the wiki as the authoritative technical documentation for the repository.
- Update relevant wiki pages whenever implementation, configuration, dependencies, APIs, UI/UX, build processes or verification status changes.
- Update examples when the associated functionality changes.
- Document new features, significant architectural decisions, implementation details and testing procedures.
- Keep the [wiki index](../wiki/README.md) current when pages are added, removed or reorganised.
- Ensure documentation accurately distinguishes between planned, implemented and verified functionality.