# hyprland-screenshot

A fast, flexible screenshot tool for Hyprland using `grim`, `slurp`, `wayfreeze`, `wl-copy`, and `hyprctl`.

AUR: https://aur.archlinux.org/packages/hyprland-screenshot

## Features

- **Frozen area selection (`-m area`)** — freezes all monitors with `wayfreeze` before `slurp` steals focus so website dropdowns, autocomplete menus, tooltips, and context menus stay open while selecting. Pass `--no-freeze` to disable freezing.
- **Cursor-aware monitor capture (`-m monitor`)** — matches `hyprctl cursorpos -j` against monitor bounds (safe across Hyprland's dynamic monitor IDs, negative monitor coordinates, scaling, and rotation).
- **Window (`-m window`)** and **All monitors (`-m all`)** modes.
- Notifications with preview + `Open Image` / `Show Folder` actions, clipboard copy, shutter sound, quiet mode, and custom filenames.

## Recommended Hyprland 0.57+ (`hyprland.lua`) Layer Rules

Disable fade animations on `selection` (`slurp`) and `wayfreeze` so the selection overlay never leaves a fade tint in captured screenshots:

```lua
for _, ns in ipairs({ "selection", "wayfreeze" }) do
    hl.layer_rule({
        name    = "no-anim-" .. ns,
        match   = { namespace = ns },
        no_anim = true,
    })
end
```

## Installation

```bash
yay -S hyprland-screenshot
```

(`wayfreeze` is pulled automatically as a dependency.)
