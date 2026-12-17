/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "QRCode.h"

#include "pictures/Picture.h"

#include <cstddef>
#include <cstdint>

#include <qrcodegen.hpp>

using namespace KODI::TEXTINPUT;
using qrcodegen::QrCode;
using qrcodegen::QrSegment;

namespace
{
constexpr size_t SQUARE{10}; // pixels
constexpr uint32_t BLACK{0xFF000000};
constexpr uint32_t WHITE{0xFFFFFFFF};

QrCode Encode(const std::string& address)
{
  const size_t separator{address.find("://")};
  if (separator != std::string::npos)
  {
    const std::string scheme{address.substr(0, separator + 3)};
    const std::string rest{address.substr(separator + 3)};
    if (QrSegment::isAlphanumeric(rest.c_str()))
      return QrCode::encodeSegments({QrSegment::makeBytes({scheme.begin(), scheme.end()}),
                                     QrSegment::makeAlphanumeric(rest.c_str())},
                                    QrCode::Ecc::LOW);
  }
  return QrCode::encodeText(address.c_str(), QrCode::Ecc::LOW);
}
} // namespace

QRCode KODI::TEXTINPUT::MakeQRCode(const std::string& address)
{
  const QrCode code{Encode(address)};
  QRCode rows(code.getSize(), std::vector<bool>(code.getSize()));
  for (int y = 0; y < code.getSize(); ++y)
  {
    for (int x = 0; x < code.getSize(); ++x)
      rows[y][x] = code.getModule(x, y);
  }
  return rows;
}

bool KODI::TEXTINPUT::WriteQRCode(const QRCode& code, const std::string& file)
{
  const size_t side{code.size() * SQUARE};
  std::vector<uint32_t> pixels(side * side);
  for (size_t y = 0; y < side; ++y)
  {
    for (size_t x = 0; x < side; ++x)
      pixels[y * side + x] = code[y / SQUARE][x / SQUARE] ? BLACK : WHITE;
  }
  return CPicture::CreateThumbnailFromSurface(reinterpret_cast<const unsigned char*>(pixels.data()),
                                              static_cast<int>(side), static_cast<int>(side),
                                              static_cast<int>(side * sizeof(uint32_t)), file);
}
