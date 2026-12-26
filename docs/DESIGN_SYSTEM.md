# WinBridge Design System v1.0

**Brand Concept:** *Aero-to-Modern Bridge*  
**Author:** Ervin (2026) | **License:** MIT

WinBridge bridges **Windows 7 SP1 / Windows 8.1** to **Windows 10 / 11** without bloat, browser runtimes, or `System32` patching. Its visual language combines **clean desktop utility clarity** (inspired by **Bottles / GNOME Libadwaita**) with WinBridge's own **Deep Anthracite + Electric Teal / Emerald** identity.

---

## 1. Brand Identity & Logo

- **Primary Vector Logo:** [`assets/brand/winbridge-logo.svg`](../assets/brand/winbridge-logo.svg)
- **Windows App Icon (Multi-Resolution `.ico`):** [`assets/brand/winbridge.ico`](../assets/brand/winbridge.ico) (`16, 24, 32, 48, 64, 128, 256 px`)
- **High-Res Brand Mark:** [`assets/brand/winbridge-logo.png`](../assets/brand/winbridge-logo.png)
- **Native DPI-Independent Renderer:** `WinBridgeDS::DrawWinBridgeLogo()` in [`include/winbridge/wb_design_tokens.h`](../include/winbridge/wb_design_tokens.h)

### Logo Anatomy
1. **Deep Anthracite Squircle (`#262A32` → `#13161B`)** with a subtle luminous teal rim.
2. **4 Perspective Glass Window Panes:** Cool Aero Sky-Blue panes on the left (Windows 7 / 8.1) transitioning to Electric Teal / Emerald panes on the right (Windows 10 / 11).
3. **Luminous Bridge Arch:** A bold, sharp arch sweeping cleanly across the four panes from left to right — representing WinBridge's zero-patch runtime translation layer.

### Clearspace & Minimum Sizes
- Minimum display size: `16 × 16 px` (tray/titlebar), `24–32 px` (headerbar), `56–72 px` (hero/about).
- Always keep at least `12%` breathing room around the squircle edge.

---

## 2. Color Tokens (Dark Anthracite)

Defined canonically in [`include/winbridge/wb_design_tokens.h`](../include/winbridge/wb_design_tokens.h).

| Role | Token | Hex | Usage |
|------|-------|-----|-------|
| **Window Canvas** | `WindowBg` | `#1C1E22` | Main app background canvas |
| **Headerbar** | `HeaderBg` | `#21242A` | Top 52px Bottles-style headerbar |
| **Card Surface** | `CardSurface` | `#282C34` | Grouped preference & action cards (`12px` radius) |
| **Card Row Hover** | `CardHover` | `#30353E` | Interactive row hover state |
| **Inset Well** | `InputWell` | `#17191D` | Inputs, search box, `.wblog` output well |
| **Modal Sheet** | `ModalSheet` | `#22252B` | Centered floating Create Profile dialog |
| **Primary Brand Accent** | `BrandTeal` | `#14B8A6` | Primary CTA (`Run Executable...`), active toggles, active chips |
| **Brand Hover** | `BrandTealHover` | `#2DD4BF` | Hover state for primary buttons |
| **Secondary / Verified** | `BrandEmerald` | `#10B981` | Active IFEO badge, PASS status, compatibility ≥ 95% |
| **Aero Bridge Tint** | `BrandSky` | `#38BDF8` | Win7/8.1 info badges, OS-Delta indicators |
| **Warning** | `Warning` | `#F59E0B` | Partial compatibility, missing optional exports |
| **Danger** | `Danger` | `#EF4444` | Delete profile, missing critical imports |
| **Text Primary** | `TextPrimary` | `#F3F5F8` | Headings, row titles (`13.8:1` contrast) |
| **Text Secondary** | `TextSecondary` | `#A3ABB8` | Subtitles, metadata (`6.9:1` contrast) |
| **Text Muted** | `TextMuted` | `#727A88` | Section labels, hints |
| **Text On Accent** | `TextOnAccent` | `#0B1816` | High-contrast dark ink on Teal CTA pills |

---

## 3. Structural Layout Grammar (Bottles / Libadwaita Pattern)

WinBridge Manager deliberately avoids cluttered sidebars, music-player bottom bars, or WinForms tab strips:

1. **Compact Native Window:** `880 × 690 px` default (`720 × 560 px` min), centered single-column content clamped to `640 px` max width.
2. **Unified 52px Headerbar:**
   - **Left:** `+` Create Profile button on top-level views; `<` Back pill on detail & sub-pages.
   - **Center:** 2-tab pill switcher (`Profiles` | `Library`) on top-level views; centered bold page title on drill-down pages.
   - **Right:** Inline Search toggle (`🔍`), Overflow Menu (`≡` — Language `TR/EN`, PE Scanner, System & 2026 Certs, Setup Wizard, About), and crisp window controls.
3. **Grouped Rounded Cards (`12px` radius, `1px` 7% white hairline):**
   - Stacked list rows (`56px` height) separated by `1px` 6% white hairlines.
   - Profile Detail Hero: App emblem + bold title + metadata line + large **Electric Teal `#14B8A6`** primary pill **`▶ Run Executable...`** + adjacent circular quick-action buttons.
   - Drill-down `Options` rows with right `>` chevrons (`Settings`, `Shims & Forwarders`, `PE Dependency Scanner`, `System, Driver & 2026 Certs`).
4. **Floating Create Profile Modal Sheet:**
   - Top action bar (`Cancel` left, bold title center, teal `Create` right) + clean grouped form fields (`Executable`, `Profile Name`, `Environment`, `Target Windows`, `IFEO Auto-Inject`).

---

## 4. Typography & Native Rendering Rules

- **Font Stack:** `Segoe UI` (native on Windows 7, 8.1, 10, 11 — zero external font downloads) and `Consolas` for PE exports, paths, and `.wblog` traces.
- **Scale:**
  - Hero Title: `20 pt Bold`
  - Page / Header Title: `11 pt Bold`
  - Section Label: `9 pt Bold` (uppercase muted or crisp title-case)
  - Row Title: `10 pt SemiBold/Bold`
  - Row Subtitle / Metadata: `8.5 pt Regular`
  - Monospace Log / Export: `8.5 pt Consolas`
- **Performance Target:** 100% native C++20 + double-buffered GDI+ (`WinBridgeMgr.exe < 450 KB`), zero WebView2/Electron, `< 15 MB` RAM on Windows 7 SP1 & Windows 8.1.
