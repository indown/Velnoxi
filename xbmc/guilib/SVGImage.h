/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "guilib/iimage.h"

struct NSVGimage;

/*!
 * \brief Decodes SVG images by drawing them.
 *
 * A drawing has no size in pixels of its own. It is drawn as large as the texture it is for
 * allows, up to a size beyond which a logo, which is what these images mostly are, gains nothing.
 */
class CSVGImage : public IImage
{
public:
  CSVGImage() = default;
  ~CSVGImage() override;

  bool LoadImageFromMemory(unsigned char* buffer,
                           unsigned int bufSize,
                           unsigned int width,
                           unsigned int height) override;
  bool Decode(unsigned char* const pixels,
              unsigned int width,
              unsigned int height,
              unsigned int pitch,
              unsigned int format) override;
  bool CreateThumbnailFromSurface(unsigned char* bufferin,
                                  unsigned int width,
                                  unsigned int height,
                                  unsigned int format,
                                  unsigned int pitch,
                                  const std::string& destFile,
                                  unsigned char*& bufferout,
                                  unsigned int& bufferoutSize) override;

private:
  NSVGimage* m_image{nullptr};
};
