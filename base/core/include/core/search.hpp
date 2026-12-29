#pragma once

#include "core/origin.hpp"

namespace ol {

/* Finds the rows whose label has all words of the text, on a page and on the pages below it. Returns a page with those
 * rows, which work there as they do on their own page. A search from that page starts where the last one did. */
const Page &search(const Page &page, const char *text);

/* Whether it is the page with the results, whose rows are those of others: see origin.hpp. */
bool isSearchPage(const Page &page);
PageRow openFound(const Item &item);
RowPath pathOfFound(const Item &item);

/* The last text that was searched for. */
const char *lastSearch();

} // namespace ol
