/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "FileItem.h"
#include "URL.h"
#include "emby/EmbyClient.h"
#include "emby/EmbyItems.h"
#include "emby/EmbyPlayback.h"
#include "media/MediaType.h"
#include "utils/Variant.h"
#include "video/VideoInfoTag.h"

#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
const std::string API{"http://emby.test:8096/emby"};
const std::string PLAY_SESSION{"00000000000000000000000000000001"};

class TestEmbyPlayback : public testing::Test
{
protected:
  //! \brief An item as a list has it: already described.
  static CFileItem ListedItem(const std::string& itemId)
  {
    CFileItem item{GetItemPath(SERVER.id, itemId), false};
    item.GetVideoInfoTag()->m_type = MediaTypeMovie;
    item.SetProperty("emby.id", itemId);
    return item;
  }

  CTransport m_transport;
  const CEmbyClient m_client{SERVER, DEVICE, m_transport};
};
} // namespace

TEST_F(TestEmbyPlayback, PlaysTheFileAsTheServerHasIt)
{
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{ListedItem("136")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(item.GetPath(), GetItemPath(SERVER.id, "136"));
  EXPECT_EQ(item.GetDynPath(), API + "/Videos/136/stream.mkv?static=true"
                                     "&MediaSourceId=mediasource_136&api_key=test-token");

  ASSERT_EQ(m_transport.m_requests.size(), 1U);
  const HttpRequest& request{m_transport.m_requests[0]};
  EXPECT_TRUE(request.post);
  EXPECT_EQ(CURL{request.url}.GetOption("UserId"), SERVER.userId);
}

TEST_F(TestEmbyPlayback, AddsExternalSubtitles)
{
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{ListedItem("136")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  const std::string subtitles{API + "/Videos/136/mediasource_136/Subtitles/"};
  EXPECT_EQ(item.GetProperty("subtitle:1").asString(),
            subtitles + "2/Stream.ass?api_key=test-token");
  EXPECT_EQ(item.GetProperty("subtitle:2").asString(),
            subtitles + "3/Stream.srt?api_key=test-token");
  EXPECT_EQ(item.GetProperty("subtitle:3").asString(),
            subtitles + "4/Stream.srt?api_key=test-token");
  EXPECT_FALSE(item.HasProperty("subtitle:4"));
  EXPECT_TRUE(item.GetProperty("no-ext-subs-scan").asBoolean());
}

TEST_F(TestEmbyPlayback, PlaysTheFirstOfSeveralVersions)
{
  m_transport.Answer("/Items/159/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-versions.json"));
  CFileItem item{ListedItem("159")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(CURL{item.GetDynPath()}.GetOption("MediaSourceId"), "mediasource_158");
  EXPECT_FALSE(item.HasProperty("subtitle:1"));
}

TEST_F(TestEmbyPlayback, APathLearnsWhereToResume)
{
  m_transport.Answer("/Users/" + SERVER.userId + "/Items/7", HTTP_OK,
                     R"({"Name": "A film", "Id": "7", "Type": "Movie", "RunTimeTicks": 6000000000,
                         "UserData": {"PlaybackPositionTicks": 1200000000}})");
  CFileItem item{GetItemPath(SERVER.id, "7"), false};

  ASSERT_TRUE(LoadDetails(m_client, item));

  EXPECT_EQ(item.GetLabel(), "A film");
  EXPECT_DOUBLE_EQ(item.GetVideoInfoTag()->GetResumePoint().timeInSeconds, 120.0);
}

TEST_F(TestEmbyPlayback, APathLearnsWhichSeriesItsEpisodeIsOf)
{
  m_transport.Answer("/Users/" + SERVER.userId + "/Items/9", HTTP_OK,
                     R"({"Name": "An episode", "Id": "9", "Type": "Episode", "SeriesId": "1112",
                         "SeasonId": "1122"})");
  CFileItem item{GetItemPath(SERVER.id, "9"), false};

  ASSERT_TRUE(LoadDetails(m_client, item));

  EXPECT_EQ(item.GetProperty("emby.seriesid").asString(), "1112");
}

TEST_F(TestEmbyPlayback, DescribesAnItemThatIsOnlyAPath)
{
  m_transport.Answer("/Users/" + SERVER.userId + "/Items/136", HTTP_OK, LoadRecording("item.json"));
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{GetItemPath(SERVER.id, "136"), false};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(m_transport.m_requests.size(), 2U);
  EXPECT_EQ(item.GetLabel(), "寻龙记");
  ASSERT_TRUE(item.HasVideoInfoTag());
  EXPECT_EQ(item.GetVideoInfoTag()->m_type, MediaTypeMovie);
  EXPECT_EQ(item.GetVideoInfoTag()->m_strTitle, "寻龙记");
  EXPECT_EQ(item.GetVideoInfoTag()->GetDuration(), 720U);
  EXPECT_FALSE(item.GetArt("poster").empty());
  EXPECT_FALSE(item.GetDynPath().empty());
}

TEST_F(TestEmbyPlayback, DescribesAnItemTheVideoLibraryOnlyKnowsTheFileOf)
{
  m_transport.Answer("/Users/" + SERVER.userId + "/Items/136", HTTP_OK, LoadRecording("item.json"));
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{GetItemPath(SERVER.id, "136"), false};
  item.GetVideoInfoTag()->SetPlayCount(3);

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(item.GetVideoInfoTag()->m_strTitle, "寻龙记");
  EXPECT_EQ(item.GetProperty("emby.id").asString(), "136");
}

TEST_F(TestEmbyPlayback, FailsWithoutAnythingToPlay)
{
  CFileItem item{ListedItem("136")};

  // the server does not know the item
  EXPECT_FALSE(PrepareForPlayback(m_client, item));

  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK, R"({"MediaSources": []})");
  EXPECT_FALSE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(item.GetDynPath(), item.GetPath());
}

TEST_F(TestEmbyPlayback, OnlyItemsCanBePlayed)
{
  CFileItem folder{"emby://" + SERVER.id + "/series/1112/", true};

  EXPECT_FALSE(PrepareForPlayback(m_client, folder));
  EXPECT_TRUE(m_transport.m_requests.empty());
}

TEST_F(TestEmbyPlayback, ReportsWhereAndInWhichSession)
{
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{ListedItem("136")};
  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  const CVariant progress{MakePlaybackReport(item, 252.5, true, "Pause")};
  EXPECT_EQ(progress["ItemId"].asString(), "136");
  EXPECT_EQ(progress["MediaSourceId"].asString(), "mediasource_136");
  EXPECT_EQ(progress["PlaySessionId"].asString(), PLAY_SESSION);
  EXPECT_EQ(progress["PositionTicks"].asInteger(), 2525000000);
  EXPECT_TRUE(progress["IsPaused"].asBoolean());
  EXPECT_EQ(progress["EventName"].asString(), "Pause");

  const CVariant stopped{MakePlaybackReport(item, 0.0, false, "")};
  EXPECT_EQ(stopped["PositionTicks"].asInteger(), 0);
  EXPECT_FALSE(stopped["IsPaused"].asBoolean());
  EXPECT_FALSE(stopped.isMember("EventName"));
}
