# OmaXCompose

**Turn Compose-key sequences into the text you type often.** OmaXCompose is a native desktop editor for personal XCompose shortcuts on Omarchy. Keep email addresses, symbols, and phrases a few keystrokes away.

## Quick install

On Omarchy, run this from your regular user account with Git and Arch’s `base-devel` installed.

```sh
git clone https://github.com/dataforxyz/omaXCompose.git
cd omaXCompose
./install.sh
```

Open **OmaXCompose** from **Super+Space** or run `omaxcompose` in a terminal.

[Install, update, and uninstall details](#install-update-and-uninstall)

![OmaXCompose showing personal shortcuts and the selected shortcut's editor](docs/screenshot.png)

## Make your first shortcut

1. Choose **New shortcut**, click **Record sequence**, and press the keys that follow Compose. Compose is already included. Choose **Done** when you’re finished, or use **Add key** to pick keys from a list.
2. Enter what the shortcut should insert in **Output text**, then choose **Save shortcut**.
3. Choose **Apply now** to restart XCompose on Omarchy. Choose **Later** to keep editing and apply your saved changes together.

For example, set **Compose → Space → m** to insert an email address. If Caps Lock is your Compose key, press and release Caps Lock, then press Space and M to use the shortcut.

## Find and edit shortcuts

- **Search** by sequence, output, or both. A single space in **Keys** finds the Space key. In **Output**, it finds a literal space in the inserted text.
- **Edit** a personal shortcut by selecting its row. Click a key and press its replacement, or type directly in the output field. Open **More** to remove a key or enter raw names such as `Multi_key space m`.
- **Check conflicts** as you edit. Save checks the current file and rejects duplicate personal definitions and overlapping sequences. An exact match with an included shortcut warns you that saving creates a personal override.
- **Delete in bulk** by Ctrl-clicking individual rows or Shift-clicking a range, then choosing **Delete**. Shift-click **Delete** or press **Shift+Delete** to skip confirmation.
- **Browse sources** using **Personal**, **Omarchy**, **System**, and **All shortcuts**. Included definitions are read-only. Personal changes go to `$XCOMPOSEFILE` or `~/.XCompose`.

![Replacing a key in an existing shortcut](docs/edit-shortcut.png)

If a shortcut changes on disk while you’re editing it, OmaXCompose lets you review the disk version and decide whether to keep your draft. Use **Reload** to pick up changes made elsewhere.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| Ctrl+F | Focus search |
| Ctrl+N | Create a shortcut |
| Ctrl+S | Save or review the current draft |
| Enter | Focus the selected shortcut’s output when browsing the list |
| Shift+Up / Shift+Down | Extend the selection in the shortcut list |
| Delete | Confirm deletion of the selected personal shortcuts |
| Shift+Delete | Delete the selected personal shortcuts immediately |
| Backspace | Remove the last key while recording a sequence |
| Esc | Stop capture, cancel editing, or clear search |
| ? | Open keyboard help when browsing |
| Q | Quit when browsing outside a text field |

## Install, update, and uninstall

The installer builds an Arch package and adds OmaXCompose to the app launcher. It prompts for sudo to install dependencies and the package. The same installer works on Arch Linux.

To update an existing clone, run:

```sh
git pull --ff-only
./install.sh
```

To uninstall, run `sudo pacman -R omaxcompose`. Your Compose file stays on disk. [GitHub releases](https://github.com/dataforxyz/omaXCompose/releases)

## Build and test

The Qt Quick interface follows Omarchy’s accent color and window rounding. It uses libxkbcommon to validate key names and writes personal Compose changes atomically.

```sh
./bin/build
./build/omaxcompose
./bin/test
```

Build dependencies are listed in [pkgbuild/PKGBUILD](pkgbuild/PKGBUILD). The app is [MIT licensed](LICENSE).
