# Noza Design System — Master Specification (macOS Native)

> Generated with **UI/UX Pro Max** design intelligence and calibrated for **Noza v1.0** (Native C++20 / Qt 6 QML desktop messenger for macOS & Windows).
> Aesthetic Direction: **Linear / Raycast / Telegram macOS / Arc** — Minimalist Swiss-inspired desktop utility, neutral obsidian/alabaster elevation surfaces, crisp 1px hairline borders, Indigo–Violet (`#5B5CE6`) brand accent, WCAG AA ≥ 4.5:1 contrast.

---

## 1. Visual Identity & Color Architecture

### Brand Accent
- **Primary Light:** `#5B5CE6` (Hover `#4B4CD4`, Tonal `#EEF0FF`, Tonal Text `#4338CA`)
- **Primary Dark:** `#6D6EF2` (Hover `#8183F8`, Tonal `#23244A`, Tonal Text `#B4B6FF`)
- **Semantic Status:**
  - Success: `#16A34A` (Light) / `#34D399` (Dark)
  - Danger / Badge: `#E11D48` (Light) / `#F43F5E` (Dark)
  - Warning: `#D97706` (Light) / `#FBBF24` (Dark)

### Surface Elevation Hierarchy

| Layer | Light Mode (`Noza Light`) | Dark Mode (`Noza Dark`) | Usage |
| :--- | :--- | :--- | :--- |
| **Navigation Rail** | `#F2F3F7` | `#0C0D10` | Left primary icon rail (neutral macOS vibrancy tone) |
| **Chat Canvas** | `#FAFBFD` → `#F4F6FA` | `#101116` → `#13141B` | Message timeline backdrop |
| **Sidebar / Surface** | `#FAFAFC` | `#14151B` | Conversation list, primary chrome |
| **Card / Inset** | `#FFFFFF` | `#1A1C23` | Settings cards, grouped sections, incoming bubbles |
| **Elevated Surface** | `#FFFFFF` | `#1F222B` | Modals, Command Palette, Popups, Context Menus |
| **Input Fill** | `#EFF1F5` (Hover `#E6E9F0`) | `#181A21` (Hover `#21242E`) | Search bars, text fields, composer |
| **Hairline Border** | `rgba(15, 23, 42, 0.08)` | `rgba(255, 255, 255, 0.09)` | Crisp 1px panel/card/popup dividers |
| **Primary Text** | `#0F172A` (>15:1) | `#F4F5F8` (>15:1) | Headings, messages, labels |
| **Secondary Text** | `#525B6B` (>5.8:1) | `#98A0B3` (>6.2:1) | Timestamps, subtitles, metadata |
| **Bubble (Mine)** | `#EAEBFF` | `#252754` | Outgoing messages (Indigo-tinted) |
| **Bubble (Their)** | `#FFFFFF` | `#1C1E27` | Incoming messages |

---

## 2. Typography & Font System

- **macOS Native Font:** `.AppleSystemUIFont` (SF Pro Text/Display) supported natively for "Follow system" (`:desktop`).
- **Bundled UI Default:** **Inter Variable** (`assets/fonts/Inter-Variable.ttf`, OFL) with **Be Vietnam Pro** fallback for crisp Vietnamese & Latin diacritics across macOS & Windows.
- **Bundled Mono Font:** **JetBrains Mono Variable** (`assets/fonts/JetBrainsMono-Variable.ttf`, OFL) exposed via `Theme.fontMonoFamily` (`ZText { mono: true }`) for keyboard shortcuts (`⌘K`), tabular timestamps, unread counters, and technical badges.
- **Type Scale (`Theme.qml`):**
  - `fontMicro`: `10px` (badges, kbd hints)
  - `fontTiny`: `11px` (timestamps, status pills)
  - `fontCaption`: `12px` (captions, helper hints)
  - `fontSmall`: `13px` (secondary UI, sidebar previews, menu shortcuts)
  - `fontBody`: `14px` (default UI body, buttons, inputs, menu rows)
  - `fontBodyLarge`: `15px` (message text default, prominent list titles)
  - `fontSubtitle`: `16px` (section headers)
  - `fontTitle`: `16px` SemiBold (modal/panel titles)
  - `fontTitleLarge`: `18px` SemiBold (view headers)
  - `fontHeadline`: `20px` Bold
  - `fontHero`: `24px` Bold
  - `fontDisplay`: `28px` Bold

---

## 3. Spacing, Corner Radius & Motion

### 4px / 8px Spacing Rhythm (`Theme.qml`)
- `spacingTiny`: `4px`
- `spacingSmall`: `8px`
- `spacingMedium`: `12px`
- `spacingLarge`: `20px`
- `spacingXLarge`: `24px`

### Calibrated macOS Corner Radii
- `roundness` multiplier: `0.75` (Subtle) | `1.0` (Standard — macOS Native default) | `1.35` (Round)
- `radiusSmall`: `corner(8)` — buttons, inputs, menu items, toolbar icon buttons
- `radiusMedium`: `corner(12)` — cards, popups, conversation rows, notification toasts
- `radiusLarge`: `corner(16)` — modals, dialogs, Command Palette
- `bubbleRadius`: `corner(14)` / `bubbleJoinRadius`: `corner(5)` — Telegram macOS / iMessage proportions

### Motion Tokens (GPU-only, zero blur overhead, Reduced Motion aware)
- `animInstant`: `90ms` (`OutCubic`) — tactile press scale (`0.96–0.99`), popup exit
- `animFast`: `130ms` (`OutCubic`) — hover, switch, button, popup enter/scale
- `animNormal`: `190ms` (`OutCubic`) — modal fade/scale, Command Palette, composer height, focus ring
- `animSlow`: `250ms` (`OutCubic`) — floating notification card entrance
- `animSpring`: `260ms` (`OutBack`) — unread badges, jump-to-bottom button
- `ThemeManager.reducedMotion`: collapses all motion durations to `0ms` and disables continuous pulses.

---

## 4. Accessibility & Interaction Rules (UI/UX Pro Max)
1. **WCAG AA Contrast:** ≥ 4.5:1 for all primary & secondary text in both Light and Dark modes; ≥ 3:1 for icons and control borders.
2. **Visible Keyboard Focus:** Consistent Indigo focus ring (`ThemeManager.focusRingColor`) on buttons, inputs, switches, checkboxes, and icon buttons.
3. **Stable Press States:** Smooth color & subtle scale (`0.97–0.98`) without layout shifts.
4. **Crisp Borders in Both Modes:** 1px hairline borders on elevated popups, cards, and modals so surfaces never blend into the dark canvas.
