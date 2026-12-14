/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbySegments.h"

#include "EmbyItems.h"
#include "utils/Variant.h"

#include <string>

using namespace KODI::EMBY;

namespace
{
// Without a mark, this much of the end of a video is taken to be its credits
constexpr double UNMARKED_CREDITS{30.0};

// Shorter videos than this are not expected to end in credits of that length
constexpr double MINIMUM_DURATION{300.0};
} // namespace

Segments KODI::EMBY::GetSegments(const CVariant& chapters)
{
  Segments segments;
  for (auto it = chapters.begin_array(); it != chapters.end_array(); ++it)
  {
    const std::string type{(*it)["MarkerType"].asString()};
    const double position{static_cast<double>((*it)["StartPositionTicks"].asInteger()) /
                          TICKS_PER_SECOND};
    if (type == "IntroStart")
      segments.introStart = position;
    else if (type == "IntroEnd")
      segments.introEnd = position;
    else if (type == "CreditsStart")
      segments.creditsStart = position;
  }
  return segments;
}

Segment KODI::EMBY::FindSegment(const Segments& segments, double position, double duration)
{
  if (segments.introStart >= 0.0 && position >= segments.introStart &&
      position < segments.introEnd)
    return Segment::INTRO;

  double creditsStart{segments.creditsStart};
  if (creditsStart < 0.0 && duration >= MINIMUM_DURATION)
    creditsStart = duration - UNMARKED_CREDITS;
  if (creditsStart >= 0.0 && position >= creditsStart && position < duration)
    return Segment::CREDITS;

  return Segment::NONE;
}
