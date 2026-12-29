#pragma once

namespace ol {

/* For a routine of the menu that the game itself calls through a pointer, for as long as it runs. The memory of the menu does
 * not go while a thread is in there. */
class Visit {
  public:
    Visit();
    ~Visit();
    Visit(const Visit &) = delete;
    Visit &operator=(const Visit &) = delete;
};

} // namespace ol
