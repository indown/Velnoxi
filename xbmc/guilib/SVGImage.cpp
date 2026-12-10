/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SVGImage.h"

#include "guilib/TextureFormats.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#define NANOSVG_IMPLEMENTATION
#include <nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvgrast.h>

namespace
{
constexpr float MAX_SIDE{1024.0f};

// what "1in" and the like in a drawing come to
constexpr float DPI{96.0f};
} // namespace

CSVGImage::~CSVGImage()
{
  if (m_image)
    nsvgDelete(m_image);
}

bool CSVGImage::LoadImageFromMemory(unsigned char* buffer,
                                    unsigned int bufSize,
                                    unsigned int width,
                                    unsigned int height)
{
  // the parser wants text that ends with a zero, and writes to it
  std::string svg{reinterpret_cast<const char*>(buffer), bufSize};
  m_image = nsvgParse(svg.data(), "px", DPI);

  // written so that a size which is not a number fails as well
  if (!m_image || !(m_image->width > 0.0f) || !(m_image->height > 0.0f))
    return false;

  float scale{MAX_SIDE / std::max(m_image->width, m_image->height)};
  if (width > 0)
    scale = std::min(scale, static_cast<float>(width) / m_image->width);
  if (height > 0)
    scale = std::min(scale, static_cast<float>(height) / m_image->height);

  m_width = std::max(1L, std::lround(m_image->width * scale));
  m_height = std::max(1L, std::lround(m_image->height * scale));
  m_originalWidth = m_width;
  m_originalHeight = m_height;
  m_hasAlpha = true;
  return true;
}

bool CSVGImage::Decode(unsigned char* const pixels,
                       unsigned int width,
                       unsigned int height,
                       unsigned int pitch,
                       unsigned int format)
{
  if (!m_image || format != XB_FMT_A8R8G8B8 || width == 0 || height == 0)
    return false;

  NSVGrasterizer* rasterizer{nsvgCreateRasterizer()};
  if (!rasterizer)
    return false;

  const float scale{std::min(static_cast<float>(width) / m_image->width,
                             static_cast<float>(height) / m_image->height)};
  nsvgRasterize(rasterizer, m_image, 0.0f, 0.0f, scale, pixels, width, height, pitch);
  nsvgDeleteRasterizer(rasterizer);

  // drawn as RGBA, wanted as BGRA
  for (unsigned int y = 0; y < height; ++y)
  {
    unsigned char* row{pixels + static_cast<size_t>(y) * pitch};
    for (unsigned int x = 0; x < width; ++x)
      std::swap(row[x * 4], row[x * 4 + 2]);
  }
  return true;
}

bool CSVGImage::CreateThumbnailFromSurface(unsigned char* bufferin,
                                           unsigned int width,
                                           unsigned int height,
                                           unsigned int format,
                                           unsigned int pitch,
                                           const std::string& destFile,
                                           unsigned char*& bufferout,
                                           unsigned int& bufferoutSize)
{
  return false;
}
