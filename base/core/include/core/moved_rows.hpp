#pragma once

#include "core/page_tree.hpp"
#include "core/row_path.hpp"

/*
 * Finds a row that the player saved, after another version of the menu moved it to another page or gave its page another
 * name. Only pages that always have the same rows count, and only a label that one row alone has. No page is opened for
 * it. This is for what was saved, not to decide whether a row can be added.
 */

namespace ol {

/* The path that the row has now: the same when it is still there, and also when it cannot be told where it went. */
RowPath currentPathOf(const RowPath &saved);

/* The same for a row that an older version saved as hashes. Empty when it cannot be told. */
RowPath pathOfKey(const RowKey &saved);

} // namespace ol
