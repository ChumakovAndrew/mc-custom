# Project tree panel

**Increment 1 · Ready for review**

The panel starts at the selected listing directory and shows files alongside folders.
The other panel supplies the listing required by the file manager.

## Review order

1. `src/filemanager/projecttree.c` and `projecttree.h` implement the widget. The root loads one level.
   Enter reads the next level through the VFS or removes the visible descendants.
   Enter on a regular file opens the internal editor. The minus key moves the root
   up and selects the previous root. F2 reloads the root and collapses descendants.
2. `src/filemanager/layout.c` and `layout.h` create the panel and restore its current root
   when the user switches to File listing. `src/setup.c` registers the saved mode
   as `projecttree`. Expanded paths and selection are local to the widget.
3. `src/filemanager/filemanager.c` adds the panel menu item and handles focus.
   While the tree has focus, file operation shortcuts could otherwise affect
   the listing on the opposite side. `lib/keybind.c` and `lib/keybind.h` register
   PanelProjectTree. `src/filemanager/Makefile.am` includes the widget in the build.
4. `doc/man/mc.1.in` describes the controls.

## Validation

- The initial make failed to link because the generated build files lacked the widget.
  `automake src/filemanager/Makefile` succeeded. `make -j4` passed after regeneration.
  The translation Makefile reported duplicate update-po recipes.
- `make check -j4` exited successfully. The configured build omits the test suite
  because the Check library is unavailable. No C unit tests ran.
- `git diff --check` passed. Checked the new source files separately for trailing whitespace.
- Terminal smoke test with a temporary profile and two different directories passed.
  Start `src/mc -u LEFT RIGHT` with a subdirectory containing an empty directory and
  a text file. Use F9, L, J and verify the left root. Use Down and Enter to expand,
  collapse and reopen the subdirectory. Expand the empty directory, open the text
  file and return with F10. Check that F5 and F8 leave the opposite listing alone.
  Press minus, expand the highlighted previous root, then choose File listing
  and verify the parent path. Repeat on the right with F9, R, J. Switch to Tree
  and back to File listing. Remove a test directory externally before expanding
  it, dismiss the read error and check that F2 removes the stale row.

## Review update — compact display

The requested terminal layout replaces the box, title and expansion markers
with a parent row, the root basename and one vertical guide per depth.
Directory names end in a slash and executable regular files end in an asterisk.
The panel uses the active MC skin and file highlighting settings.
Enter on ../ and the minus key both move to the parent.

Review the root and parent ownership in load_root, the cached file colors in
read_children and the full-width selection in draw_project_tree. The widget
owns both entries through the sequence. The panel mode and saved path format
are unchanged.

The display rebuild with make -j4 passed. Two initial terminal runs used
cursor positions from the previous layout and opened first.txt early.
After correcting the navigation sequence, the tmux scenario passed on both
panels, including nested Cyrillic names with spaces, an executable marker,
Home followed by Enter on ../, editor return, error recovery and listing restoration.
For this version, Home selects ../ when the root has a parent. Press Down twice
from Home to select the first child.

## Review update — F3 through F8

The buttons and keyboard commands use the main keymap. With Project tree
focused, midnight_execute_cmd sends View, Edit, Copy, Move, Mkdir and Delete
to the tree. Source selection comes from the highlighted row, independent
of marks in the opposite listing. The listing provides the destination.
F3 and F4 follow the MC viewer and editor preferences. Enter retains the
internal editor shortcut. The parent row is for navigation only. The tree
always requests delete confirmation and protects its root from move and delete.

Review in this order

1. src/filemanager/filemanager.c and projecttree.c handle focus, button dispatch
   and selection. The standard button bar supplies labels 3 through 8.
2. src/filemanager/file.c and file.h share the existing file operation code
   with a new explicit VFS path entry point. The caller owns the destination
   directory returned after foreground operations. Relative destinations start
   at the selected entry's parent. The original panel_operate entry point
   continues to use panel selections and marks.
3. src/filemanager/cmd.c and cmd.h share the mkdir dialog and creation code.
   The caller supplies the base directory. Listing selection still uses the
   typed name and the tree selects the created path.
4. projecttree.c merges changed directories into the visible sequence.
   Expanded siblings retain their children and the cursor returns to the parent
   if the selected subtree disappears. The merge reads a level at a time.
   Finding an expanded destination scans visible rows without reading other directories.
   doc/man/mc.1.in describes the file commands.

### Reproduction and results

Use two disposable local directories with a nested file on one side and
several marked files on the other. Open the nested file in Project tree.

- Verify F3 and F4 use the nested file, and F10 returns to the tree.
  F5 followed by Enter should copy only that file into the opposite directory.
  Compare contents. Repeat with a directory and with a relative target in
  another open branch. Confirm both branches show their new contents.
- In F6, replace the destination with a bare new name to rename in place.
  Use the default destination to move to the other panel. Move an expanded
  directory and check its descendants disappear from the source.
- Try F7 on a file, on the root and on a closed directory. Confirm the new
  directory appears at the requested level and expanded siblings stay open.
  Cancel F5, F6 and F7 and verify that the temporary files have not changed.
- Use F8 on disposable files and directories. Check No and Yes, the second
  confirmation for nonempty directories, and the guards on ../ and the root.
  Repeat with clicks on the button bar. Try creating a directory in a
  read-only directory and operating on a file removed outside MC.
- Switch to File listing, try the other side and repeat F3 through F8.
  Verify ordinary listing creation and copy selection with the tree opposite.

The first right-panel test exposed a menu dispatch regression when switching
to File listing. MC caught a same-file copy. The menu routing was fixed and
the scenario passed on rerun. The final isolated tmux runs passed on both
sides. They exercised keyboard and SGR mouse events, cancellation, permission
denial and stale paths. Copies and moves were checked on disk.
The final make -j4, make check -j4 and git diff --check succeeded. Check is
missing, so the configured build skipped C unit tests. The translation
Makefile still reports duplicate update-po recipes.

## Limits

Directory reads and metadata checks run synchronously for the requested level.
Large directories and remote VFS latency may affect responsiveness. Terminal
checks covered local directories. Remote backends were not exercised.
Background transfers and remote file operations were not tested.
Use F2 to reread the tree after an asynchronous transfer completes.
