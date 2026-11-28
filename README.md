# OmaXCompose

![OmaXCompose with example shortcuts](docs/screenshot.png)

A small Omarchy desktop viewer for XCompose shortcuts. Search your personal shortcuts, Omarchy's defaults, or all inherited system sequences. It reads `$XCOMPOSEFILE` or `~/.XCompose` and follows included files; it does not edit them.

The key names in the list are pressed in order. On Omarchy with Caps Lock configured as the Compose key, `Caps → Space → m` means press and release Caps Lock, then Space, then M.

## Install

On Omarchy or Arch Linux, with Git and `base-devel` installed, run:

```sh
git clone https://github.com/dataforxyz/omaXCompose.git
cd omaXCompose
./bin/install
```

The installer uses `makepkg` to build the Arch package and prompts for sudo to install dependencies and the package. Open **OmaXCompose** from the Omarchy app launcher (`Super+Space`) or run `omaxcompose` from a terminal.

To try it without installing the package, run `bin/build` and then `build/omaxcompose` once the dependencies listed in `pkgbuild/PKGBUILD` are available. Run `bin/test` to check the parser.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| Ctrl+F | Search |
| Escape | Clear the search or close help |
| ? | Show shortcut help when search is not focused |
| Q | Quit when search is not focused |

The app follows the active Omarchy accent and window rounding. After changing a compose file elsewhere, use Reload to refresh the list. Omarchy’s `omarchy restart xcompose` applies compose-file changes to input applications.
