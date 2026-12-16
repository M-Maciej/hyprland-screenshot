# hyprland-screenshot

A Hyprland-native screenshot tool with a **built-in zero-freeze compositor plugin (`hyprselect`)** so website dropdowns, autocomplete menus, `:hover` tooltips, right-click menus, and playing videos stay completely live and open while you drag your selection.

AUR: https://aur.archlinux.org/packages/hyprland-screenshot

## Features

- **Zero-freeze live area selection (`hyprselect` plugin, compiled & auto-loaded automatically):**
  - Built against your installed `/usr/include/hyprland` headers during `yay -S hyprland-screenshot` and installed to `/usr/lib/hyprland-screenshot/hyprselect.so`.
  - Auto-loaded on first area capture (no `hyprland.lua` edits or `hyprpm` required; opt out with `--no-plugin`).
  - Intercepts pointer motion, clicks, scroll, and `Esc` inside Hyprland's `EventBus` before clients receive `wl_pointer::leave` / `wl_keyboard::leave`.
  - Draws the dim cutout + selection border natively inside `RENDER_LAST_MOMENT`, hidden from `grim` / screenshare frames (`m_renderingCapture`).
  - Cancel anytime with `Esc` or right-click.
- **Automatic fallback (`wayfreeze` + `slurp`):** If Hyprland is updated before you rebuild `hyprland-screenshot` (ABI mismatch), `hyprselect` load failure is cached once per session and screenshots seamlessly fall back to `wayfreeze` + `slurp`.
- **Cursor-aware monitor capture (`-m monitor`):** Matches `hyprctl cursorpos -j` against monitor bounds (immune to Hyprland's dynamic monitor IDs, negative coordinates, scaling, and rotation).
- **Window (`-m window`)** and **All monitors (`-m all`)** modes, notifications with actions, clipboard copy, and shutter sound.

## Installation

```bash
yay -S hyprland-screenshot
```

That's it—no `hyprpm` or `hyprland.lua` changes required.

*(After a major Hyprland update, rebuild the plugin with `yay -S --rebuild hyprland-screenshot`; until then, screenshots automatically fall back to `wayfreeze + slurp`.)*

### Optional: `hyprpm` installation

If you prefer managing the plugin via `hyprpm`:

```bash
sudo pacman -S hyprpm
hyprpm update
hyprpm add https://github.com/M-Maciej/hyprland-screenshot
hyprpm enable hyprselect
hyprpm reload
```
