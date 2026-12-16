# hyprland-screenshot

A Hyprland-native screenshot tool featuring a **zero-freeze compositor plugin (`hyprselect`)** so website dropdowns, autocomplete menus, `:hover` tooltips, right-click menus, and playing videos stay completely live and open while you drag your selection.

AUR: https://aur.archlinux.org/packages/hyprland-screenshot

## Features

- **Zero-freeze live area selection (`hyprselect` plugin for Hyprland 0.57+):**
  - Intercepts pointer motion, clicks, scroll, and `Esc` inside Hyprland's `EventBus` before clients receive `wl_pointer::leave` / `wl_keyboard::leave`.
  - Draws the dim overlay + selection border directly in Hyprland's native render pass (`RENDER_LAST_MOMENT`), automatically hidden from `grim` / screenshare frames (`m_renderingCapture`).
  - Waits one clean `RENDER_POST` frame on affected monitors before delivering coordinates to `grim`.
  - Cancel anytime with `Esc` or right-click.
- **Automatic fallback (`wayfreeze` + `slurp`):** If the `hyprselect` plugin isn't loaded (or `--no-plugin` is passed), automatically falls back to `wayfreeze` + `slurp`.
- **Cursor-aware monitor capture (`-m monitor`):** Matches `hyprctl cursorpos -j` against monitor bounds (immune to Hyprland's dynamic monitor IDs, negative monitor coordinates, scaling, and rotation).
- **Window (`-m window`)** and **All monitors (`-m all`)** modes, notifications with actions, clipboard copy, and shutter sound.

## Installation

### 1. Install CLI package (AUR)

```bash
yay -S hyprland-screenshot
```

### 2. Enable the zero-freeze `hyprselect` Hyprland plugin (`hyprpm`)

```bash
hyprpm update
hyprpm add https://github.com/M-Maciej/hyprland-screenshot
hyprpm enable hyprselect
hyprpm reload
```

Verify it is active (should print `pong`):

```bash
hyprctl hyprselect ping
```

Add to your `hyprland.lua` autostart so the plugin reloads on login:

```lua
hl.exec_cmd("hyprpm reload -n")
```
