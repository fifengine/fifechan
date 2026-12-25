// SPDX-License-Identifier: LGPL-2.1-or-later OR BSD-3-Clause
// SPDX-FileCopyrightText: 2004 - 2008 Olof Naessén and Per Larsson
// SPDX-FileCopyrightText: 2013 - 2026 Fifenjne contributors

// Corresponding header include
#include "fifechan/imagefont.hpp"

// Standard library includes
#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Platform config include
#include "fifechan/platform.hpp"

// Third-party library includes
#include <SDL3/SDL.h>

// Project headers
#include "fifechan/color.hpp"
#include "fifechan/exception.hpp"
#include "fifechan/graphics.hpp"
#include "fifechan/image.hpp"
#include "fifechan/rectangle.hpp"

namespace fcn
{
    namespace
    {
        /**
         * Find most frequent RGB color along image borders
         */
        Color getBorderDominantColor(Image* img)
        {
            int const w = img->getWidth();
            int const h = img->getHeight();
            if (w <= 0 || h <= 0) {
                return Color{0, 0, 0, 255};
            }

            struct RGB
            {
                    uint8_t r, g, b;
                    bool operator<(RGB const & o) const
                    {
                        if (r != o.r) {
                            return r < o.r;
                        }
                        if (g != o.g) {
                            return g < o.g;
                        }
                        return b < o.b;
                    }
            };
            std::map<RGB, int> freq;

            auto count = [&](int x, int y) {
                Color const c = img->getPixel(x, y);
                ++freq[{.r = c.r, .g = c.g, .b = c.b}];
            };

            for (int x = 0; x < w; ++x) {
                count(x, 0);
                count(x, h - 1);
            }
            for (int y = 1; y < h - 1; ++y) {
                count(0, y);
                count(w - 1, y);
            }

            RGB best     = {.r = 0, .g = 0, .b = 0};
            int maxCount = 0;
            for (auto const & p : freq) {
                if (p.second > maxCount) {
                    maxCount = p.second;
                    best     = p.first;
                }
            }
            return Color{best.r, best.g, best.b, static_cast<uint8_t>(255)};
        }

        Color resolveSeparator(Image* img, ImageFontConfig const & cfg)
        {
            switch (cfg.strategy) {
            case SeparatorStrategy::ExplicitColor:
                return cfg.explicitSeparator;
            case SeparatorStrategy::BorderDominant:
                return getBorderDominantColor(img);
            case SeparatorStrategy::PixelAtOrigin:
            case SeparatorStrategy::Auto:
            default:
                return img->getPixel(0, 0);
            }
        }

        bool isSeparator(Color const & p, Color const & sep)
        {
            return p.r == sep.r && p.g == sep.g && p.b == sep.b;
        }

        std::vector<Rectangle> scanGlyphs(
            Image* img, int expectedCount, Color const & sep, int padding, bool /*verbose*/)
        {
            int const w = img->getWidth();
            int const h = img->getHeight();
            std::vector<Rectangle> found;

            int startY      = 0;
            bool foundStart = false;
            for (int y = 0; y < h && !foundStart; ++y) {
                for (int x = 0; x < w; ++x) {
                    if (!isSeparator(img->getPixel(x, y), sep)) {
                        startY     = y;
                        foundStart = true;
                        break;
                    }
                }
            }
            if (!foundStart) {
                throwException("Image contains no glyph content");
            }

            int ycur         = startY;
            int maxRowHeight = 0;

            while (ycur < h && std::cmp_less(found.size(), expectedCount)) {
                int rowEnd = ycur;
                for (; rowEnd < h; ++rowEnd) {
                    bool hasContent = false;
                    for (int x = 0; x < w; ++x) {
                        if (!isSeparator(img->getPixel(x, rowEnd), sep)) {
                            hasContent = true;
                            break;
                        }
                    }
                    if (!hasContent) {
                        break;
                    }
                }
                if (rowEnd == ycur) {
                    break;
                }

                int const rowH = rowEnd - ycur;
                maxRowHeight   = std::max(maxRowHeight, rowH);

                auto isSepCol = [&](int col) {
                    // Check top and bottom of column (matches fixedfont.bmp and rpgfont.png)
                    return isSeparator(img->getPixel(col, ycur), sep) &&
                           isSeparator(img->getPixel(col, rowEnd - 1), sep);
                };

                int xcur = 0;
                while (xcur < w && std::cmp_less(found.size(), expectedCount)) {
                    while (xcur < w && isSepCol(xcur)) {
                        ++xcur;
                    }
                    if (xcur >= w) {
                        break;
                    }

                    int const sx = xcur;
                    while (xcur < w && !isSepCol(xcur)) {
                        ++xcur;
                    }

                    int const width  = std::max(1, xcur - sx - (padding * 2));
                    int const height = std::max(1, rowH - (padding * 2));
                    found.emplace_back(sx + padding, ycur + padding, width, height);
                }
                ycur = rowEnd + 1;
            }
            return found;
        }

    } // anonymous namespace

    ImageFont::ImageFont(std::string const & filename, std::string const & glyphs, ImageFontConfig const & config) :
        mImage(Image::load(filename, false)), mFilename(filename)
    {
        if (mImage == nullptr) {
            throwException(std::string("Failed to load image: ") + filename);
        }

        int const expected = static_cast<int>(glyphs.size());
        Color sep          = resolveSeparator(mImage, config);

        auto found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);

        if (config.strategy == SeparatorStrategy::Auto && static_cast<int>(found.size()) < expected * 0.8) {
            sep   = getBorderDominantColor(mImage);
            found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);
        }

        if (std::cmp_less(found.size(), expected)) {
            std::ostringstream os;
            os << "Image " << mFilename << " is corrupt or uses wrong separator.\n"
               << "Expected: " << expected << " glyphs, Found: " << found.size() << "\n"
               << "Detected separator: R:" << static_cast<int>(sep.r) << " G:" << static_cast<int>(sep.g)
               << " B:" << static_cast<int>(sep.b) << "\n"
               << "Suggestion: Use ExplicitColor strategy with magenta (255,0,255)";
            throwException(os.str());
        }

        for (size_t k = 0; k < glyphs.size(); ++k) {
            mGlyph.at(static_cast<unsigned char>(glyphs.at(k))) = found.at(k);
        }

        if (config.verbose) {
            std::cerr << "[ImageFont] Loaded '" << mFilename << "' ExpectedGlyphs=" << expected
                      << " Found=" << found.size() << " Separator=R:" << static_cast<int>(sep.r)
                      << " G:" << static_cast<int>(sep.g) << " B:" << static_cast<int>(sep.b) << "\n";
            for (char const glyph : glyphs) {
                unsigned char const c = static_cast<unsigned char>(glyph);
                Rectangle const & r   = mGlyph.at(c);
                std::cerr << "  glyph '" << glyph << "' (" << static_cast<int>(c) << ") -> x=" << r.x << " y=" << r.y
                          << " w=" << r.width << " h=" << r.height << "\n";
            }
        }

        mHeight = std::accumulate(found.begin(), found.end(), 0, [](int maxHeight, auto const & r) {
            return std::max(maxHeight, r.height);
        });

        cacheSourcePixels();
        mImage->convertToDisplayFormat();
        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::ImageFont(std::string const & filename, std::string const & glyphs) :
        mImage(Image::load(filename, false)), mFilename(filename)
    {

        Color const separator = mImage->getPixel(0, 0);

        // Find the starting point for glyphs in the image
        int startColumn = 0;
        for (; startColumn < mImage->getWidth(); ++startColumn) {
            if (separator != mImage->getPixel(startColumn, 0)) {
                break;
            }
        }

        // Check for corrupt image (all pixels are separator color)
        if (startColumn >= mImage->getWidth()) {
            throwException("Corrupt image.");
        }

        // Find the height of glyphs
        int height = 0;
        for (int k = 0; k < mImage->getHeight(); ++k) {
            if (separator == mImage->getPixel(startColumn, k)) {
                break;
            }
            ++height;
        }

        mHeight = height;

        int x = 0;
        int y = 0;

        // Scan for all glyphs
        for (char const glyph : glyphs) {
            auto const k = static_cast<unsigned char>(glyph);
            mGlyph.at(k) = scanForGlyph(k, x, y, separator);
            // Update x and y with new coordinates.
            x = mGlyph.at(k).x + mGlyph.at(k).width;
            y = mGlyph.at(k).y;
        }

        cacheSourcePixels();
        mImage->convertToDisplayFormat();

        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::ImageFont(Image* image, std::string const & glyphs) : mFilename("Image*")
    {

        if (image == nullptr) {
            throwException("Font image is nullptr.");
        }
        mImage = image;

        Color const separator = mImage->getPixel(0, 0);

        int k = 0;
        for (; k < mImage->getWidth() && separator == mImage->getPixel(k, 0); ++k) {
        }

        if (k >= mImage->getWidth()) {
            throwException("Corrupt image.");
        }

        int m = 0;
        for (; m < mImage->getHeight(); ++m) {
            if (separator == mImage->getPixel(k, m)) {
                break;
            }
        }

        mHeight = m;
        int x   = 0;
        int y   = 0;

        for (char const glyphChar : glyphs) {
            auto const glyph = static_cast<unsigned char>(glyphChar);
            mGlyph.at(glyph) = scanForGlyph(glyph, x, y, separator);
            // Update x and y with new coordinates.
            x = mGlyph.at(glyph).x + mGlyph.at(glyph).width;
            y = mGlyph.at(glyph).y;
        }

        cacheSourcePixels();
        mImage->convertToDisplayFormat();

        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::ImageFont(Image* image, std::string const & glyphs, ImageFontConfig const & config) : mFilename("Image*")
    {
        if (image == nullptr) {
            throwException("Font image is nullptr.");
        }
        mImage = image;

        int const expected = static_cast<int>(glyphs.size());
        Color sep          = resolveSeparator(mImage, config);

        auto found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);

        if (config.strategy == SeparatorStrategy::Auto && static_cast<int>(found.size()) < expected * 0.8) {
            sep   = getBorderDominantColor(mImage);
            found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);
        }

        if (std::cmp_less(found.size(), expected)) {
            std::ostringstream os;
            os << "Image " << mFilename << " is corrupt or uses wrong separator.\n"
               << "Expected: " << expected << " glyphs, Found: " << found.size() << "\n"
               << "Detected separator: R:" << static_cast<int>(sep.r) << " G:" << static_cast<int>(sep.g)
               << " B:" << static_cast<int>(sep.b) << "\n"
               << "Suggestion: Use ExplicitColor strategy with magenta (255,0,255)";
            throwException(os.str());
        }

        for (size_t k = 0; k < glyphs.size(); ++k) {
            mGlyph.at(static_cast<unsigned char>(glyphs.at(k))) = found.at(k);
        }

        mHeight = std::accumulate(found.begin(), found.end(), 0, [](int maxHeight, auto const & r) {
            return std::max(maxHeight, r.height);
        });

        cacheSourcePixels();
        mImage->convertToDisplayFormat();
        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::ImageFont(std::string const & filename, unsigned char glyphsFrom, unsigned char glyphsTo) :
        mImage(Image::load(filename, false)), mFilename(filename)
    {

        Color const separator = mImage->getPixel(0, 0);

        int k = 0;
        for (; separator == mImage->getPixel(k, 0) && k < mImage->getWidth(); ++k) {
        }

        if (k >= mImage->getWidth()) {
            throwException("Corrupt image.");
        }

        int m = 0;
        for (; m < mImage->getHeight(); ++m) {
            if (separator == mImage->getPixel(k, m)) {
                break;
            }
        }

        mHeight = m;
        int x   = 0;
        int y   = 0;

        for (int g = static_cast<int>(glyphsFrom); std::cmp_less_equal(g, glyphsTo); ++g) {
            mGlyph.at(static_cast<size_t>(g)) = scanForGlyph(static_cast<unsigned char>(g), x, y, separator);
            // Update x and y with new coordinates.
            x = mGlyph.at(static_cast<size_t>(g)).x + mGlyph.at(static_cast<size_t>(g)).width;
            y = mGlyph.at(static_cast<size_t>(g)).y;
        }

        cacheSourcePixels();
        mImage->convertToDisplayFormat();

        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::ImageFont(
        std::string const & filename,
        unsigned char glyphsFrom,
        unsigned char glyphsTo,
        ImageFontConfig const & config) :
        mImage(Image::load(filename, false)), mFilename(filename)
    {
        if (mImage == nullptr) {
            throwException(std::string("Failed to load image: ") + filename);
        }

        int const expected = static_cast<int>(glyphsTo) - static_cast<int>(glyphsFrom) + 1;
        Color sep          = resolveSeparator(mImage, config);

        auto found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);

        if (config.strategy == SeparatorStrategy::Auto && static_cast<int>(found.size()) < expected * 0.8) {
            sep   = getBorderDominantColor(mImage);
            found = scanGlyphs(mImage, expected, sep, config.glyphPadding, config.verbose);
        }

        if (std::cmp_less(found.size(), expected)) {
            std::ostringstream os;
            os << "Image " << mFilename << " is corrupt or uses wrong separator.\n"
               << "Expected: " << expected << " glyphs, Found: " << found.size() << "\n"
               << "Detected separator: R:" << static_cast<int>(sep.r) << " G:" << static_cast<int>(sep.g)
               << " B:" << static_cast<int>(sep.b) << "\n"
               << "Suggestion: Use ExplicitColor strategy with magenta (255,0,255)";
            throwException(os.str());
        }

        for (int k = 0; k < expected; ++k) {
            int const glyph                            = static_cast<int>(glyphsFrom) + k;
            mGlyph.at(static_cast<std::size_t>(glyph)) = found.at(static_cast<std::size_t>(k));
        }

        mHeight = std::accumulate(found.begin(), found.end(), 0, [](int maxH, auto const & r) {
            return std::max(maxH, r.height);
        });

        cacheSourcePixels();
        mImage->convertToDisplayFormat();
        mRowSpacing   = 0;
        mGlyphSpacing = 0;
    }

    ImageFont::~ImageFont()
    {
        delete mImage;
    }

    void ImageFont::cacheSourcePixels()
    {
        mSourceWidth  = mImage->getWidth();
        mSourceHeight = mImage->getHeight();
        mSourcePixels.clear();
        mSourcePixels.reserve(static_cast<std::size_t>(mSourceWidth) * static_cast<std::size_t>(mSourceHeight));

        for (int y = 0; y < mSourceHeight; ++y) {
            for (int x = 0; x < mSourceWidth; ++x) {
                mSourcePixels.push_back(mImage->getPixel(x, y));
            }
        }
    }

    int ImageFont::getWidth(unsigned char glyph) const
    {
        if (mGlyph.at(glyph).width == 0) {
            return mGlyph.at(static_cast<int>(' ')).width + mGlyphSpacing;
        }

        return mGlyph.at(glyph).width + mGlyphSpacing;
    }

    int ImageFont::getHeight() const
    {
        return mHeight + mRowSpacing;
    }

    int ImageFont::drawGlyph(Graphics* graphics, unsigned char glyph, int x, int y)
    {
        // This is needed for drawing the glyph in the middle
        // if we have spacing.
        int const yoffset = getRowSpacing() / 2;

        if (mGlyph.at(glyph).width == 0) {
            graphics->drawRectangle(
                x,
                y + 1 + yoffset,
                mGlyph.at(static_cast<int>(' ')).width - 1,
                mGlyph.at(static_cast<int>(' ')).height - 2);

            return mGlyph.at(static_cast<int>(' ')).width + mGlyphSpacing;
        }

        graphics->drawImage(
            mImage,
            mGlyph.at(glyph).x,
            mGlyph.at(glyph).y,
            x,
            y + yoffset,
            mGlyph.at(glyph).width,
            mGlyph.at(glyph).height);

        return mGlyph.at(glyph).width + mGlyphSpacing;
    }

    auto ImageFont::renderToSurface(std::string_view text) const -> std::unique_ptr<SDL_Surface, SDL_SurfaceDeleter>
    {
        if (text.empty()) {
            return std::unique_ptr<SDL_Surface, SDL_SurfaceDeleter>(nullptr, SDL_SurfaceDeleter{});
        }

        int const totalWidth = getWidth(std::string(text));
        int const height     = getHeight();
        int const yoffset    = mRowSpacing / 2;

        SDL_Surface* surface = SDL_CreateSurface(totalWidth, height, SDL_PIXELFORMAT_RGBA8888);
        if (surface == nullptr) {
            throwException(std::string("ImageFont::renderToSurface – ") + SDL_GetError());
        }

        // Clear to fully transparent
        SDL_FillSurfaceRect(surface, nullptr, 0);

        auto const * fmt = SDL_GetPixelFormatDetails(surface->format);

        int curX = 0;

        for (char const c : text) {
            auto const glyph    = static_cast<unsigned char>(c);
            Rectangle const & r = mGlyph.at(glyph);

            if (r.width == 0) {
                // Space or unknown glyph – advance by space width
                curX += getWidth(glyph);
                continue;
            }

            // Copy glyph pixels from the font image to the surface.
            // The image has already been converted to display format, so
            // separator-coloured pixels carry alpha=0 and will be transparent.
            if (SDL_LockSurface(surface)) {
                std::span<Uint32> const pixels(
                    static_cast<Uint32*>(surface->pixels),
                    static_cast<std::size_t>(surface->pitch / static_cast<int>(sizeof(Uint32))) *
                        static_cast<std::size_t>(surface->h));
                int const pitch = surface->pitch / static_cast<int>(sizeof(Uint32));

                for (int py = 0; py < r.height && (py + yoffset) < height; ++py) {
                    for (int px = 0; px < r.width && (curX + px) < totalWidth; ++px) {
                        int const sourceX = r.x + px;
                        int const sourceY = r.y + py;
                        if (sourceX >= mSourceWidth || sourceY >= mSourceHeight) {
                            continue;
                        }

                        Color const & col = mSourcePixels.at(
                            (static_cast<std::size_t>(sourceY) * static_cast<std::size_t>(mSourceWidth)) +
                            static_cast<std::size_t>(sourceX));
                        if (col.a < 128) {
                            continue; // skip transparent / separator pixel
                        }
                        Uint32 const pixel = SDL_MapRGBA(fmt, nullptr, col.r, col.g, col.b, col.a);
                        std::size_t const pixelIndex =
                            ((static_cast<std::size_t>(py) + static_cast<std::size_t>(yoffset)) *
                             static_cast<std::size_t>(pitch)) +
                            (static_cast<std::size_t>(curX) + static_cast<std::size_t>(px));
                        pixels.subspan(pixelIndex, 1).front() = pixel;
                    }
                }

                SDL_UnlockSurface(surface);
            }

            curX += getWidth(glyph);
        }

        return std::unique_ptr<SDL_Surface, SDL_SurfaceDeleter>(surface, SDL_SurfaceDeleter{});
    }

    void ImageFont::drawString(Graphics* graphics, std::string_view text, int x, int y) const
    {
        if (graphics == nullptr || text.empty()) {
            return;
        }

        // Image fonts store their colours in the atlas. Keep those colours by
        // modulating with white, while still honouring the Graphics opacity
        // applied by drawSurface().
        Color const previousColor = graphics->getColor();
        graphics->setColor(Color(255, 255, 255, 255));
        Font::drawString(graphics, text, x, y);
        graphics->setColor(previousColor);
    }

    void ImageFont::setRowSpacing(int spacing)
    {
        mRowSpacing = spacing;
    }

    int ImageFont::getRowSpacing() const
    {
        return mRowSpacing;
    }

    void ImageFont::setGlyphSpacing(int spacing)
    {
        mGlyphSpacing = spacing;
    }

    int ImageFont::getGlyphSpacing() const
    {
        return mGlyphSpacing;
    }

    Rectangle ImageFont::scanForGlyph(unsigned char glyph, int x, int y, Color const & separator)
    {
        Color color;

        // Find glyph start
        bool foundGlyphStart = false;

        while (!foundGlyphStart) {
            if (x >= mImage->getWidth()) {
                x = 0;
                y += mHeight + 1;

                if (y >= mImage->getHeight()) {
                    std::ostringstream os;
                    os << "Image " << mFilename << " with font is corrupt near character '" << glyph << "'";
                    throwException(os.str());
                }
            }

            color = mImage->getPixel(x, y);

            foundGlyphStart = (color != separator);

            if (!foundGlyphStart) {
                ++x;
            }
        }

        // Find glyph width
        int width          = 0;
        bool foundGlyphEnd = false;

        while (!foundGlyphEnd) {
            if (x + width >= mImage->getWidth()) {
                std::ostringstream os;
                os << "Image " << mFilename << " with font is corrupt near character '" << glyph << "'";
                throwException(os.str());
            }

            color = mImage->getPixel(x + width, y);

            foundGlyphEnd = (color == separator);

            if (!foundGlyphEnd) {
                ++width;
            }
        }

        // width now points to the separator pixel; glyph width is the measured width
        return {x, y, width, mHeight};
    }

    int ImageFont::getWidth(std::string_view text) const
    {
        std::size_t k = 0;
        int size      = 0;

        for (k = 0; k < text.size(); ++k) {
            size += getWidth(static_cast<unsigned char>(text.at(k)));
        }

        return size - mGlyphSpacing;
    }

    int ImageFont::getStringIndexAt(std::string_view text, int x) const
    {
        std::size_t k = 0;
        int size      = 0;

        for (k = 0; k < text.size(); ++k) {
            size += getWidth(static_cast<unsigned char>(text.at(k)));

            if (size > x) {
                return static_cast<int>(k);
            }
        }

        return static_cast<int>(text.size());
    }
} // namespace fcn
