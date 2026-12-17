/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <string>
#include <vector>

namespace KODI::TEXTINPUT
{

//! \brief The rows of squares of a QR code, true for black
using QRCode = std::vector<std::vector<bool>>;

/*!
 * \brief Make the QR code of an address.
 *
 * Digits, capitals and the signs of an address take less room than other characters, so an address
 * that has nothing else behind its "http://" makes a code of fewer and larger squares.
 */
QRCode MakeQRCode(const std::string& address);

/*!
 * \brief Write a QR code to a picture, black on white, without the white margin readers ask for.
 */
bool WriteQRCode(const QRCode& code, const std::string& file);

} // namespace KODI::TEXTINPUT
