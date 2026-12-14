/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "emby/EmbySegments.h"
#include "utils/JSONVariantParser.h"
#include "utils/Variant.h"

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
//! \brief The marks of the episode whose intro is from 0:35 to 1:20 and whose credits begin at
//! 7:20, eight minutes long.
Segments MarkedEpisode()
{
  CVariant playbackInfo;
  CJSONVariantParser::Parse(LoadRecording("playbackinfo-segments.json"), playbackInfo);
  return GetSegments(playbackInfo["MediaSources"][0]["Chapters"]);
}

constexpr double DURATION{480.0};
} // namespace

TEST(TestEmbySegments, ReadsTheMarksAmongTheChapters)
{
  const Segments segments{MarkedEpisode()};

  EXPECT_DOUBLE_EQ(segments.introStart, 35.0);
  EXPECT_DOUBLE_EQ(segments.introEnd, 80.0);
  EXPECT_DOUBLE_EQ(segments.creditsStart, 440.0);
}

TEST(TestEmbySegments, NothingIsMarkedAmongPlainChapters)
{
  CVariant chapters;
  CJSONVariantParser::Parse(R"([{"StartPositionTicks": 0, "MarkerType": "Chapter"},
                                {"StartPositionTicks": 3000000000, "MarkerType": "Chapter"}])",
                            chapters);
  const Segments segments{GetSegments(chapters)};

  EXPECT_LT(segments.introStart, 0.0);
  EXPECT_LT(segments.introEnd, 0.0);
  EXPECT_LT(segments.creditsStart, 0.0);
  EXPECT_EQ(FindSegment(segments, 0.0, 3600.0), Segment::NONE);
}

TEST(TestEmbySegments, FindsThePartAPositionIsIn)
{
  const Segments segments{MarkedEpisode()};

  EXPECT_EQ(FindSegment(segments, 0.0, DURATION), Segment::NONE);
  EXPECT_EQ(FindSegment(segments, 34.9, DURATION), Segment::NONE);
  EXPECT_EQ(FindSegment(segments, 35.0, DURATION), Segment::INTRO);
  EXPECT_EQ(FindSegment(segments, 79.9, DURATION), Segment::INTRO);
  EXPECT_EQ(FindSegment(segments, 80.0, DURATION), Segment::NONE);
  EXPECT_EQ(FindSegment(segments, 439.9, DURATION), Segment::NONE);
  EXPECT_EQ(FindSegment(segments, 440.0, DURATION), Segment::CREDITS);
  EXPECT_EQ(FindSegment(segments, 479.9, DURATION), Segment::CREDITS);
  EXPECT_EQ(FindSegment(segments, DURATION, DURATION), Segment::NONE);
}

TEST(TestEmbySegments, TheEndCountsAsCreditsThatAreNotMarked)
{
  const Segments unmarked;

  EXPECT_EQ(FindSegment(unmarked, 2669.9, 2700.0), Segment::NONE);
  EXPECT_EQ(FindSegment(unmarked, 2670.0, 2700.0), Segment::CREDITS);

  // a clip of a few minutes has no credits to speak of
  EXPECT_EQ(FindSegment(unmarked, 170.0, 180.0), Segment::NONE);

  // how long it is may not be known yet
  EXPECT_EQ(FindSegment(unmarked, 170.0, 0.0), Segment::NONE);
}
