#pragma once

#include "core/row_order.hpp"
#include "core/row_path.hpp"

namespace ol {

/* All that are pinned, on any page. */
RowPaths &pinnedPaths();

/* Those on one page, whose path this is. */
PinnedRows pinnedRowsOf(const RowPath &path, const Page &page);

} // namespace ol
