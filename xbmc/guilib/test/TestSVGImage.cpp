/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "guilib/SVGImage.h"
#include "guilib/TextureFormats.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace
{
// twice as wide as high, the left half red and the right half left empty
constexpr const char* HALF_RED{
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20">)"
    R"(<rect x="0" y="0" width="20" height="20" fill="#ff0000"/></svg>)"};

bool Load(CSVGImage& image, std::string svg, unsigned int width, unsigned int height)
{
  return image.LoadImageFromMemory(reinterpret_cast<unsigned char*>(svg.data()), svg.size(), width,
                                   height);
}

//! \brief The bytes of one pixel, in the order textures keep them: blue, green, red, alpha.
std::array<uint8_t, 4> PixelAt(const std::vector<uint8_t>& pixels,
                               unsigned int pitch,
                               unsigned int x,
                               unsigned int y)
{
  const size_t at{static_cast<size_t>(y) * pitch + x * 4};
  return {pixels[at], pixels[at + 1], pixels[at + 2], pixels[at + 3]};
}
} // namespace

TEST(TestSVGImage, IsDrawnAsLargeAsAsked)
{
  CSVGImage image;
  ASSERT_TRUE(Load(image, HALF_RED, 400, 400));

  EXPECT_EQ(image.Width(), 400U);
  EXPECT_EQ(image.Height(), 200U);
  EXPECT_TRUE(image.hasAlpha());
}

TEST(TestSVGImage, IsNotDrawnLargerThanALogoNeeds)
{
  CSVGImage image;
  ASSERT_TRUE(Load(image, HALF_RED, 8192, 8192));

  EXPECT_EQ(image.Width(), 1024U);
  EXPECT_EQ(image.Height(), 512U);
}

TEST(TestSVGImage, DrawsShapesAndLeavesTheRestTransparent)
{
  CSVGImage image;
  ASSERT_TRUE(Load(image, HALF_RED, 400, 400));

  // a texture's rows can be longer than the picture
  const unsigned int pitch{416 * 4};
  std::vector<uint8_t> pixels(pitch * 200, 0x5A);
  ASSERT_TRUE(image.Decode(pixels.data(), 400, 200, pitch, XB_FMT_A8R8G8B8));

  EXPECT_EQ(PixelAt(pixels, pitch, 100, 100), (std::array<uint8_t, 4>{0, 0, 255, 255}));
  EXPECT_EQ(PixelAt(pixels, pitch, 300, 100)[3], 0);
}

TEST(TestSVGImage, DrawsAtTheSizeTheTextureSettledOn)
{
  CSVGImage image;
  ASSERT_TRUE(Load(image, HALF_RED, 400, 400));

  const unsigned int pitch{112 * 4};
  std::vector<uint8_t> pixels(pitch * 50, 0x5A);
  ASSERT_TRUE(image.Decode(pixels.data(), 100, 50, pitch, XB_FMT_A8R8G8B8));

  EXPECT_EQ(PixelAt(pixels, pitch, 25, 25), (std::array<uint8_t, 4>{0, 0, 255, 255}));
  EXPECT_EQ(PixelAt(pixels, pitch, 75, 25)[3], 0);
}

TEST(TestSVGImage, RejectsWhatIsNoDrawing)
{
  CSVGImage html;
  EXPECT_FALSE(Load(html, "<html><body>Not found</body></html>", 400, 400));

  CSVGImage sizeless;
  EXPECT_FALSE(Load(sizeless, R"(<svg xmlns="http://www.w3.org/2000/svg"></svg>)", 400, 400));

  CSVGImage neverLoaded;
  std::vector<uint8_t> pixels(16 * 4 * 4);
  EXPECT_FALSE(neverLoaded.Decode(pixels.data(), 4, 4, 16 * 4, XB_FMT_A8R8G8B8));
}
