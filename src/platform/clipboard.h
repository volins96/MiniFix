// SPDX-License-Identifier: GPL-3.0-only
// Reads a text that a game puts on the clipboard and gives the user back what
// was there before. Use it on one thread.
#pragma once
#include <string>
#include <vector>

#include "win.h"

namespace mf {

class ClipboardLoan {
public:
    // Remembers what is there now. False when another program keeps it busy, or
    // when there is too much to keep.
    bool remember();
    bool changed() const { return GetClipboardSequenceNumber() != number_; }
    bool text(std::string& out);  // what is there now
    void giveBack();

private:
    struct Item { UINT format; std::vector<char> data; };
    std::vector<Item> items_;
    DWORD number_ = 0;
    bool kept_ = false;
};

}  // namespace mf
