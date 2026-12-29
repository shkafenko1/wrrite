# wrrite

A lightweight plain-text editor for Linux, built with C and GTK 4. Bind
`wrrite` to a desktop shortcut, press it to jot something down, then press
it again to hide the window. Even after you quit, your tabs and unsaved
drafts are there when you come back.

## Install

### 1. Install the build dependencies

On Ubuntu or Debian, run the following in a terminal.

```sh
sudo apt update
sudo apt install build-essential pkg-config libgtk-4-dev libglib2.0-dev meson ninja-build python3 python3-gi gir1.2-rsvg-2.0
```

On other distributions, install a C17 compiler, the development packages for
GTK 4.6+ and GLib 2.72+, Python 3, Meson, Ninja and pkg-config. PyGObject and
librsvg are optional and let the build pre-render the icons.

### 2. Build and install wrrite

From the repository root, copy and run this command. It installs the editor,
its icon and an application menu entry for your user account.

```sh
meson setup build --buildtype=release --prefix="$HOME/.local" &&
meson compile -C build &&
meson install -C build
```

Launch **wrrite** from your applications menu or run `wrrite` in a terminal.
On first launch, choose where to save new files.

If your desktop can't find the command, make sure `$HOME/.local/bin` is on
your login session's `PATH`. You can always launch the installed editor
directly with `~/.local/bin/wrrite`.

### 3. Set a desktop shortcut

In your desktop's keyboard settings, add a custom shortcut and assign it
a key combination you like. For the command, paste the **output** of this
line so the shortcut uses the full path to the installed editor.

```sh
realpath ~/.local/bin/wrrite
```

The first press opens the editor. Subsequent presses hide and show the
same window. To open files directly, run `wrrite notes.txt ideas.txt`.

<details>
<summary>Try wrrite without installing it</summary>

From a fresh checkout, skip the install step and run the local executable.

```sh
meson setup build --buildtype=release --prefix="$HOME/.local" &&
meson compile -C build &&
./build/wrrite
```

If you've already built it, just run `./build/wrrite`. To install it later,
run `meson install -C build`.

</details>

## Using wrrite

### Capture a quick note

Press **Ctrl+T** and start typing. When you're ready to save, press **Ctrl+S**.
Type a name or press **Enter** to accept the timestamp. The dot next to a
tab's name disappears when its text matches the saved file.

![A single line in doc.txt with the dark theme and a compact tab bar](docs/screenshots/editor.png)

### Manage files

Press **Ctrl+E** or click the folder beside Settings to open **Files**.
It shows regular, non-hidden files in **Settings → Save directory**. Double-click
a file or press **Enter** to open it. Right-click a row for file actions.

**Ctrl+N** creates a file on disk. From the editor, **Ctrl+T** starts an unsaved draft.
**Ctrl+D** duplicates the saved contents of a file and suggests a name such
as `notes-copy.txt`, then `notes-copy-2.txt`. **Ctrl+C** copies the selected
file for pasting into a desktop file manager.

**F8** asks before moving a file to Trash. If the file has unsaved edits,
wrrite keeps them in a draft. If Trash is unavailable, the file stays in
place. The editor also watches the save directory for external renames
and deletions.

### Find a passage

Press **Ctrl+F** and type part of a word. Search ignores case and highlights
matches as you type. Here, `turtl` matches both *Turtles* and *turtle*, and
the counter shows the sixth of nine matches. Use **Enter** and **Shift+Enter**
to move between them.

![Search for turtl in turtles.txt with the sixth match selected](docs/screenshots/search.png)

### Adjust the workspace

Press **Ctrl+,** to open Settings. By default, Settings, Files and Keyboard
Shortcuts open over the editor. Press **Esc** or click **×** to close the
top window and return to the previous one. To open Settings and Files as
tabs, choose **Settings → Interface → Service windows → Tabs**. The change
takes effect immediately and is saved for future launches.

Use **↑** and **↓**
to select a row, then **←** and **→** to change its value. Hold **Shift**
for larger steps. You can see the background change while you adjust opacity,
and each theme remembers its own shade.

![Settings open beside two documents with the opacity slider at 90 percent](docs/screenshots/settings.png)

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| `Ctrl+T` / `Ctrl+O` | Create a draft / open a file |
| `Ctrl+S` | Save the current document |
| `Ctrl+E` | Open Files |
| `↑` / `↓` / `Home` / `End` | Select a file in Files |
| `Enter` | Open the selected file in Files |
| `Ctrl+N` / `Ctrl+D` / `Ctrl+C` | Create / duplicate / copy a file in Files |
| `F2` / `F5` / `F8` | Rename / refresh / move to Trash in Files |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Cycle forward / backward through tabs |
| `Ctrl+F` | Find text |
| `Enter` / `Shift+Enter` | Go to the next / previous search result |
| `Ctrl+,` | Open Settings |
| `Esc` | Close the top modal window, search or dialog, or go back from Keyboard Shortcuts |
| `Ctrl+W` | Close the current tab |
| `Ctrl+Q` | Quit and keep the session |

See **Settings → Keyboard Shortcuts** for the full list.

## Draft recovery

Use **Ctrl+S** to write changes to the original file. Recovery snapshots are
scheduled after two seconds without edits or ten seconds of continuous typing.
A crash can lose changes made since the last snapshot.

| Data | Default location | Override |
| --- | --- | --- |
| Preferences | `~/.config/wrrite/config.ini` | `$XDG_CONFIG_HOME/wrrite/config.ini` |
| Session and plain-text drafts | `~/.local/state/wrrite/` | `$XDG_STATE_HOME/wrrite/` |

Save any drafts you want to keep before clearing the state directory.

## Update or uninstall

After updating the source, quit wrrite with **Ctrl+Q** and run the following
from the repository root.

```sh
meson compile -C build && meson install -C build
```

To remove the installed executable, launcher and icon, run
`ninja -C build uninstall`. Your documents, preferences and drafts stay in place.

## Tests

The default build compiles only the editor. Once you've set up the build
directory, this command builds and runs the tests.

```sh
meson test -C build --print-errorlogs
```

The session and command tests run without a display. The UI test skips
automatically when no graphical session is available.
