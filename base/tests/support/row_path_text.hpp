#pragma once

#include "core/row_path.hpp"

#include <ostream>

namespace ol {

/* For a check that fails. */
inline std::ostream &operator<<(std::ostream &out, const RowPath &path) {
    return out << path.text;
}

} // namespace ol
