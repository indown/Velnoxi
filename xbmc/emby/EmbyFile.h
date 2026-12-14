/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "filesystem/OverrideFile.h"

namespace KODI::EMBY
{

/*!
 * \brief Reads the subtitle files a server keeps beside a video, see GetSubtitlePath().
 *
 * A player is handed these paths rather than the addresses on the server: it learns the
 * language and the title of a subtitle file from how the file is named, and the server names
 * them all alike.
 */
class CEmbyFile : public XFILE::COverrideFile
{
public:
  CEmbyFile();

protected:
  std::string TranslatePath(const CURL& url) override;
};

} // namespace KODI::EMBY
