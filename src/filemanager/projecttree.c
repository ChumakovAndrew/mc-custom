/** Project tree panel for the Midnight Commander. */

#include <config.h>

#include <string.h>
#include <sys/stat.h>

#include "lib/global.h"
#include "lib/tty/tty.h"
#include "lib/tty/key.h"
#include "lib/skin.h"
#include "lib/strutil.h"
#include "lib/util.h"
#include "lib/vfs/vfs.h"
#include "lib/widget.h"

#include "src/keymap.h"
#include "src/setup.h"
#include "src/util.h"

#include "cd.h"
#include "cmd.h"
#include "filemanager.h"
#include "panel.h"
#include "projecttree.h"

typedef struct
{
    vfs_path_t *path;
    char *name;
    int depth;
    int color;
    gboolean executable;
    gboolean directory;
    gboolean expanded;
} project_entry_t;

typedef struct
{
    Widget widget;
    project_entry_t *root;  // Owned by rows, following the optional parent entry
    GSequence *rows;  // Visible entries in preorder, including the optional parent row
    GSequenceIter *selected;
    int top;
    gboolean fullscreen;
} WProjectTree;

static void
entry_free (gpointer data)
{
    project_entry_t *entry = data;

    vfs_path_free (entry->path, TRUE);
    g_free (entry->name);
    g_free (entry);
}

static gint
entry_compare (gconstpointer a, gconstpointer b, gpointer data)
{
    const project_entry_t *first = a;
    const project_entry_t *second = b;

    (void) data;
    if (first->directory != second->directory)
        return first->directory ? -1 : 1;
    return str_verscmp (first->name, second->name);
}

static int
entry_color (const char *name, const struct stat *st)
{
    file_entry_t file = { 0 };
    int color;

    if (!panels_options.filetype_mode)
        return CORE_NORMAL_COLOR;

    file.fname = g_string_new (name);
    file.st = *st;
    color = mc_fhl_get_color (mc_filehighlight, &file);
    g_string_free (file.fname, TRUE);
    return color;
}

static GSequence *
read_children (const project_entry_t *parent)
{
    DIR *dir = mc_opendir (parent->path);
    struct vfs_dirent *dp;
    GSequence *children;

    if (dir == NULL)
    {
        char *name = vfs_path_to_str_flags (parent->path, 0, VPF_STRIP_PASSWORD);

        file_error_message (_ ("Cannot read directory \"%s\""), name);
        g_free (name);
        return NULL;
    }

    children = g_sequence_new (entry_free);
    while ((dp = mc_readdir (dir)) != NULL)
    {
        project_entry_t *child;
        struct stat st;

        if (DIR_IS_DOT (dp->d_name) || DIR_IS_DOTDOT (dp->d_name)
            || (!panels_options.show_dot_files && dp->d_name[0] == '.')
            || (!panels_options.show_backups && dp->d_name[dp->d_len - 1] == '~'))
            continue;

        child = g_new0 (project_entry_t, 1);
        child->path = vfs_path_append_new (parent->path, dp->d_name, (char *) NULL);
        child->name = g_strdup (dp->d_name);
        child->depth = parent->depth + 1;
        if (mc_stat (child->path, &st) == 0)
        {
            child->directory = S_ISDIR (st.st_mode);
            child->executable = S_ISREG (st.st_mode) && is_exe (st.st_mode);
            child->color = entry_color (child->name, &st);
        }
        else
            child->color = CORE_NORMAL_COLOR;
        g_sequence_append (children, child);
    }
    mc_closedir (dir);
    g_sequence_sort (children, entry_compare, NULL);
    return children;
}

static GSequenceIter *
after_subtree (GSequenceIter *row)
{
    const project_entry_t *entry = g_sequence_get (row);
    GSequenceIter *next = g_sequence_iter_next (row);

    while (!g_sequence_iter_is_end (next))
    {
        const project_entry_t *child = g_sequence_get (next);

        if (child->depth <= entry->depth)
            break;
        next = g_sequence_iter_next (next);
    }
    return next;
}

static GSequenceIter *
parent_row (GSequenceIter *row)
{
    const project_entry_t *entry = g_sequence_get (row);

    if (entry->depth == 0)
        return row;

    while (!g_sequence_iter_is_begin (row))
    {
        const project_entry_t *parent;

        row = g_sequence_iter_prev (row);
        parent = g_sequence_get (row);
        if (parent->depth < entry->depth)
            break;
    }

    return row;
}

// Merge sorted children in place so unchanged subdirectories keep their visible descendants.
static void
refresh_directory (WProjectTree *tree, GSequenceIter *dir, const vfs_path_t *select_path)
{
    project_entry_t *parent = g_sequence_get (dir);
    GSequence *children = read_children (parent);
    GSequenceIter *old = g_sequence_iter_next (dir);
    GSequenceIter *fresh;

    if (children == NULL)
        return;

    fresh = g_sequence_get_begin_iter (children);
    while (TRUE)
    {
        project_entry_t *before = g_sequence_iter_is_end (old) ? NULL : g_sequence_get (old);
        project_entry_t *after = g_sequence_iter_is_end (fresh) ? NULL : g_sequence_get (fresh);
        int order;

        if (before != NULL && before->depth <= parent->depth)
            before = NULL;
        if (before == NULL && after == NULL)
            break;

        if (before == NULL)
            order = 1;
        else if (after == NULL)
            order = -1;
        else
            order = entry_compare (before, after, NULL);

        if (order < 0)
        {
            GSequenceIter *end = after_subtree (old);

            if (g_sequence_iter_compare (tree->selected, old) >= 0
                && g_sequence_iter_compare (tree->selected, end) < 0)
                tree->selected = dir;
            g_sequence_remove_range (old, end);
            old = end;
        }
        else
        {
            GSequenceIter *next = g_sequence_iter_next (fresh);
            GSequenceIter *row = fresh;

            if (order == 0)
            {
                before->color = after->color;
                before->executable = after->executable;
                row = old;
                old = after_subtree (old);
            }
            else
                g_sequence_move (fresh, old);

            if (select_path != NULL && vfs_path_equal (after->path, select_path))
                tree->selected = row;
            fresh = next;
        }
    }
    g_sequence_free (children);
    parent->expanded = TRUE;
}

static void
open_entry (const WProjectTree *tree, long command)
{
    const project_entry_t *entry = g_sequence_get (tree->selected);
    struct stat st;
    vfs_path_t *cwd, *parent;

    if (mc_stat (entry->path, &st) != 0)
    {
        file_error_message (_ ("Cannot stat \"%s\""), entry->name);
        return;
    }
    if (!S_ISREG (st.st_mode))
        return;

    cwd = vfs_path_clone (vfs_get_raw_current_dir ());
    parent = vfs_path_append_new (entry->path, "..", (char *) NULL);
    if (mc_chdir (parent) == 0)
    {
        switch (command)
        {
        case CK_View:
            view_file (entry->path, FALSE, use_internal_view);
            repaint_screen ();
            break;
        case CK_Enter:
            open_selected_file (entry->path, vfs_path_get_last_path_str (entry->path),
                                st.st_mode);
            break;
        case CK_Edit:
            edit_selected_file (entry->path);
            break;
        default:
            break;
        }

        mc_chdir (cwd);
    }
    else
        cd_error_message (vfs_path_as_str (parent));

    vfs_path_free (parent, TRUE);
    vfs_path_free (cwd, TRUE);
}

static void
toggle_entry (WProjectTree *tree)
{
    project_entry_t *entry = g_sequence_get (tree->selected);

    if (entry->expanded)
    {
        g_sequence_remove_range (g_sequence_iter_next (tree->selected),
                                 after_subtree (tree->selected));
        entry->expanded = FALSE;
    }
    else
        refresh_directory (tree, tree->selected, NULL);
}

static void
load_root (WProjectTree *tree, vfs_path_t *path)
{
    project_entry_t *root = g_new0 (project_entry_t, 1);
    GSequence *rows;
    char *display_path = vfs_path_to_str_flags (path, 0, VPF_STRIP_PASSWORD);
    struct stat st = { 0 };
    vfs_path_t *parent = vfs_path_append_new (path, "..", (char *) NULL);

    root->path = path;
    root->directory = TRUE;
    root->name = g_path_get_basename (display_path);
    g_free (display_path);
    st.st_mode = S_IFDIR;
    root->color = entry_color (root->name, &st);
    rows = read_children (root);
    if (rows == NULL)
    {
        if (tree->rows != NULL)
        {
            vfs_path_free (parent, TRUE);
            entry_free (root);
            return;
        }
        rows = g_sequence_new (entry_free);
    }
    else
        root->expanded = TRUE;

    tree->selected = g_sequence_prepend (rows, root);
    if (tree->rows != NULL)
    {
        const vfs_path_t *previous = tree->root->path;

        for (GSequenceIter *it = g_sequence_iter_next (tree->selected);
             !g_sequence_iter_is_end (it); it = g_sequence_iter_next (it))
        {
            project_entry_t *entry = g_sequence_get (it);

            if (vfs_path_equal (entry->path, previous))
            {
                tree->selected = it;
                break;
            }
        }
        g_sequence_free (tree->rows);
    }
    if (vfs_path_equal (path, parent))
        vfs_path_free (parent, TRUE);
    else
    {
        project_entry_t *up = g_new0 (project_entry_t, 1);

        up->path = parent;
        up->name = g_strdup ("..");
        up->directory = TRUE;
        up->color = root->color;
        g_sequence_prepend (rows, up);
    }
    tree->root = root;
    tree->rows = rows;
    tree->top = 0;
}

static void
draw_project_tree (WProjectTree *tree)
{
    Widget *w = WIDGET (tree);
    const int width = w->rect.cols - 2;
    const int height = w->rect.lines - 2;
    const int pos = g_sequence_iter_get_position (tree->selected);
    const gboolean focused = widget_get_state (w, WST_FOCUSED);
    GSequenceIter *it;

    tty_setcolor (CORE_NORMAL_COLOR);
    widget_erase (w);
    if (width < 0 || height < 0)
        return;

    tty_setcolor (CORE_FRAME_COLOR);
    tty_draw_box (w->rect.y, w->rect.x, w->rect.lines, w->rect.cols, FALSE);
    if (width > 4)
    {
        char *path = panel_format_path (tree->root->path);

        tty_setcolor (focused ? CORE_REVERSE_COLOR : CORE_NORMAL_COLOR);
        widget_gotoyx (w, 0, 3);
        tty_printf (" %s ", str_term_trim (path, width - 4));
        g_free (path);
    }

    if (width == 0 || height == 0)
        return;

    tree->top = CLAMP (tree->top, MAX (0, pos - height + 1),
                       MIN (pos, MAX (0, g_sequence_get_length (tree->rows) - height)));
    it = g_sequence_get_iter_at_pos (tree->rows, tree->top);
    for (int y = 0; y < height && !g_sequence_iter_is_end (it); y++, it = g_sequence_iter_next (it))
    {
        project_entry_t *entry = g_sequence_get (it);
        const gboolean selected = focused && it == tree->selected;
        const int indent = MIN (entry->depth, MAX (0, (width - 4) / 2));
        const char *suffix = entry->executable ? "*" : "";
        char *line;

        if (entry->directory && !IS_PATH_SEP (entry->name[strlen (entry->name) - 1]))
            suffix = PATH_SEP_STR;
        line = g_strconcat (entry->name, suffix, (char *) NULL);

        widget_gotoyx (w, y + 1, 1);
        tty_setcolor (selected ? CORE_SELECTED_COLOR : CORE_NORMAL_COLOR);
        for (int level = 0; level < indent; level++)
        {
            tty_print_char ('|');
            tty_print_char (' ');
        }
        tty_setcolor (selected ? CORE_SELECTED_COLOR : entry->color);
        tty_print_string (str_fit_to_term (line, width - indent * 2, J_LEFT));
        g_free (line);
    }
}

static void
move_right (WProjectTree *tree)
{
    const project_entry_t *entry = g_sequence_get (tree->selected);
    GSequenceIter *next;
    const project_entry_t *child;

    // The optional ../ row changes the root only on Enter.
    if (!entry->directory || (entry->depth == 0 && entry != tree->root))
        return;

    if (!entry->expanded)
    {
        toggle_entry (tree);
        return;
    }

    next = g_sequence_iter_next (tree->selected);
    if (g_sequence_iter_is_end (next))
        return;

    child = g_sequence_get (next);
    if (child->depth > entry->depth)
        tree->selected = next;
}

static cb_ret_t
move_selection (WProjectTree *tree, long command)
{
    Widget *w = WIDGET (tree);
    int pos = g_sequence_iter_get_position (tree->selected);
    int last = g_sequence_get_length (tree->rows) - 1;
    int page = MAX (1, w->rect.lines - 3);  // Two frame rows and one row of overlap

    switch (command)
    {
    case CK_Up:
        pos--;
        break;
    case CK_Down:
        pos++;
        break;
    case CK_PageUp:
        pos -= page;
        break;
    case CK_PageDown:
        pos += page;
        break;
    case CK_Top:
        pos = 0;
        break;
    case CK_Bottom:
        pos = last;
        break;
    default:
        return MSG_NOT_HANDLED;
    }

    tree->selected = g_sequence_get_iter_at_pos (tree->rows, CLAMP (pos, 0, last));
    return MSG_HANDLED;
}

static void
make_directory (WProjectTree *tree)
{
    const project_entry_t *entry = g_sequence_get (tree->selected);
    GSequenceIter *dir = entry->directory ? tree->selected : parent_row (tree->selected);
    const project_entry_t *parent = g_sequence_get (dir);
    vfs_path_t *created;

    if (parent->depth == 0 && parent != tree->root)
        return;

    created = mkdir_at (parent->path, "", NULL);
    if (created != NULL)
    {
        update_panels (UP_OPTIMIZE, UP_KEEPSEL);
        refresh_directory (tree, dir, created);
        vfs_path_free (created, TRUE);
    }
}

static void
operate_entry (WProjectTree *tree, FileOperation op)
{
    const project_entry_t *entry = g_sequence_get (tree->selected);
    GSequenceIter *parent;
    vfs_path_t *dest;

    // The parent row is navigation only. Never remove the root of this panel.
    if (entry->depth == 0 && (entry != tree->root || op != OP_COPY))
        return;

    parent = parent_row (tree->selected);
    if (!panel_operate_path (entry->path, op, &dest))
        return;

    if (op != OP_COPY)
        refresh_directory (tree, parent, NULL);

    if (dest != NULL)
    {
        for (GSequenceIter *it = g_sequence_get_begin_iter (tree->rows);
             !g_sequence_iter_is_end (it); it = g_sequence_iter_next (it))
        {
            const project_entry_t *dir = g_sequence_get (it);

            if (dir->expanded && vfs_path_equal (dir->path, dest))
            {
                if (op == OP_COPY || it != parent)
                    refresh_directory (tree, it, NULL);
                break;
            }
        }
        vfs_path_free (dest, TRUE);
    }
}

static void
project_tree_set_buttonbar (WProjectTree *tree)
{
    Widget *w = WIDGET (tree);
    WButtonBar *bar = buttonbar_find (DIALOG (w->owner));

    midnight_set_buttonbar (bar);
    buttonbar_set_label (bar, 1, tree->fullscreen ? Q_ ("ButtonBar|Split") : Q_ ("ButtonBar|Full"),
                         w->keymap, w);
    buttonbar_set_label (bar, 2, Q_ ("ButtonBar|Rescan"), w->keymap, w);
}

static cb_ret_t
project_tree_command (WProjectTree *tree, long command)
{
    Widget *w = WIDGET (tree);

    switch (command)
    {
    case CK_Help:  // F1 in the shared tree keymap
        project_tree_set_fullscreen (w, !tree->fullscreen);
        return MSG_HANDLED;
    case CK_Left:
    {
        const project_entry_t *entry = g_sequence_get (tree->selected);

        if (entry->expanded)
            toggle_entry (tree);
        else
            tree->selected = parent_row (tree->selected);
        break;
    }
    case CK_Right:
        move_right (tree);
        break;
    case CK_View:
    case CK_Edit:
    {
        const project_entry_t *entry = g_sequence_get (tree->selected);

        if (!entry->directory)
            open_entry (tree, command);
        break;
    }
    case CK_Copy:
    case CK_Move:
        if (tree->fullscreen)
        {
            // Show the destination first. A subsequent command uses the current selection.
            project_tree_set_fullscreen (w, FALSE);
            return MSG_HANDLED;
        }
        operate_entry (tree, command == CK_Copy ? OP_COPY : OP_MOVE);
        break;
    case CK_Delete:
        operate_entry (tree, OP_DELETE);
        break;
    case CK_MakeDir:
        make_directory (tree);
        break;
    case CK_Enter:
    {
        project_entry_t *entry = g_sequence_get (tree->selected);

        if (entry->depth == 0 && entry != tree->root)
            load_root (tree, vfs_path_clone (entry->path));
        else if (entry->directory)
            toggle_entry (tree);
        else
            open_entry (tree, command);
        break;
    }
    case CK_Reread:
        load_root (tree, vfs_path_clone (tree->root->path));
        break;
    case CK_CdParent:
    {
        const vfs_path_t *root = tree->root->path;
        vfs_path_t *parent = vfs_path_append_new (root, "..", (char *) NULL);

        if (!vfs_path_equal (root, parent))
            load_root (tree, parent);
        else
            vfs_path_free (parent, TRUE);
        break;
    }
    default:
        if (move_selection (tree, command) == MSG_NOT_HANDLED)
            return MSG_NOT_HANDLED;
    }

    widget_draw (w);
    return MSG_HANDLED;
}

static long
project_tree_lookup_key (Widget *w, int key)
{
    long command = widget_lookup_key (w, key);

    if (command != CK_IgnoreKey)
        return command;
    if (key == '-')
        return CK_CdParent;

    // Inherit only the four movement commands from the listing.
    command = keybind_lookup_keymap_command (panel_map, key);
    switch (command)
    {
    case CK_Up:
    case CK_Down:
    case CK_Left:
    case CK_Right:
        return command;
    default:
        return CK_IgnoreKey;
    }
}

static cb_ret_t
project_tree_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    WProjectTree *tree = (WProjectTree *) w;

    switch (msg)
    {
    case MSG_DRAW:
        draw_project_tree (tree);
        return MSG_HANDLED;
    case MSG_FOCUS:
        project_tree_set_buttonbar (tree);
        return MSG_HANDLED;
    case MSG_UNFOCUS:
        return MSG_HANDLED;
    case MSG_KEY:
        if (editor_launcher_key != 0 && parm == editor_launcher_key)
        {
            const project_entry_t *entry = g_sequence_get (tree->selected);

            if (edit_with_launcher (entry->path, tree->root->path))
                return MSG_HANDLED;
        }
        return project_tree_command (tree, project_tree_lookup_key (w, parm));
    case MSG_ACTION:
        return project_tree_command (tree, parm);
    case MSG_DESTROY:
        g_sequence_free (tree->rows);
        return MSG_HANDLED;
    default:
        return widget_default_callback (w, sender, msg, parm, data);
    }
}

Widget *
project_tree_new (const WRect *r, const char *dir)
{
    WProjectTree *tree = g_new0 (WProjectTree, 1);
    Widget *w = WIDGET (tree);

    widget_init (w, r, project_tree_callback, NULL);
    w->options |= WOP_SELECTABLE | WOP_TOP_SELECT;
    w->keymap = tree_map;
    load_root (tree, vfs_path_from_str (dir));
    return w;
}

gboolean
project_tree_is_fullscreen (const Widget *w)
{
    return ((const WProjectTree *) w)->fullscreen;
}

void
project_tree_set_fullscreen (Widget *w, gboolean fullscreen)
{
    WProjectTree *tree = (WProjectTree *) w;

    tree->fullscreen = fullscreen;
    if (widget_get_state (w, WST_FOCUSED))
        project_tree_set_buttonbar (tree);
    setup_panels ();
}

const char *
project_tree_root (const Widget *w)
{
    return vfs_path_as_str (((const WProjectTree *) w)->root->path);
}
