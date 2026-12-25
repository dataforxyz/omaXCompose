# OmaXCompose

**Turn Compose-key sequences into the text you type often.** OmaXCompose is a native desktop editor for personal XCompose shortcuts on Omarchy. Keep email addresses, symbols, and phrases a few keystrokes away.

## Quick install

On Omarchy Quattro, run this from your regular user account with Arch’s `base-devel` installed.

```sh
omarchy plugin add https://github.com/dataforxyz/omaXCompose.git &&
  "$HOME/.config/omarchy/plugins/omaxcompose/install.sh"
```

Choose **No** if Omarchy asks whether to enable the plugin. The second command builds and installs the desktop app. Open it with **Super+Space** or run `omaxcompose` in a terminal.

The tray icon is off by default. Turn it on or off in **Settings → Show tray icon**. This requires the Omarchy plugin. Updates preserve your current choice.

[Install, update, and uninstall details](#install-update-and-uninstall)

![OmaXCompose showing personal shortcuts and the selected shortcut's editor](docs/screenshot.png)

## Make your first shortcut

1. Choose **New shortcut**, click **Record sequence**, and press the keys that follow Compose. Compose is already included. Choose **Done** when you’re finished, or use **Add key** to pick keys from a list.
2. Enter what the shortcut should insert in **Output text**, then choose **Save shortcut**.
3. Choose **Apply now** to restart XCompose on Omarchy. Choose **Later** to keep editing and apply your saved changes together.

Open **Settings** to enable **Autosave shortcuts**, **Automatically apply saved changes**, or both. Autosave waits for a pause, even if you switch windows, and leaves conflicting drafts for you to review. Automatic apply restarts XCompose after a successful save or deletion on Omarchy.

If a save or deletion fails, the app shows the reason and logs it without the shortcut's output. To read the log, run `journalctl --user _COMM=omaxcompose`.

For example, set **Compose → Space → m** to insert an email address. If Caps Lock is your Compose key, press and release Caps Lock, then press Space and M to use the shortcut.

If you press Compose while recording the first key, OmaXCompose asks whether you meant to use Compose twice. Press Compose again to confirm, or press the next key to keep recording with one Compose key.

## Find and edit shortcuts

- **Search** by sequence, output, or both. A single space in **Keys** finds the Space key. In **Output**, it finds a literal space in the inserted text.
- **Edit** a personal shortcut by selecting its row. Click a key and press its replacement, or type directly in the output field. Open **More** to remove a key or enter raw names such as `Multi_key space m`.
- **Check conflicts** as you edit. Save checks the current file and rejects duplicate personal definitions and overlapping sequences. An exact match with an included shortcut warns you that saving creates a personal override.
- **Delete in bulk** by Ctrl-clicking individual rows or Shift-clicking a range, then choosing **Delete**. Shift-click **Delete** or press **Shift+Delete** to skip confirmation.
- **Browse sources** using **Personal**, **Omarchy**, **System**, and **All shortcuts**. Included definitions are read-only. Personal changes go to `$XCOMPOSEFILE` or `~/.XCompose`.

![Replacing a key in an existing shortcut](docs/edit-shortcut.png)

If a shortcut changes on disk while you’re editing it, OmaXCompose lets you review the disk version and decide whether to keep your draft. Use **Reload** to pick up changes made elsewhere.

In a narrow tiled window, click a row to open its details and use **Back to list** to browse again. Wide windows show the list and editor side by side.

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

To update the plugin and rebuild the app, run:

```sh
omarchy plugin update omaxcompose &&
  "$HOME/.config/omarchy/plugins/omaxcompose/install.sh"
```

To install the desktop app manually on Omarchy or Arch Linux, run:

```sh
git clone https://github.com/dataforxyz/omaXCompose.git
cd omaXCompose
./install.sh
```

The installer builds an Arch package and adds OmaXCompose to the app launcher. It prompts for sudo to install dependencies and the package.

To update an existing clone, run:

```sh
git pull --ff-only
./install.sh
```

To uninstall the plugin, run `omarchy plugin remove omaxcompose`. To uninstall the app, run `sudo pacman -R omaxcompose`. Your Compose file stays on disk. [GitHub releases](https://github.com/dataforxyz/omaXCompose/releases)

## Build and test

The Qt Quick interface follows Omarchy’s accent color and window rounding. It uses libxkbcommon to validate key names and writes personal Compose changes atomically.

```sh
./bin/build
./build/omaxcompose
./bin/test
```

Build dependencies are listed in [pkgbuild/PKGBUILD](pkgbuild/PKGBUILD). The app is [MIT licensed](LICENSE).
