/** Project tree panel rooted at the selected working directory. */

#ifndef MC__PROJECTTREE_H
#define MC__PROJECTTREE_H

#include "lib/widget.h"

Widget *project_tree_new (const WRect *r, const char *dir);
const char *project_tree_root (const Widget *w);

#endif
