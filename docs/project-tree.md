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

## Increment 2 · Directional key bindings · Approved

The project tree used only the tree keymap and lacked actions for Left and
Right. A user with h, j, k and l bound in [panel] had to duplicate those
bindings. The regular listing also requires navigate_with_arrows for
horizontal keys to enter and leave directories in single-column mode.

Review project_tree_lookup_key in src/filemanager/projecttree.c first.
It looks up the tree command, keeps the minus shortcut for an unbound key,
then accepts Up, Down, Left and Right from the panel map. Review CK_Left
in project_tree_command and move_right next. They use the existing expansion
state and parent lookup. A second Right enters a branch only when the next
visible row has greater depth. Right on a file, an empty expanded folder
or ../ keeps the cursor in place. The lookup adds one panel map scan for
unassigned keys. It adds no file reads while moving through visible rows.
doc/man/mc.1.in describes the controls and keymap precedence.

The local profile setting navigate_with_arrows=true enables h/l and the
physical arrow keys in the listing. This machine-specific setting is outside
the repository. Existing panel bindings supply hjkl. A user can override them
in [tree]. Listing arrow navigation depends on MC's listing layout and an
empty command line.

### Verification

- make -j4 passed. The build reported the existing duplicate update-po recipe
  and configure warnings for Check, libgpm and ext2fs.
- make check -j4 exited successfully. C unit tests were disabled because
  the Check library was unavailable. git diff --check passed.
- A tmux run with temporary copies of the active ini and keymap verified
  j/k, h/l and arrow keys in File listing and Project tree. Expand a branch
  with l, press l again to select its first child, use h to return to the
  parent and h again to collapse it. Check an empty folder followed by a
  sibling, a regular file, a collapsed root, ../, Enter and minus.
- Two initial runs failed to detect the highlight on the first visible row.
  The terminal capture carried reverse video across a line break. After
  tracking that state, the complete run passed in three profiles, including
  a reversed [tree] mapping and a [panel] profile with wasd and Edit=e.
  The tree honored the reversed keys and inherited only the directional
  bindings from the remapped panel.

## Increment 3 · Standard panel frame · Approved

The upper border shows the path to the root of the tree, aligned with
the File listing path. Changing the root updates the heading. Selecting
a descendant keeps the same heading.

Review panel_format_path in src/filemanager/panel.c and its declaration in
panel.h. The existing path formatter now takes a VFS path so both widgets
can use the same rules for home directories, archive names and passwords.
Next review draw_project_tree in src/filemanager/projecttree.c. It draws
the standard box in the active skin and highlights the path when focused.
The available title width accounts for the frame and spaces around the path.
The two border columns limit the row width, indentation and selection
highlight. The two border rows reduce
the viewport height. On resize the scroll offset keeps the selection in
view and fills the space above the final entry. Review move_selection next.
Page Up and Page Down retain one shared row inside the frame.

The change affects drawing and page size. The widget still walks the visible
rows and uses the active skin. Formatting allocates and releases a temporary display path on redraw,
as in the listing. No new filesystem calls or configuration keys are required.

### Verification

- make -j4 passed. Configure reported missing optional libraries including
  Check and the translation Makefile reported duplicate update-po recipes.
- make check -j4 exited successfully. Check was unavailable so C unit tests
  were disabled. git diff --check passed.
- In tmux with nicedark-transparent, open Project tree on each side and
  check all four corners, the title position, the selection and the color
  change with Tab. Use a directory with 58 long names and a nested branch.
  Exercise Page Down, Page Up, Home and End. Resize from 100x26 to 60x14,
  46x12, 28x10 and 106x30 with the last entry selected. The terminal check
  verified the side borders on every row, the bottom border and the last
  visible entry. The narrow view clipped the title inside the corners.
  The first test expected row57 last in both folders. The right folder
  also contained second.txt, which sorts last. The corrected scenario
  passed in full.

### Review correction · Root path in the frame

The initial centered mode label was replaced with the directory path at
column 3. The first tmux run captured an empty listing header and failed its
startup assertion. A rerun with the installed dark skin and a longer
startup delay passed. The checks compared the listing and tree path positions,
verified ~ on the right, and exercised Tab, branch expansion, End, ../ and
minus on the left. A long Cyrillic path with spaces fit inside the corners
at 120x25, 64x16, 32x10 and 24x10. The complete path reappeared at 244x36.
Remote credentials and archive paths were reviewed in the shared formatter.
The interactive runs used local directories.

The corrected build and make check -j4 exited successfully. The configured
build still skipped C unit tests because Check was unavailable.
git diff --check passed.

### Review correction · ASCII indentation

Each nesting level in draw_project_tree prints an ASCII vertical bar (U+007C)
followed by a space. The outer box still uses the skin's line drawing characters.
The terminal font determines the gap between consecutive vertical bars.
The two-column indentation and the path in the upper border use the same layout.

make -j4 passed with the existing update-po recipe warnings. In an isolated
tmux session, the first two screen checks assumed a fixed panel width or
fixed row for a child. Both assertions failed. The corrected check located
the actual frame corners and rows and passed with the transparent skin on
both sides. The capture showed a Unicode border and one ASCII bar per level,
including two levels before a nested file. git diff --check passed.

## Increment 4 · Expand and restore Project tree · Approved

F1 lets the user browse a tree across the panel area. The first copy or
move command reveals the destination listing and returns immediately.
The tree retains focus and its selection. Tab can then select the listing
to change directories. After returning to the tree, F5 or F6 uses the
current row and opens the standard dialog. Confirmation and cancellation
leave both panels visible. F1 in the listing opens Help.

### Review order

1. In src/filemanager/projecttree.c, review project_tree_command and
   project_tree_set_buttonbar. The shared tree keymap supplies Help on F1.
   The Project tree widget uses this command to toggle Full and Split.
   Keyboard and button clicks share the command handler. Copy and Move
   check the temporary layout before calling operate_entry.
2. In src/filemanager/projecttree.h and projecttree.c, review the fullscreen
   accessors. The flag belongs to the widget and starts false. There is no
   pending operation or saved source pointer across keystrokes.
3. In src/filemanager/layout.c, review fullscreen_project_tree and
   setup_panel_area. A hidden listing keeps its working directory and
   selection. The layout recalculates the full rectangle at each resize
   using the space between the menu and the lower controls. The ordinary
   layout supplies the split after restoration. create_panel restores
   the listing before replacing the tree. swap_panels recalculates the
   geometry of a maximized tree on its new side.
4. doc/man/mc.1.in describes F1, Tab and the two-step copy and move.

The mode lasts for the current widget. It adds one flag and a scan of the
two panel slots on layout changes. Showing the destination uses the existing
listing, without reloading the tree or performing a file operation.

### Verification

- make -j4 and make check -j4 exited successfully. The translation Makefile
  warned about duplicate recipes. C unit tests are disabled because the
  configured build lacks Check. git diff --check passed.
- Terminal scenarios used isolated tmux sessions and disposable local files.
  Expand a nested branch, select a file and press F1. Check that the tree
  spans the panel area and Tab cannot select the hidden listing. Press F1
  again and compare the split and the highlighted row with the original.
- F5 and F6 each restored both panels on the first press, with the selected
  source in place and the temporary files intact. A second press opened
  the corresponding dialog. Cancellation kept both panels visible. The
  checks verified file contents and locations after a real copy and moves,
  including a destination directory chosen using Tab.
- Both sides, mouse clicks on buttons 1, 5 and 6, the hidden button bar,
  an unequal 37-column vertical split and a 9-line horizontal split passed.
  The first horizontal test used the Right menu mnemonic in Above/Below
  layout and opened listing help. Repeating with Below and testing Above
  passed. The window resized from 100x26 to 116x33 while expanded.
  Returning from the editor, swapping sides via the menu, replacing the
  expanded tree with File listing and opening Help in the listing passed.

## Limits

Directory reads and metadata checks run synchronously for the requested level.
Large directories and remote VFS latency may affect responsiveness. Terminal
checks covered local directories. Remote backends were not exercised.
Background transfers and remote file operations were not tested.
Use F2 to reread the tree after an asynchronous transfer completes.
