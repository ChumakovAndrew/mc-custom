# Configure the file launcher in Midnight Commander

Use the `local_editor_launcher` setting to open a highlighted local file with
`i` from a file listing or the Project tree. You need a build of MC that
supports this setting.

## Use Neovim in Alacritty

You need a graphical Linux session, Python 3, Alacritty, and Neovim with
client/server support. Keep `alacritty` and `nvim` on your `PATH`. Your session
must provide a private `XDG_RUNTIME_DIR` owned by your user.

1. From the root of the MC source tree, install the launcher and print the
   configuration line for your home directory.

   ```sh
   install -Dm755 contrib/mc-open-file "$HOME/.local/bin/mc-open-file"
   printf 'local_editor_launcher=%s/.local/bin/mc-open-file\n' "$HOME"
   ```

2. Quit MC. Add the printed line under the existing `[Midnight-Commander]`
   section in `${XDG_CONFIG_HOME:-$HOME/.config}/mc/ini`.
3. Start MC, highlight a local regular file, and press `i`. The first press
   opens Neovim in Alacritty. Subsequent presses in either panel open the
   selected file in that same Neovim session. If MC keeps focus, switch to
   Alacritty with Alt+Tab. In Neovim, use `:ls` to list buffers and
   `:bn` or `:bp` to move between them.

## Use a different launcher

Set `local_editor_launcher` to the absolute path of an executable script or
program. Enter the path without shell quoting, arguments, or a leading `~`.
MC passes the absolute path of the highlighted file as the sole argument
and runs the launcher from the file's parent directory. MC waits for the
launcher to exit, so a GUI launcher should hand the file off and return promptly.

## Change the shortcuts

Add or update these sections in `${XDG_CONFIG_HOME:-$HOME/.config}/mc/mc.keymap`
and restart MC.

```ini
[launcher]
Key = i

[filemanager]
PanelInfo = alt-shift-i
```

Set `Key` to a single key combination, or leave it empty to disable the
launcher shortcut. F4 continues to run the standard Edit action.

## Disable the launcher

Quit MC, remove `local_editor_launcher` from the configuration file, and
restart MC.
