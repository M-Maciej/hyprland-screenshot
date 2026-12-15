# hyprland-screenshot

A fast, flexible screenshot tool for Hyprland using `grim`, `slurp`, `wayfreeze` (optional), `wl-copy`, and `hyprctl`.

AUR: https://aur.archlinux.org/packages/hyprland-screenshot

## Features

- **Frozen area selection (`-m area`)** — freezes the screen before `slurp` steals focus so website dropdowns, autocomplete menus, tooltips, and context menus stay open.
  - Uses `wayfreeze` when installed (visually freezes all monitors while you drag).
  - Falls back to pre-capturing with `grim` and cropping via `magick`/`ffmpeg` if `wayfreeze` is not installed.
  - Pass `--no-freeze` to disable freezing.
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
sudo pacman -S grim slurp wl-clipboard jq libnotify libcanberra xdg-utils imagemagick
yay -S wayfreeze-git   # recommended for visual screen freeze while selecting

git clone https://github.com/M-Maciej/hyprland-screenshot.git
cd hyprland-screenshot
makepkg -si
```
