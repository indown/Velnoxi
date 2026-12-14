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
#include "cores/VideoSettings.h"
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
  static CFileItem ListedItem(const std::string& itemId, const PlaybackChoices& choices = {})
  {
    CFileItem item{GetItemPath(SERVER.id, itemId, choices), false};
    item.GetVideoInfoTag()->m_type = MediaTypeMovie;
    item.SetProperty("emby.id", itemId);
    return item;
  }

  //! \brief The film with three sound tracks (1 to 3), three subtitles inside the video (4 to
  //! 6) and one in a file beside it (7), got ready with what its path asks for.
  CFileItem FilmWithManyStreams(const PlaybackChoices& choices = {})
  {
    m_transport.Answer("/Items/157/PlaybackInfo", HTTP_OK,
                       LoadRecording("playbackinfo-streams.json"));
    CFileItem item{ListedItem("157", choices)};
    EXPECT_TRUE(PrepareForPlayback(m_client, item));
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
                                     "&MediaSourceId=mediasource_136&api_key=test-token"
                                     "|reuse-redirect=false");

  ASSERT_EQ(m_transport.m_requests.size(), 1U);
  const HttpRequest& request{m_transport.m_requests[0]};
  EXPECT_TRUE(request.post);
  EXPECT_EQ(CURL{request.url}.GetOption("UserId"), SERVER.userId);
}

TEST_F(TestEmbyPlayback, ReadsAVersionThatIsElsewhereFromThere)
{
  m_transport.Answer("/Items/1468/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-remote.json"));
  CFileItem item{ListedItem("1468")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(item.GetDynPath(), "http://files.test:8096/emby/Videos/142/stream.mkv?static=true"
                               "&api_key=test-token|reuse-redirect=false");
  EXPECT_EQ(MakePlaybackReport(item, {}, "")["PlayMethod"].asString(), "DirectPlay");
}

TEST_F(TestEmbyPlayback, SendsTheHeadersAnAddressElsewhereAsksFor)
{
  m_transport.Answer(
      "/Items/9/PlaybackInfo", HTTP_OK,
      R"({"PlaySessionId": "1",
          "MediaSources": [{"Id": "s", "Protocol": "Http", "IsRemote": true,
                            "Path": "https://files.test/film.mkv?sign=abc",
                            "RequiredHttpHeaders": {"User-Agent": "Emby"}}]})");
  CFileItem item{ListedItem("9")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  const CURL stream{item.GetDynPath()};
  EXPECT_EQ(stream.GetWithoutOptions(), "https://files.test/film.mkv");
  EXPECT_EQ(stream.GetOption("sign"), "abc");
  EXPECT_EQ(stream.GetProtocolOption("User-Agent"), "Emby");
  EXPECT_EQ(stream.GetProtocolOption("reuse-redirect"), "false");
}

TEST_F(TestEmbyPlayback, AddsExternalSubtitles)
{
  m_transport.Answer("/Items/136/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-subtitles.json"));
  CFileItem item{ListedItem("136")};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  // named after the video as the player knows it, so that it reads the rest as language
  const std::string subtitles{"emby://" + SERVER.id + "/subtitle/136/mediasource_136/"};
  EXPECT_EQ(item.GetProperty("subtitle:1").asString(), subtitles + "2/stream.zh.ass");
  EXPECT_EQ(item.GetProperty("subtitle:2").asString(), subtitles + "3/stream.zh.srt");
  EXPECT_EQ(item.GetProperty("subtitle:3").asString(), subtitles + "4/stream.en.srt");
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

TEST_F(TestEmbyPlayback, PlaysTheVersionThePathAsksFor)
{
  m_transport.Answer("/Items/159/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-versions.json"));
  CFileItem item{ListedItem("159", {.sourceId = "mediasource_159"})};

  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  EXPECT_EQ(CURL{item.GetDynPath()}.GetOption("MediaSourceId"), "mediasource_159");
  EXPECT_EQ(MakePlaybackReport(item, {}, "")["MediaSourceId"].asString(), "mediasource_159");

  // a version that is gone
  CFileItem other{ListedItem("159", {.sourceId = "mediasource_1"})};
  ASSERT_TRUE(PrepareForPlayback(m_client, other));
  EXPECT_EQ(CURL{other.GetDynPath()}.GetOption("MediaSourceId"), "mediasource_158");
}

TEST_F(TestEmbyPlayback, StartsWithWhatTheServerPrefers)
{
  const CFileItem item{FilmWithManyStreams()};
  CVideoSettings settings;
  settings.m_SubtitleOn = true;

  SelectStreams(item, settings);

  // the first sound track and no subtitles
  EXPECT_EQ(settings.m_AudioStream, 0);
  EXPECT_FALSE(settings.m_SubtitleOn);
  EXPECT_EQ(settings.m_SubtitleStream, -1);
  EXPECT_FALSE(settings.m_isDefaultVideoSettings.value_or(true));
}

TEST_F(TestEmbyPlayback, StartsWithWhatThePathAsksFor)
{
  // the player numbers the subtitle file before the subtitles inside the video
  CVideoSettings beside;
  SelectStreams(FilmWithManyStreams({.audioIndex = 3, .subtitleIndex = 7}), beside);
  EXPECT_EQ(beside.m_AudioStream, 2);
  EXPECT_TRUE(beside.m_SubtitleOn);
  EXPECT_EQ(beside.m_SubtitleStream, 0);

  CVideoSettings inside;
  SelectStreams(FilmWithManyStreams({.subtitleIndex = 5}), inside);
  EXPECT_EQ(inside.m_AudioStream, 0);
  EXPECT_TRUE(inside.m_SubtitleOn);
  EXPECT_EQ(inside.m_SubtitleStream, 2);

  CVideoSettings none;
  none.m_SubtitleOn = true;
  SelectStreams(FilmWithManyStreams({.subtitleIndex = -1}), none);
  EXPECT_FALSE(none.m_SubtitleOn);

  // streams the version does not have
  CVideoSettings unknown;
  SelectStreams(FilmWithManyStreams({.audioIndex = 9, .subtitleIndex = 9}), unknown);
  EXPECT_EQ(unknown.m_AudioStream, -1);
  EXPECT_FALSE(unknown.m_SubtitleOn);
}

TEST_F(TestEmbyPlayback, TakesWhatWasAskedForFromThePathToPlayFrom)
{
  m_transport.Answer("/Items/157/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-streams.json"));
  CFileItem item{ListedItem("157")};
  item.SetDynPath(GetItemPath(SERVER.id, "157", {.audioIndex = 2, .subtitleIndex = 4}));
  ASSERT_TRUE(PrepareForPlayback(m_client, item));

  CVideoSettings settings;
  SelectStreams(item, settings);
  EXPECT_EQ(settings.m_AudioStream, 1);
  EXPECT_EQ(settings.m_SubtitleStream, 1);

  // played again, the item comes with where it was read from last time
  ASSERT_TRUE(PrepareForPlayback(m_client, item));
  CVideoSettings again;
  SelectStreams(item, again);
  EXPECT_EQ(again.m_AudioStream, 0);
  EXPECT_FALSE(again.m_SubtitleOn);
}

TEST_F(TestEmbyPlayback, LeavesTheStreamsOfOtherItemsAlone)
{
  CVideoSettings settings;
  settings.m_AudioStream = 4;
  settings.m_SubtitleOn = true;
  settings.m_SubtitleStream = 2;

  SelectStreams(CFileItem{"/videos/film.mkv", false}, settings);

  EXPECT_EQ(settings.m_AudioStream, 4);
  EXPECT_TRUE(settings.m_SubtitleOn);
  EXPECT_EQ(settings.m_SubtitleStream, 2);
  EXPECT_FALSE(settings.m_isDefaultVideoSettings.has_value());
}

TEST_F(TestEmbyPlayback, ReportsTheStreamsAsTheServerNumbersThem)
{
  const CFileItem item{FilmWithManyStreams()};

  const CVariant playing{MakePlaybackReport(item, {.audioStream = 2, .subtitleStream = 0}, "")};
  EXPECT_EQ(playing["AudioStreamIndex"].asInteger(), 3);
  EXPECT_EQ(playing["SubtitleStreamIndex"].asInteger(), 7);

  const CVariant inside{MakePlaybackReport(item, {.audioStream = 0, .subtitleStream = 3}, "")};
  EXPECT_EQ(inside["AudioStreamIndex"].asInteger(), 1);
  EXPECT_EQ(inside["SubtitleStreamIndex"].asInteger(), 6);

  const CVariant hidden{MakePlaybackReport(item, {.audioStream = 0, .subtitleStream = -1}, "")};
  EXPECT_EQ(hidden["SubtitleStreamIndex"].asInteger(), -1);

  // nothing is better than something wrong: the server forgets what it is not told
  const CVariant unknown{MakePlaybackReport(item, {.audioStream = 7, .subtitleStream = 7}, "")};
  EXPECT_FALSE(unknown.isMember("AudioStreamIndex"));
  EXPECT_FALSE(unknown.isMember("SubtitleStreamIndex"));

  const CVariant stopped{MakePlaybackReport(item, {.seconds = 60.0}, "")};
  EXPECT_FALSE(stopped.isMember("AudioStreamIndex"));
  EXPECT_FALSE(stopped.isMember("SubtitleStreamIndex"));
}

TEST_F(TestEmbyPlayback, KnowsTheMarkedPartsOfWhatItPlays)
{
  m_transport.Answer("/Items/1447/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-segments.json"));
  CFileItem episode{ListedItem("1447")};
  ASSERT_TRUE(PrepareForPlayback(m_client, episode));

  const Segments marked{GetPlaybackSegments(episode)};
  EXPECT_DOUBLE_EQ(marked.introStart, 35.0);
  EXPECT_DOUBLE_EQ(marked.introEnd, 80.0);
  EXPECT_DOUBLE_EQ(marked.creditsStart, 440.0);

  // a film with chapters and nothing else
  const Segments plain{GetPlaybackSegments(FilmWithManyStreams())};
  EXPECT_LT(plain.introStart, 0.0);
  EXPECT_LT(plain.introEnd, 0.0);
  EXPECT_LT(plain.creditsStart, 0.0);

  // and something that was never got ready
  EXPECT_LT(GetPlaybackSegments(ListedItem("7")).introEnd, 0.0);
}

TEST_F(TestEmbyPlayback, PreferencesOfTheUser)
{
  const std::string user{"/Users/" + SERVER.userId};

  // the server does not answer: as it has them for a new user
  PlaybackPreferences preferences{GetPlaybackPreferences(m_client)};
  EXPECT_EQ(preferences.introSkip, PlaybackPreferences::IntroSkip::BUTTON);
  EXPECT_TRUE(preferences.playNextEpisode);

  m_transport.Answer(user, HTTP_OK,
                     R"({"Configuration": {"IntroSkipMode": "AutoSkip",
                                           "EnableNextEpisodeAutoPlay": false}})");
  preferences = GetPlaybackPreferences(m_client);
  EXPECT_EQ(preferences.introSkip, PlaybackPreferences::IntroSkip::AUTOMATIC);
  EXPECT_FALSE(preferences.playNextEpisode);

  m_transport.Answer(user, HTTP_OK,
                     R"({"Configuration": {"IntroSkipMode": "None",
                                           "EnableNextEpisodeAutoPlay": true}})");
  preferences = GetPlaybackPreferences(m_client);
  EXPECT_EQ(preferences.introSkip, PlaybackPreferences::IntroSkip::NEVER);
  EXPECT_TRUE(preferences.playNextEpisode);

  m_transport.Answer(user, HTTP_OK, R"({"Configuration": {"IntroSkipMode": "ShowButton"}})");
  EXPECT_EQ(GetPlaybackPreferences(m_client).introSkip, PlaybackPreferences::IntroSkip::BUTTON);
}

TEST_F(TestEmbyPlayback, FindsTheEpisodeThatFollows)
{
  // the recording is of a season: it starts with its first episode, as the answer to the
  // question for the episodes from that one on does
  m_transport.Answer("/Shows/1112/Episodes", HTTP_OK, LoadRecording("episodes.json"));
  CFileItem first{ListedItem("1129")};
  first.SetProperty("emby.seriesid", "1112");

  const std::shared_ptr<CFileItem> next{GetNextEpisode(m_client, first)};

  ASSERT_NE(next, nullptr);
  EXPECT_EQ(next->GetPath(), GetItemPath(SERVER.id, "1128"));
  EXPECT_EQ(next->GetVideoInfoTag()->m_iEpisode, 2);
  ASSERT_EQ(m_transport.m_requests.size(), 1U);
  const CURL request{m_transport.m_requests[0].url};
  EXPECT_EQ(request.GetOption("StartItemId"), "1129");
  EXPECT_EQ(request.GetOption("Limit"), "2");
  EXPECT_EQ(request.GetOption("UserId"), SERVER.userId);
}

TEST_F(TestEmbyPlayback, NothingFollowsTheLastEpisodeOrAFilm)
{
  m_transport.Answer("/Shows/1112/Episodes", HTTP_OK,
                     R"({"Items": [{"Name": "The end", "Id": "9", "Type": "Episode"}]})");
  CFileItem last{ListedItem("9")};
  last.SetProperty("emby.seriesid", "1112");
  EXPECT_EQ(GetNextEpisode(m_client, last), nullptr);

  // an answer that is about something else
  m_transport.Answer("/Shows/1112/Episodes", HTTP_OK, LoadRecording("episodes.json"));
  EXPECT_EQ(GetNextEpisode(m_client, last), nullptr);

  const size_t requests{m_transport.m_requests.size()};
  EXPECT_EQ(GetNextEpisode(m_client, ListedItem("136")), nullptr);
  EXPECT_EQ(m_transport.m_requests.size(), requests);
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

  const CVariant progress{MakePlaybackReport(item, {.seconds = 252.5, .paused = true}, "Pause")};
  EXPECT_EQ(progress["ItemId"].asString(), "136");
  EXPECT_EQ(progress["MediaSourceId"].asString(), "mediasource_136");
  EXPECT_EQ(progress["PlaySessionId"].asString(), PLAY_SESSION);
  EXPECT_EQ(progress["PlayMethod"].asString(), "DirectStream");
  EXPECT_EQ(progress["PositionTicks"].asInteger(), 2525000000);
  EXPECT_TRUE(progress["IsPaused"].asBoolean());
  EXPECT_EQ(progress["EventName"].asString(), "Pause");

  const CVariant stopped{MakePlaybackReport(item, {}, "")};
  EXPECT_EQ(stopped["PositionTicks"].asInteger(), 0);
  EXPECT_FALSE(stopped["IsPaused"].asBoolean());
  EXPECT_FALSE(stopped.isMember("EventName"));
}
