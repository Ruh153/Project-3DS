/*
    Copyright 2026 Project 3DS contributors

    This file is part of Project 3DS, a derivative work of Project DS
    <https://github.com/Hydr8gon/Project-DS>.

    SPDX-License-Identifier: GPL-3.0-or-later
    This file is licensed under the GNU General Public License, version 3 or
    later. It is distributed in the hope that it will be useful, but WITHOUT
    ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
    FITNESS FOR A PARTICULAR PURPOSE. See LICENSE for the full licence text.
*/

#ifndef P3DS_THEME_H
#define P3DS_THEME_H

#include <cstdint>

namespace p3ds {
namespace theme {

/** Packs a colour the way citro2d does, as 0xAABBGGRR. */
constexpr uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a = 255)
{
    return (a << 24) | (b << 16) | (g << 8) | r;
}

/** The same colour with another opacity. */
constexpr uint32_t withAlpha(uint32_t colour, uint32_t a)
{
    return (colour & 0x00FFFFFF) | (a << 24);
}

/**
 * A multiplier for the size of every line of text in the interface. 1.0 is
 * the size the original game used; raise it if the text looks too small on
 * the console, lower it if lines run into each other.
 */
constexpr float TextZoom = 1.0f;

// The "neon night" palette: a deep navy base lit by cyan and magenta
constexpr uint32_t BackdropTop    = rgba(0x04, 0x06, 0x16);
constexpr uint32_t BackdropBottom = rgba(0x0B, 0x14, 0x34);
constexpr uint32_t Grid           = rgba(0x28, 0xF0, 0xFF, 22);
constexpr uint32_t Scan           = rgba(0x28, 0xF0, 0xFF, 34);

constexpr uint32_t Cyan           = rgba(0x28, 0xF0, 0xFF);
constexpr uint32_t Magenta        = rgba(0xFF, 0x2F, 0xB9);
constexpr uint32_t Ice            = rgba(0xE6, 0xF7, 0xFF);
constexpr uint32_t Dim            = rgba(0x6C, 0x86, 0xA8);
constexpr uint32_t Gold           = rgba(0xFF, 0xE1, 0x4D);
constexpr uint32_t Mint           = rgba(0x3C, 0xFF, 0x9A);
constexpr uint32_t Alert          = rgba(0xFF, 0x38, 0x60);

constexpr uint32_t PanelFill      = rgba(0x0E, 0x1A, 0x3A, 190);
constexpr uint32_t PanelSelected  = rgba(0x10, 0x3A, 0x5E, 235);
constexpr uint32_t PanelDeep      = rgba(0x06, 0x0C, 0x20, 225);

// The "Future Tone" menu: pale sky, gold list bars and Miku teal
constexpr uint32_t SkyTop         = rgba(0xF6, 0xFC, 0xFF);
constexpr uint32_t SkyBottom      = rgba(0x9F, 0xC6, 0xDA);
constexpr uint32_t Navy           = rgba(0x10, 0x26, 0x3A);
constexpr uint32_t Teal           = rgba(0x39, 0xC5, 0xBB);
constexpr uint32_t White          = rgba(0xFF, 0xFF, 0xFF);
constexpr uint32_t Shadow         = rgba(0x2A, 0x18, 0x00, 210);
constexpr uint32_t BarTop         = rgba(0xF2, 0xC6, 0x58, 235);
constexpr uint32_t BarBottom      = rgba(0xB8, 0x7A, 0x1C, 235);
constexpr uint32_t BarSelTop      = rgba(0xFF, 0xEA, 0x90);
constexpr uint32_t BarSelBottom   = rgba(0xF0, 0xA8, 0x10);
constexpr uint32_t Pink           = rgba(0xFF, 0x4F, 0xA3);
constexpr uint32_t LifeTop        = rgba(0xB4, 0xFF, 0x4A);
constexpr uint32_t LifeBottom     = rgba(0x2E, 0xC8, 0x4A);

/** The colours of the difficulty tabs: Easy to Extra Extreme. */
constexpr uint32_t Difficulty[5] =
{
    rgba(0x20, 0xE0, 0xFF), // Easy
    rgba(0x3C, 0xFF, 0x9A), // Normal
    rgba(0xFF, 0xC0, 0x2E), // Hard
    rgba(0xFF, 0x38, 0x60), // Extreme
    rgba(0xC0, 0x50, 0xFF)  // Extra Extreme
};

} // namespace theme
} // namespace p3ds

#endif // P3DS_THEME_H
