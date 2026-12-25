// SPDX-License-Identifier: LGPL-2.1-or-later OR BSD-3-Clause
// SPDX-FileCopyrightText: 2004 - 2008 Olof Naessén and Per Larsson
// SPDX-FileCopyrightText: 2013 - 2026 Fifengine contributors

// Corresponding header include
#include "fifechan/cliprectangle.hpp"

// Platform config include
#include "fifechan/platform.hpp"

// Project headers
#include <cassert>

#include "fifechan/rectangle.hpp"

namespace fcn
{
    ClipRectangle::ClipRectangle(int x_, int y_, int width_, int height_, int xOffset_, int yOffset_) :
        Rectangle(x_, y_, width_, height_), xOffset(xOffset_), yOffset(yOffset_)
    {
        assert("Width must be non-negative" && width_ >= 0);
        assert("Height must be non-negative" && height_ >= 0);
    }

    ClipRectangle& ClipRectangle::operator=(Rectangle const & other)
    {
        assert("Rectangle width must be non-negative" && other.width >= 0);
        assert("Rectangle height must be non-negative" && other.height >= 0);

        x      = other.x;
        y      = other.y;
        width  = other.width;
        height = other.height;

        return *this;
    }
} // namespace fcn
