# Feature 04 – UI Overhaul 2

## Objective

Further refine the Bygdok Eternal Android application's visual identity to establish a cohesive, immersive World of Warcraft aesthetic.

The application should feel like a natural extension of the game rather than a modern administrative interface with Warcraft-themed assets applied to it.

## Requirements

### Gold Text Style

- Implement a reusable gold text style that reproduces the approved Photoshop design.
- Apply the gradient relative to the rendered text bounds.
- Implement the inner glow using proper masked Hard Light compositing.
- Add a Color Burn drop shadow centred horizontally with a slight downward offset, and a raised bevel matching the supplied visual reference.
- Ensure the style supports dynamic text and configurable font sizes.
- Centralise the styling so that it can be reused throughout the application.

#### Gradient Overlay

| Property | Value |
|---|---|
| Blend Mode | Normal |
| Opacity | 100% |
| Direction | Bottom to top |

| Colour | Location |
|---|---|
| #BD711F | 19% |
| #F6D765 | 69% |
| #F7E286 | 100% |

#### Inner Glow

| Property | Value |
|---|---|
| Blend Mode | Hard Light |
| Opacity | 46% |
| Colour | #F0E8C9 |
| Size | 3px at the 47px reference font size; scale proportionally at other font sizes (`3px × rendered font size / 47px`) |
| Range | 10% |
| Source | Edge |

The 10% Range is Photoshop's contour-range parameter, not 10% of the element's dimensions. Approximate it with a steeper, smooth opacity falloff while retaining the specified glow size, colour, opacity and choke. It should produce a harder, more defined glow with a sharper opacity transition and no binary thresholded edge mask.

The inner glow must blend into the underlying gold gradient. It must not be simulated using a solid stroke or white outline.

### Typography

- Adopt a more appropriate font that aligns with the World of Warcraft aesthetic.
- Bundle and use Asul for gold title text.
- Apply the new gold text style to application titles and appropriate headings.
- Establish a consistent typography hierarchy throughout the application.
- Ensure body text remains readable and distinguishable from headings.

### Content Containers

- Implement a reusable content container with an appropriate decorative border and background.
- Draw visual inspiration from the original World of Warcraft interface.
- Ensure containers accommodate dynamic content and different screen sizes.
- Maintain consistent padding and spacing.
- Avoid excessive nesting of containers and decorative borders.

### Server Status Indicators

- Redesign the four server status indicators on the dashboard.
- Replace the existing generic status lights with visually and lore-appropriate indicators.
- Explore Warcraft-inspired elements such as gemstones, magical runes or enchanted lights.
- Ensure each indicator's operational state remains immediately recognisable.
- Support Online, Offline and Starting states.
- Choose a visually distinct implementation for each state; Starting should use a subtle pulse or other clear transitional treatment while remaining distinct from Online and Offline.
- Preserve the existing underlying server status functionality.

### Interface Simplification

- Remove unnecessary titles, subtitles and descriptive text.
- Avoid explaining functionality that is already self-evident through the interface.
- Remove redundant labels and repeated information.
- Remove the `CONSOLE` title on the Console screen.
- Remove the `MODS` title, all descriptive text for mods, and any redundant supporting copy on the Mods screen.
- Remove the `CONFIG` title and descriptive text from menu items on the Config screen.
- Reduce visual clutter and improve the overall use of screen space.
- Retain essential information required to understand and operate the application.

### Buttons and UI Controls

- Redesign buttons and interactive controls to align with the World of Warcraft aesthetic.
- Establish reusable styles for buttons, toggles, dropdowns, input fields and other interactive components.
- Use appropriate textures, borders, colours and typography.
- Ensure normal, pressed, selected and disabled states are visually distinguishable.
- Avoid modern Material Design styling where it conflicts with the application's visual identity.

## Design Principles

- The interface should feel like an extension of World of Warcraft 3.3.5a.
- Visual styling should take inspiration from the original game rather than modern retail World of Warcraft.
- Decorative elements should complement functionality rather than introduce unnecessary visual complexity.
- Reusable components and centralised styling should be prioritised over screen-specific implementations.
- Existing functionality must be preserved.
- The approved Photoshop design is the source of truth for the gold text style.

## Implementation Progress

The UI overhaul is in progress. The following describes the current iteration,
not final acceptance of the visual design or all application screens.

### Implemented

- Bundled Asul regular and bold fonts and added shared typography and a reusable
  gold-text component.
- Applied the gold-text component to the enlarged top-bar title, the current
  tier label, server-control label and Config subpage banners. It currently uses
  a gold gradient, a centred, slightly downward Color Burn shadow and
  directional edge highlights and shading for a beveled appearance.
- Replaced the top-bar B placeholder with `icon.png`, removed the top-bar Config
  icon, and extended `bg_topbar.png` into the top safe area while keeping the
  icon and title clear of insets. Config remains in the bottom navigation.
- Placed the four dashboard status indicators on `bg_status.png`, with
  responsive gem sizes. Component names remain visible; state text is omitted
  visually but retained in screen-reader descriptions. Starting pulses.
- Added an empty `bg_perfmon.png` panel below the server controls. The status
  and performance artwork uses the existing silhouette-based drop shadows.
- Removed the Console, Mods and top-level Config banners and Config menu
  descriptions, and reduced explanatory text on the Mods screen.
- Updated the Android dashboard section of the project Wiki.

### Remaining and Validation

- Implement the specified soft, masked Hard Light inner glow. The current
  directional edge highlight is a bevel approximation, not the specified glow.
  Verify gradient placement against rendered text bounds and the reference.
- Review application-wide typography, containers, controls and simplification;
  shared styling and the specified control states are not yet complete across
  all screens.
- Check the latest layout and gold effect on-device at different screen sizes
  and font scales, including cutouts and temporarily visible system bars.
  Confirm status states remain distinguishable without visible state text.
- The debug APK has been rebuilt and the server-control unit tests have passed
  during this iteration. These checks do not establish visual matching or
  verify all existing application functionality.

## Acceptance Criteria

- [x] A reusable gold text style has been implemented (the specified inner glow remains outstanding).
- [ ] Gold text visually matches the approved Photoshop design.
- [ ] Application titles use the new gold text style.
- [ ] Appropriate typography is used consistently throughout the application.
- [ ] A reusable content container border and background have been implemented.
- [ ] The four dashboard server status indicators are visually and lore appropriate.
- [ ] Unnecessary titles, subtitles and descriptive text have been removed.
- [ ] Buttons and interactive controls align with the World of Warcraft aesthetic.
- [ ] Interactive control states remain clearly distinguishable.
- [ ] Styling is centralised and reusable throughout the application.
- [ ] Existing application functionality remains unaffected.
- [x] Relevant Wiki documentation has been updated or added to reflect the as-built implementation.