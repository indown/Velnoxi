/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

class CVariant;

namespace KODI::EMBY
{

/*!
 * \brief Where a server says the intro of a video is and where its credits begin, in seconds.
 *
 * What it says nothing about is negative.
 */
struct Segments
{
  double introStart{-1.0};
  double introEnd{-1.0};
  double creditsStart{-1.0};
};

//! \brief Read the marks among the chapters of a version of an item, as the API lists them.
Segments GetSegments(const CVariant& chapters);

enum class Segment
{
  NONE,
  INTRO,
  CREDITS,
};

/*!
 * \brief The marked part of a video that a position is in.
 * \param duration how long the video is. Of a video whose credits are not marked, the end
 * counts as them, unless it is too short for that to be likely.
 */
Segment FindSegment(const Segments& segments, double position, double duration);

} // namespace KODI::EMBY
