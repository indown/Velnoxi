/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "pictures/Picture.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

namespace
{
constexpr uint32_t WIDTH = 32;
constexpr uint32_t HEIGHT = 16;
// Wider than the pixels, as a texture's pitch can be
constexpr uint32_t PITCH = (WIDTH + 4) * 4;
constexpr uint8_t PADDING = 0x5A;

std::vector<uint8_t> MakeImage(uint8_t value)
{
  std::vector<uint8_t> pixels(PITCH * HEIGHT, PADDING);
  for (uint32_t y = 0; y < HEIGHT; ++y)
    std::fill_n(pixels.begin() + y * PITCH, WIDTH * 4, value);
  return pixels;
}

uint8_t& At(std::vector<uint8_t>& pixels, uint32_t x, uint32_t y, uint32_t channel)
{
  return pixels[y * PITCH + x * 4 + channel];
}
} // namespace

TEST(TestPicture, BlurLeavesFlatImageUnchanged)
{
  auto pixels = MakeImage(200);
  const auto expected = pixels;

  CPicture::Blur(pixels.data(), WIDTH, HEIGHT, PITCH, 3.0f);

  EXPECT_EQ(pixels, expected);
}

TEST(TestPicture, BlurSpreadsAPixelEvenly)
{
  auto pixels = MakeImage(0);
  for (uint32_t channel = 0; channel < 4; ++channel)
    At(pixels, 16, 8, channel) = 255;

  CPicture::Blur(pixels.data(), WIDTH, HEIGHT, PITCH, 2.0f);

  const uint8_t centre = At(pixels, 16, 8, 0);
  EXPECT_LT(centre, 255);
  EXPECT_GT(centre, 0);
  // Falls off with distance, the same in every direction
  EXPECT_GT(centre, At(pixels, 19, 8, 0));
  EXPECT_EQ(At(pixels, 13, 8, 0), At(pixels, 19, 8, 0));
  EXPECT_EQ(At(pixels, 16, 5, 0), At(pixels, 16, 11, 0));
  // each pass rounds, so across and down may differ by a step
  EXPECT_NEAR(At(pixels, 19, 8, 0), At(pixels, 16, 11, 0), 1);
  EXPECT_EQ(At(pixels, 19, 8, 0), At(pixels, 19, 8, 3));
}

TEST(TestPicture, BlurStaysInsideTheImage)
{
  auto pixels = MakeImage(255);

  CPicture::Blur(pixels.data(), WIDTH, HEIGHT, PITCH, 4.0f);

  for (uint32_t y = 0; y < HEIGHT; ++y)
  {
    for (uint32_t x = WIDTH * 4; x < PITCH; ++x)
      EXPECT_EQ(pixels[y * PITCH + x], PADDING);
  }
}

TEST(TestPicture, BlurIgnoresNothingToDo)
{
  auto pixels = MakeImage(0);
  At(pixels, 4, 4, 0) = 255;
  const auto expected = pixels;

  CPicture::Blur(pixels.data(), WIDTH, HEIGHT, PITCH, 0.0f);
  EXPECT_EQ(pixels, expected);

  CPicture::Blur(nullptr, WIDTH, HEIGHT, PITCH, 3.0f);
}
