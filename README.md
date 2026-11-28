# OmaXCompose

![OmaXCompose showing a selected personal shortcut and its output](docs/screenshot.png)

OmaXCompose is a desktop editor for personal XCompose shortcuts on Omarchy. Search by key sequence or output, inspect shortcuts from included files, and create, edit, or delete your own.

## Manage shortcuts

- Choose **New shortcut** to add a sequence. Enter space-separated XCompose key names such as `Multi_key space m`, then enter the text you want it to insert.
- Select a personal shortcut to see its full output, then choose **Edit** or **Delete**. Deletion asks for confirmation.
- Use **Omarchy**, **System**, or **All shortcuts** to browse definitions in included files. Edits are saved to your personal file, selected by `$XCOMPOSEFILE` or `~/.XCompose`.
- After saving a change, run `omarchy restart xcompose` on Omarchy to apply it to input applications. Use **Reload** in OmaXCompose to pick up changes made elsewhere.

`Multi_key` is the Compose key. On Omarchy with Caps Lock configured as Compose, press and release Caps Lock, then press Space and M to type the example shortcut.

![Editing the key sequence and output of a personal shortcut](docs/edit-shortcut.png)

![Confirmation before deleting a personal shortcut](docs/delete-shortcut.png)

## Install

On Omarchy or Arch Linux, with Git and `base-devel` installed, run:

```sh
git clone https://github.com/dataforxyz/omaXCompose.git
cd omaXCompose
./bin/install
```

The installer uses `makepkg` to build the Arch package and prompts for sudo to install dependencies and the package. Open **OmaXCompose** from the Omarchy app launcher (`Super+Space`) or run `omaxcompose` from a terminal.

To try it without installing the package, run `bin/build` and then `build/omaxcompose` once the dependencies listed in `pkgbuild/PKGBUILD` are available. Run `bin/test` to check parsing and edits.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| Ctrl+F | Search |
| Ctrl+N | Create a shortcut |
| Ctrl+S | Save the current shortcut |
| Escape | Clear search, cancel editing, or close a dialog |
| ? | Show keyboard shortcuts while browsing |
| Q | Quit when search is not focused |

The app follows the active Omarchy accent and window rounding.
