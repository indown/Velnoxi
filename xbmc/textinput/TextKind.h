/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

namespace KODI::TEXTINPUT
{

//! \brief What a text is for, which decides the keys a keyboard offers
enum class TextKind
{
  PLAIN,
  SEARCH,
  ADDRESS,
  PASSWORD,
  USERNAME,
};

} // namespace KODI::TEXTINPUT
