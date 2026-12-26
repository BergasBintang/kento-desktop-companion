// Room for the widget on the Desktop's icon grid (space.cpp).
#pragma once
#include "common.h"

namespace Space {
    // Moves the rectangle (screen pixels) onto whole icon cells, its edges in line with the folders'
    // own, at least 'smallest' and at most 'largest' pixels a side. False when the Desktop cannot be read.
    bool Snap(RECT& place, int smallest, int largest, float scale);
    // Moves icons out from under it, and back once their own place is free again.
    void Reserve(const RECT& place);
    void Release();             // puts every icon back
    bool AutoArranged();        // Windows will not let icons be moved then
}
