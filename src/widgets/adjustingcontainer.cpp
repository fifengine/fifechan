// SPDX-License-Identifier: LGPL-2.1-or-later OR BSD-3-Clause
// SPDX-FileCopyrightText: 2004 - 2008 Olof Naessén and Per Larsson
// SPDX-FileCopyrightText: 2013 - 2026 Fifengine contributors

// Corresponding header include
#include "fifechan/widgets/adjustingcontainer.hpp"

// Standard library includes
#include <algorithm>
#include <cassert>
#include <numeric>
#include <utility>

// Project headers (subdirs before local)
#include "fifechan/exception.hpp"

namespace fcn
{
    AdjustingContainer::AdjustingContainer()
    {
        setPadding(0);
        setVerticalSpacing(0);
        setHorizontalSpacing(0);
        mColumnWidths.push_back(0);
        mRowHeights.push_back(0);
        mColumnAlignment.push_back(Alignment::Left);
    }

    AdjustingContainer::~AdjustingContainer() = default;

    void AdjustingContainer::setNumberOfColumns(unsigned int numberOfColumns)
    {
        assert("number of columns must be positive" && numberOfColumns > 0);
        mNumberOfColumns = numberOfColumns;

        if (mColumnAlignment.size() < numberOfColumns) {
            while (mColumnAlignment.size() < numberOfColumns) {
                mColumnAlignment.push_back(Alignment::Left);
            }
        } else {
            while (mColumnAlignment.size() > numberOfColumns) {
                mColumnAlignment.pop_back();
            }
        }
    }

    unsigned int AdjustingContainer::getNumberOfColumns() const
    {
        return mNumberOfColumns;
    }

    void AdjustingContainer::setColumnAlignment(unsigned int column, Alignment alignment)
    {
        assert("column index out of range" && column < mColumnAlignment.size());
        mColumnAlignment.at(column) = alignment;
    }

    AdjustingContainer::Alignment AdjustingContainer::getColumnAlignment(unsigned int column) const
    {
        if (column < mColumnAlignment.size()) {
            return mColumnAlignment.at(column);
        }
        return Alignment::Left;
    }

    void AdjustingContainer::resizeToContent(bool recursion)
    {
        Container::resizeToContent(recursion);
        adjustContent();
    }

    void AdjustingContainer::expandContent(bool recursion)
    {
    }

    Rectangle AdjustingContainer::getChildrenArea()
    {
        Rectangle rec;
        rec.x      = getBorderSize();
        rec.y      = getBorderSize();
        rec.width  = getWidth() - (2 * getBorderSize());
        rec.height = getHeight() - (2 * getBorderSize());
        return rec;
    }

    // void AdjustingContainer::logic()
    //{
    //     Container::logic();
    //     adjustContent();
    // }

    void AdjustingContainer::add(Widget* widget)
    {
        Container::add(widget);
        mContainedWidgets.push_back(widget);
    }

    void AdjustingContainer::add(Widget* widget, int /*x*/, int /*y*/)
    {
        add(widget);
    }

    void AdjustingContainer::removeAllChildren()
    {
        Container::removeAllChildren();
        mContainedWidgets.clear();
    }

    void AdjustingContainer::remove(Widget* widget)
    {
        assert("widget must not be null" && widget != nullptr);
        Container::remove(widget);
        auto it = std::ranges::find_if(mContainedWidgets, [widget](fcn::Widget const * w) {
            return w == widget;
        });
        if (it != mContainedWidgets.end()) {
            mContainedWidgets.erase(it);
        }
    }

    void AdjustingContainer::adjustSize()
    {
        assert("number of columns must be set" && mNumberOfColumns > 0);
        // TODO(jakoch): is this calc correct?
        mNumberOfRows = static_cast<unsigned int>(
            (mContainedWidgets.size() / mNumberOfColumns) + (mContainedWidgets.size() % mNumberOfColumns));

        mColumnWidths.clear();

        unsigned int i = 0;

        for (i = 0; i < mNumberOfColumns; i++) {
            mColumnWidths.push_back(0);
        }

        mRowHeights.clear();

        for (i = 0; i < mNumberOfRows; i++) {
            mRowHeights.push_back(0);
        }

        for (i = 0; i < mNumberOfColumns; i++) {
            unsigned int j = 0;
            for (j = 0; j < mNumberOfRows && (mNumberOfColumns * j) + i < mContainedWidgets.size(); j++) {
                if (std::cmp_greater(
                        mContainedWidgets.at((mNumberOfColumns * j) + i)->getWidth(),
                        static_cast<int>(mColumnWidths.at(i)))) {
                    mColumnWidths.at(i) =
                        static_cast<unsigned int>(mContainedWidgets.at((mNumberOfColumns * j) + i)->getWidth());
                }
                if (std::cmp_greater(
                        mContainedWidgets.at((mNumberOfColumns * j) + i)->getHeight(),
                        static_cast<int>(mRowHeights.at(j)))) {
                    mRowHeights.at(j) =
                        static_cast<unsigned int>(mContainedWidgets.at((mNumberOfColumns * j) + i)->getHeight());
                }
            }
        }

        // width calculation
        mWidth = static_cast<unsigned int>(mPaddingLeft);
        mWidth += std::accumulate(mColumnWidths.begin(), mColumnWidths.end(), 0U);
        mWidth += static_cast<unsigned int>(mColumnWidths.size()) * mHorizontalSpacing;
        mWidth -= mHorizontalSpacing;
        mWidth += static_cast<unsigned int>(mPaddingRight);

        // height calculation
        mHeight = static_cast<unsigned int>(mPaddingTop);
        mHeight += std::accumulate(mRowHeights.begin(), mRowHeights.end(), 0U);
        mHeight += static_cast<unsigned int>(mRowHeights.size()) * mVerticalSpacing;
        mHeight -= mVerticalSpacing;
        mHeight += static_cast<unsigned int>(mPaddingBottom);

        setHeight(static_cast<int>(mHeight) + (2 * getBorderSize()));
        setWidth(static_cast<int>(mWidth) + (2 * getBorderSize()));
    }

    void AdjustingContainer::adjustContent()
    {
        assert("column alignments must cover all columns" && mColumnAlignment.size() >= mNumberOfColumns);
        adjustSize();

        unsigned int columnCount = 0;
        unsigned int rowCount    = 0;
        unsigned int y           = static_cast<unsigned int>(mPaddingTop);

        for (auto& mContainedWidget : mContainedWidgets) {

            // calculate the x position of the widget
            unsigned int basex = 0;
            if ((columnCount % mNumberOfColumns) != 0U) {
                basex = static_cast<unsigned int>(mPaddingLeft);
                basex += std::accumulate(mColumnWidths.begin(), mColumnWidths.begin() + columnCount, 0U);
                basex += columnCount * mHorizontalSpacing;
            } else {
                basex = static_cast<unsigned int>(mPaddingLeft);
            }

            switch (mColumnAlignment.at(columnCount)) {
            case Alignment::Left:
                mContainedWidget->setX(static_cast<int>(basex));
                break;
            case Alignment::Center:
                mContainedWidget->setX(
                    static_cast<int>(
                        basex +
                        ((mColumnWidths.at(columnCount) - static_cast<unsigned int>(mContainedWidget->getWidth())) /
                         2)));
                break;
            case Alignment::Right:
                mContainedWidget->setX(
                    static_cast<int>(
                        basex + mColumnWidths.at(columnCount) -
                        static_cast<unsigned int>(mContainedWidget->getWidth())));
                break;
            default:
                throwException("Unknown alignment.");
            }

            mContainedWidget->setY(static_cast<int>(y));
            columnCount++;

            if (columnCount == mNumberOfColumns) {
                columnCount = 0;
                y += mRowHeights.at(rowCount) + mVerticalSpacing;
                rowCount++;
            }
        }
    }
} // namespace fcn
