/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "FileItem.h"
#include "FileItemList.h"
#include "XBDateTime.h"
#include "emby/EmbyClient.h"
#include "emby/EmbyItems.h"
#include "media/MediaType.h"
#include "utils/JSONVariantParser.h"
#include "utils/Variant.h"
#include "video/Bookmark.h"
#include "video/VideoInfoTag.h"

#include <memory>
#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
const std::string ROOT{"emby://" + SERVER.id + "/"};
const std::string IMAGES{"http://emby.test:8096/emby/Items/"};

class TestEmbyItems : public testing::Test
{
protected:
  //! \brief The item of that name in a recorded list, as the API describes it.
  static CVariant Find(const std::string& recording, const std::string& name)
  {
    CVariant answer;
    CJSONVariantParser::Parse(LoadRecording(recording), answer);
    const CVariant& dtos{answer.isArray() ? answer : answer["Items"]};
    for (auto it = dtos.begin_array(); it != dtos.end_array(); ++it)
    {
      if ((*it)["Name"].asString() == name)
        return *it;
    }
    ADD_FAILURE() << recording << " has no item named " << name;
    return {};
  }

  std::shared_ptr<CFileItem> Create(const CVariant& dto) const
  {
    return CreateFileItem(dto, m_client);
  }

  static CVariant Parse(const std::string& json)
  {
    CVariant dto;
    CJSONVariantParser::Parse(json, dto);
    return dto;
  }

  CTransport m_transport;
  const CEmbyClient m_client{SERVER, DEVICE, m_transport};
};
} // namespace

TEST_F(TestEmbyItems, Movie)
{
  const CVariant dto{Find("search.json", "沙丘")};
  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);

  EXPECT_EQ(item->GetPath(), ROOT + "item/158");
  EXPECT_FALSE(item->IsFolder());
  EXPECT_EQ(item->GetLabel(), "沙丘");

  ASSERT_TRUE(item->HasVideoInfoTag());
  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.m_type, MediaTypeMovie);
  EXPECT_EQ(tag.GetPath(), ROOT + "item/158");
  EXPECT_EQ(tag.m_strTitle, "沙丘");
  EXPECT_EQ(tag.m_strOriginalTitle, "Dune");
  EXPECT_EQ(tag.m_strPlot, "Overview of 沙丘.");
  EXPECT_EQ(tag.m_strTagLine, "Tagline of 沙丘.");
  EXPECT_EQ(tag.m_strMPAARating, "PG-13");
  EXPECT_EQ(tag.GetYear(), 2021);
  EXPECT_NEAR(tag.GetRating().rating, 7.789f, 0.001f);
  EXPECT_EQ(tag.m_genre, (std::vector<std::string>{"科幻", "冒险"}));
  ASSERT_FALSE(tag.m_studio.empty());
  EXPECT_EQ(tag.m_studio.front(), "Legendary Pictures");
  EXPECT_EQ(tag.GetDuration(), 120U);
  EXPECT_EQ(tag.GetPremiered().GetAsDBDate(), "2021-09-15");
  EXPECT_TRUE(tag.m_dateAdded.IsValid());

  const std::string quality{"&quality=90"};
  EXPECT_EQ(item->GetArt("poster"),
            IMAGES + "158/Images/Primary?tag=" + dto["ImageTags"]["Primary"].asString() +
                "&maxWidth=600" + quality);
  EXPECT_EQ(item->GetArt("thumb"), item->GetArt("poster"));
  EXPECT_EQ(item->GetArt("fanart"),
            IMAGES + "158/Images/Backdrop?tag=" + dto["BackdropImageTags"][0].asString() +
                "&maxWidth=1920" + quality);
  EXPECT_EQ(item->GetArt("landscape"),
            IMAGES + "158/Images/Thumb?tag=" + dto["ImageTags"]["Thumb"].asString() +
                "&maxWidth=960" + quality);
  EXPECT_EQ(item->GetArt("clearlogo"),
            IMAGES + "158/Images/Logo?tag=" + dto["ImageTags"]["Logo"].asString() +
                "&maxWidth=800" + quality);

  EXPECT_EQ(tag.m_streamDetails.GetVideoCodec(), "hevc");
  EXPECT_EQ(tag.m_streamDetails.GetVideoWidth(), 3840);
  EXPECT_EQ(tag.m_streamDetails.GetVideoHeight(), 2160);
  EXPECT_EQ(tag.m_streamDetails.GetAudioCodec(), "eac3");
  EXPECT_EQ(tag.m_streamDetails.GetAudioChannels(), 6);
  EXPECT_EQ(tag.m_streamDetails.GetAudioLanguage(), "eng");
}

TEST_F(TestEmbyItems, MovieOfAWall)
{
  const CVariant dto{Find("movies.json", "盗梦空间")};
  ASSERT_TRUE(dto["Overview"].isNull());

  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);
  EXPECT_EQ(item->GetPath(), ROOT + "item/149");
  EXPECT_EQ(item->GetLabel(), "盗梦空间");
  EXPECT_EQ(item->GetVideoInfoTag()->m_type, MediaTypeMovie);
  EXPECT_NE(item->GetArt("poster").find("149/Images/Primary"), std::string::npos);
  EXPECT_FALSE(item->GetVideoInfoTag()->HasStreamDetails());
}

TEST_F(TestEmbyItems, PlayedFlagCountsWithoutAPlayCount)
{
  const CVariant dto{Find("movies.json", "蝙蝠侠：黑暗骑士")};
  ASSERT_TRUE(dto["UserData"]["Played"].asBoolean());
  ASSERT_EQ(dto["UserData"]["PlayCount"].asInteger(), 0);

  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);
  EXPECT_EQ(item->GetVideoInfoTag()->GetPlayCount(), 1);
  EXPECT_FALSE(item->GetVideoInfoTag()->GetResumePoint().IsSet());
}

TEST_F(TestEmbyItems, MovieInProgress)
{
  const std::shared_ptr<CFileItem> item{Create(Find("resume.json", "大雄兔"))};
  ASSERT_NE(item, nullptr);

  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.GetPlayCount(), 0);
  EXPECT_NEAR(tag.GetResumePoint().timeInSeconds, 576.017, 0.001);
  EXPECT_DOUBLE_EQ(tag.GetResumePoint().totalTimeInSeconds, 720.0);

  EXPECT_EQ(tag.m_streamDetails.GetAudioStreamCount(), 3);
  EXPECT_EQ(tag.m_streamDetails.GetSubtitleStreamCount(), 3);
}

TEST_F(TestEmbyItems, HdrVideo)
{
  const std::shared_ptr<CFileItem> item{Create(Find("latest.json", "奥本海默"))};
  ASSERT_NE(item, nullptr);

  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.m_streamDetails.GetVideoCodec(), "hevc");
  EXPECT_EQ(tag.m_streamDetails.GetVideoWidth(), 3840);
  EXPECT_EQ(tag.m_streamDetails.GetVideoHdrType(), "hdr10");
}

TEST_F(TestEmbyItems, Series)
{
  const std::shared_ptr<CFileItem> item{Create(Find("latest.json", "绝命毒师"))};
  ASSERT_NE(item, nullptr);

  EXPECT_EQ(item->GetPath(), ROOT + "series/1112/");
  EXPECT_TRUE(item->IsFolder());

  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.m_type, MediaTypeTvShow);
  EXPECT_EQ(tag.m_strShowTitle, "绝命毒师");
  EXPECT_EQ(tag.m_iEpisode, 8);
  EXPECT_EQ(tag.GetPlayCount(), 0);
  EXPECT_EQ(item->GetProperty("totalepisodes").asInteger(), 8);
  EXPECT_EQ(item->GetProperty("watchedepisodes").asInteger(), 2);
  EXPECT_EQ(item->GetProperty("unwatchedepisodes").asInteger(), 6);
  EXPECT_FALSE(item->GetArt("poster").empty());
}

TEST_F(TestEmbyItems, Season)
{
  const CVariant dto{Find("seasons.json", "Season 1")};
  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);

  EXPECT_EQ(item->GetPath(), ROOT + "series/1112/1122/");
  EXPECT_TRUE(item->IsFolder());

  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.m_type, MediaTypeSeason);
  EXPECT_EQ(tag.m_iSeason, 1);
  EXPECT_EQ(tag.m_strShowTitle, "绝命毒师");
  EXPECT_EQ(item->GetProperty("unwatchedepisodes").asInteger(), 1);

  // a season has no backdrop of its own
  EXPECT_EQ(item->GetArt("fanart"),
            IMAGES + "1112/Images/Backdrop?tag=" + dto["ParentBackdropImageTags"][0].asString() +
                "&maxWidth=1920&quality=90");
  EXPECT_EQ(item->GetArt("tvshow.poster"),
            IMAGES + "1112/Images/Primary?tag=" + dto["SeriesPrimaryImageTag"].asString() +
                "&maxWidth=600&quality=90");
}

TEST_F(TestEmbyItems, Episode)
{
  const CVariant dto{Find("episodes.json", "木已成舟…")};
  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);

  EXPECT_EQ(item->GetPath(), ROOT + "item/1128");
  EXPECT_FALSE(item->IsFolder());

  const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  EXPECT_EQ(tag.m_type, MediaTypeEpisode);
  EXPECT_EQ(tag.m_iSeason, 1);
  EXPECT_EQ(tag.m_iEpisode, 2);
  EXPECT_EQ(tag.m_strShowTitle, "绝命毒师");
  EXPECT_EQ(tag.m_firstAired.GetAsDBDate(), "2008-01-27");
  EXPECT_EQ(tag.GetPlayCount(), 1);
  EXPECT_EQ(tag.GetDuration(), 360U);

  // the picture of an episode is a still, not a poster
  EXPECT_EQ(item->GetArt("thumb"),
            IMAGES + "1128/Images/Primary?tag=" + dto["ImageTags"]["Primary"].asString() +
                "&maxWidth=600&quality=90");
  EXPECT_FALSE(item->HasArt("poster"));
  EXPECT_NE(item->GetArt("fanart").find("/Items/1112/Images/Backdrop"), std::string::npos);
  EXPECT_NE(item->GetArt("tvshow.poster").find("/Items/1112/Images/Primary"), std::string::npos);
}

TEST_F(TestEmbyItems, IdsForBuildingPaths)
{
  const std::shared_ptr<CFileItem> episode{Create(Find("episodes.json", "木已成舟…"))};
  ASSERT_NE(episode, nullptr);
  EXPECT_EQ(episode->GetProperty("emby.id").asString(), "1128");
  EXPECT_EQ(episode->GetProperty("emby.seriesid").asString(), "1112");
  EXPECT_EQ(episode->GetProperty("emby.seasonid").asString(), "1122");

  const std::shared_ptr<CFileItem> movie{Create(Find("movies.json", "盗梦空间"))};
  ASSERT_NE(movie, nullptr);
  EXPECT_EQ(movie->GetProperty("emby.id").asString(), "149");
  EXPECT_FALSE(movie->HasProperty("emby.seriesid"));
}

TEST_F(TestEmbyItems, BlurredBackdropForGlass)
{
  const CVariant dto{Find("resume.json", "大雄兔")};
  const std::shared_ptr<CFileItem> item{Create(dto)};
  ASSERT_NE(item, nullptr);

  EXPECT_NE(item->GetArt("fanartsmall").find("156/Images/Backdrop"), std::string::npos);
  EXPECT_NE(item->GetArt("fanartsmall").find("maxWidth=960"), std::string::npos);

  // a small copy of the backdrop, blurred by the image cache
  const std::string blurred{item->GetArt("fanartblur")};
  EXPECT_TRUE(blurred.starts_with("image://")) << blurred;
  EXPECT_NE(blurred.find("156%2fImages%2fBackdrop"), std::string::npos) << blurred;
  EXPECT_NE(blurred.find("maxWidth%3d480"), std::string::npos) << blurred;
  EXPECT_TRUE(blurred.ends_with("/?blur=34")) << blurred;

  // nothing to blur without a backdrop
  EXPECT_FALSE(Create(Find("views.json", "电影"))->HasArt("fanartblur"));
}

TEST_F(TestEmbyItems, MinutesLeftToWatch)
{
  // 252 of 720 seconds played
  const std::shared_ptr<CFileItem> inProgress{Create(Find("movies.json", "盗梦空间"))};
  ASSERT_NE(inProgress, nullptr);
  EXPECT_EQ(inProgress->GetProperty("emby.remaining").asInteger(), 8);

  const std::shared_ptr<CFileItem> untouched{Create(Find("movies.json", "沙丘"))};
  ASSERT_NE(untouched, nullptr);
  EXPECT_FALSE(untouched->HasProperty("emby.remaining"));
}

TEST_F(TestEmbyItems, Favourite)
{
  const std::shared_ptr<CFileItem> favourite{Create(Parse(
      R"({"Name": "A film", "Id": "7", "Type": "Movie", "UserData": {"IsFavorite": true}})"))};
  EXPECT_TRUE(favourite->GetProperty("emby.favourite").asBoolean());

  const std::shared_ptr<CFileItem> other{Create(Parse(
      R"({"Name": "A film", "Id": "7", "Type": "Movie", "UserData": {"IsFavorite": false}})"))};
  EXPECT_FALSE(other->HasProperty("emby.favourite"));
}

TEST_F(TestEmbyItems, LabelsOfPictureAndSound)
{
  const std::shared_ptr<CFileItem> uhd{Create(Find("latest.json", "奥本海默"))};
  ASSERT_NE(uhd, nullptr);
  EXPECT_EQ(uhd->GetProperty("emby.video").asString(), "4K");
  EXPECT_EQ(uhd->GetProperty("emby.hdr").asString(), "HDR10");
  EXPECT_EQ(uhd->GetProperty("emby.audio").asString(), "Dolby Digital+ 5.1");

  // three audio streams, the first of them flagged as the default
  const CVariant dto{Find("episodes.json", "木已成舟…")};
  const std::shared_ptr<CFileItem> sd{Create(dto)};
  ASSERT_NE(sd, nullptr);
  EXPECT_EQ(sd->GetProperty("emby.video").asString(), "480p");
  EXPECT_EQ(sd->GetProperty("emby.hdr").asString(), "");
  EXPECT_EQ(sd->GetProperty("emby.audio").asString(), "AAC 2.0");
  EXPECT_EQ(sd->GetProperty("emby.audiolanguage").asString(), "English");
  EXPECT_EQ(sd->GetProperty("emby.subtitles").asString(), "Chinese Simplified / English / Chinese");

  EXPECT_FALSE(Create(Find("tvshows.json", "绝命毒师"))->HasProperty("emby.video"));
}

TEST_F(TestEmbyItems, Libraries)
{
  const std::shared_ptr<CFileItem> movies{Create(Find("views.json", "电影"))};
  ASSERT_NE(movies, nullptr);
  EXPECT_EQ(movies->GetPath(), ROOT + "movies/101/");
  EXPECT_TRUE(movies->IsFolder());
  EXPECT_FALSE(movies->HasVideoInfoTag());
  EXPECT_FALSE(movies->GetArt("thumb").empty());

  const std::shared_ptr<CFileItem> shows{Create(Find("views.json", "剧集"))};
  ASSERT_NE(shows, nullptr);
  EXPECT_EQ(shows->GetPath(), ROOT + "tvshows/103/");
}

TEST_F(TestEmbyItems, OtherFoldersAreBrowsedAsTheyAre)
{
  const std::shared_ptr<CFileItem> folder{
      Create(Parse(R"({"Name": "Home videos", "Id": "7", "Type": "Folder", "IsFolder": true})"))};
  ASSERT_NE(folder, nullptr);
  EXPECT_EQ(folder->GetPath(), ROOT + "folder/7/");
  EXPECT_TRUE(folder->IsFolder());

  const std::shared_ptr<CFileItem> collection{
      Create(Parse(R"({"Name": "Dune", "Id": "8", "Type": "BoxSet", "IsFolder": true})"))};
  ASSERT_NE(collection, nullptr);
  EXPECT_EQ(collection->GetPath(), ROOT + "folder/8/");
  EXPECT_EQ(collection->GetVideoInfoTag()->m_type, MediaTypeVideoCollection);
}

TEST_F(TestEmbyItems, NothingForWhatCannotBeShown)
{
  EXPECT_EQ(Create(Parse(R"({"Name": "Music", "Id": "5", "Type": "CollectionFolder",
                             "IsFolder": true, "CollectionType": "music"})")),
            nullptr);
  EXPECT_EQ(Create(Parse(R"({"Name": "A song", "Id": "6", "Type": "Audio", "IsFolder": false,
                             "MediaType": "Audio"})")),
            nullptr);
}

TEST_F(TestEmbyItems, ItemPaths)
{
  EXPECT_EQ(GetItemPath("abc", "142"), "emby://abc/item/142");

  std::string serverId;
  std::string itemId;
  EXPECT_TRUE(ParseItemPath("emby://abc/item/142", serverId, itemId));
  EXPECT_EQ(serverId, "abc");
  EXPECT_EQ(itemId, "142");

  EXPECT_FALSE(ParseItemPath("emby://abc/series/142/", serverId, itemId));
  EXPECT_FALSE(ParseItemPath("emby://abc/item/", serverId, itemId));
  EXPECT_FALSE(ParseItemPath("emby://abc/", serverId, itemId));
  EXPECT_FALSE(ParseItemPath("http://abc/item/142", serverId, itemId));
}

TEST_F(TestEmbyItems, ItemPathsSayWhatToPlayWith)
{
  const std::string path{
      GetItemPath("abc", "142", {.sourceId = "mediasource_7", .audioIndex = 2, .subtitleIndex = -1})};
  EXPECT_EQ(path, "emby://abc/item/142?audio=2&source=mediasource_7&subtitle=-1");

  std::string serverId;
  std::string itemId;
  EXPECT_TRUE(ParseItemPath(path, serverId, itemId));
  EXPECT_EQ(serverId, "abc");
  EXPECT_EQ(itemId, "142");

  const PlaybackChoices choices{GetPlaybackChoices(path)};
  EXPECT_EQ(choices.sourceId, "mediasource_7");
  EXPECT_EQ(choices.audioIndex, 2);
  EXPECT_EQ(choices.subtitleIndex, -1);

  const PlaybackChoices none{GetPlaybackChoices("emby://abc/item/142")};
  EXPECT_TRUE(none.sourceId.empty());
  EXPECT_FALSE(none.audioIndex.has_value());
  EXPECT_FALSE(none.subtitleIndex.has_value());

  // what is no number asks for nothing
  EXPECT_FALSE(GetPlaybackChoices("emby://abc/item/142?audio=&subtitle=x1").audioIndex.has_value());
  EXPECT_FALSE(
      GetPlaybackChoices("emby://abc/item/142?audio=&subtitle=x1").subtitleIndex.has_value());
}

TEST_F(TestEmbyItems, SubtitleFilePaths)
{
  const std::string path{GetSubtitlePath(
      "abc", "142", "mediasource_7",
      Parse(R"({"Index": 5, "Codec": "srt", "Language": "zh", "DisplayLanguage": "Chinese",
               "Title": "简体/特效", "IsForced": true, "IsHearingImpaired": true})"),
      "stream")};
  EXPECT_EQ(path, "emby://abc/subtitle/142/mediasource_7/5/stream.zh.简体 特效.forced.impaired.srt");

  std::string serverId;
  std::string apiPath;
  EXPECT_TRUE(ParseSubtitlePath(path, serverId, apiPath));
  EXPECT_EQ(serverId, "abc");
  EXPECT_EQ(apiPath, "/Videos/142/mediasource_7/Subtitles/5/Stream.srt");

  // a title that only repeats the language adds nothing, and nothing may be known at all
  EXPECT_EQ(GetSubtitlePath("abc", "142", "s",
                            Parse(R"({"Index": 2, "Codec": "ass", "Language": "en",
                                     "DisplayLanguage": "English", "Title": "english"})"),
                            "film"),
            "emby://abc/subtitle/142/s/2/film.en.ass");
  EXPECT_EQ(GetSubtitlePath("abc", "142", "s", Parse(R"({"Index": 3, "Codec": "srt"})"), "film"),
            "emby://abc/subtitle/142/s/3/film.srt");

  EXPECT_FALSE(ParseSubtitlePath("emby://abc/item/142", serverId, apiPath));
  EXPECT_FALSE(ParseSubtitlePath("emby://abc/subtitle/142/s/3/", serverId, apiPath));
  EXPECT_FALSE(ParseSubtitlePath("emby://abc/subtitle/142/s/3/film", serverId, apiPath));
  EXPECT_FALSE(ParseSubtitlePath("http://abc/subtitle/142/s/3/film.srt", serverId, apiPath));
}

TEST_F(TestEmbyItems, Versions)
{
  const CVariant playbackInfo{Parse(LoadRecording("playbackinfo-versions.json"))};
  const CVariant& sources{playbackInfo["MediaSources"]};
  ASSERT_EQ(sources.size(), 2U);

  EXPECT_EQ(FindVersion(sources, "mediasource_159"), &sources[1]);
  EXPECT_EQ(FindVersion(sources, ""), &sources[0]);
  EXPECT_EQ(FindVersion(sources, "gone"), &sources[0]);
  EXPECT_EQ(FindVersion(Parse("[]"), ""), nullptr);

  const std::shared_ptr<CFileItem> uhd{CreateVersionItem(sources[0], "159", m_client)};
  EXPECT_EQ(uhd->GetPath(), ROOT + "item/159?source=mediasource_158");
  EXPECT_FALSE(uhd->IsFolder());
  EXPECT_EQ(uhd->GetLabel(), "2160p");
  EXPECT_EQ(uhd->GetProperty("emby.source").asString(), "mediasource_158");
  EXPECT_EQ(uhd->GetProperty("emby.video").asString(), "4K");
  EXPECT_EQ(uhd->GetProperty("emby.hdr").asString(), "HDR10");
  EXPECT_EQ(uhd->GetProperty("emby.audio").asString(), "Dolby Digital+ 5.1");
  EXPECT_EQ(uhd->GetProperty("emby.audioname").asString(), "English 5.1");
  EXPECT_FALSE(uhd->HasProperty("emby.subtitlename"));
  EXPECT_FALSE(uhd->GetProperty("emby.size").asString().empty());
  EXPECT_EQ(uhd->GetVideoInfoTag()->m_streamDetails.GetVideoCodec(), "hevc");
  EXPECT_EQ(uhd->GetVideoInfoTag()->GetDuration(), 120U);

  const std::shared_ptr<CFileItem> hd{CreateVersionItem(sources[1], "159", m_client)};
  EXPECT_EQ(hd->GetPath(), ROOT + "item/159?source=mediasource_159");
  EXPECT_EQ(hd->GetLabel(), "1080p");
  EXPECT_EQ(hd->GetProperty("emby.video").asString(), "1080p");
}

TEST_F(TestEmbyItems, VersionNamesWhatTheServerPrefers)
{
  CVariant playbackInfo{Parse(LoadRecording("playbackinfo-streams.json"))};
  CVariant& source{playbackInfo["MediaSources"][0]};

  // the server remembers what the user chose last time
  source["DefaultAudioStreamIndex"] = 2;
  source["DefaultSubtitleStreamIndex"] = 7;
  const std::shared_ptr<CFileItem> item{CreateVersionItem(source, "157", m_client)};

  EXPECT_EQ(item->GetProperty("emby.audio").asString(), "Dolby Digital 5.1");
  EXPECT_EQ(item->GetProperty("emby.audioname").asString(), "日本語 5.1");
  EXPECT_EQ(item->GetProperty("emby.subtitlename").asString(), "English");
  EXPECT_TRUE(item->GetProperty("emby.subtitleformat").asString().starts_with("SRT "));
}

TEST_F(TestEmbyItems, SoundTracksOfAVersion)
{
  const CVariant playbackInfo{Parse(LoadRecording("playbackinfo-streams.json"))};
  CFileItemList items;

  AddStreamItems(playbackInfo["MediaSources"][0], "157", StreamKind::AUDIO, m_client, items);

  ASSERT_EQ(items.Size(), 3);
  EXPECT_EQ(items[0]->GetPath(), ROOT + "item/157?audio=1&source=mediasource_157");
  EXPECT_EQ(items[0]->GetLabel(), "English Stereo");
  EXPECT_EQ(items[0]->GetLabel2(), "AAC 2.0");
  EXPECT_EQ(items[0]->GetProperty("emby.source").asString(), "mediasource_157");
  EXPECT_EQ(items[0]->GetProperty("emby.index").asInteger(), 1);
  EXPECT_EQ(items[0]->GetProperty("emby.language").asString(), "English");
  EXPECT_TRUE(items[0]->GetProperty("emby.default").asBoolean());

  EXPECT_EQ(items[1]->GetLabel(), "日本語 5.1");
  EXPECT_EQ(items[1]->GetLabel2(), "Dolby Digital 5.1");
  EXPECT_EQ(items[1]->GetProperty("emby.index").asInteger(), 2);
  EXPECT_EQ(items[1]->GetProperty("emby.language").asString(), "Japanese");
  EXPECT_FALSE(items[1]->HasProperty("emby.default"));

  EXPECT_EQ(items[2]->GetPath(), ROOT + "item/157?audio=3&source=mediasource_157");
}

TEST_F(TestEmbyItems, SubtitlesOfAVersion)
{
  const CVariant playbackInfo{Parse(LoadRecording("playbackinfo-streams.json"))};
  CFileItemList items;

  AddStreamItems(playbackInfo["MediaSources"][0], "157", StreamKind::SUBTITLE, m_client, items);

  // none, three inside the video and one in a file beside it
  ASSERT_EQ(items.Size(), 5);
  EXPECT_EQ(items[0]->GetPath(), ROOT + "item/157?source=mediasource_157&subtitle=-1");
  EXPECT_EQ(items[0]->GetProperty("emby.index").asInteger(), -1);
  // the server shows this user no subtitles unless asked to
  EXPECT_TRUE(items[0]->GetProperty("emby.default").asBoolean());

  EXPECT_EQ(items[1]->GetLabel(), "简体中文");
  EXPECT_EQ(items[1]->GetLabel2(), "SRT");
  EXPECT_EQ(items[1]->GetProperty("emby.index").asInteger(), 4);
  EXPECT_EQ(items[1]->GetProperty("emby.language").asString(), "Chinese Simplified");
  EXPECT_FALSE(items[1]->HasProperty("emby.default"));

  // a title that is the language says it already
  EXPECT_EQ(items[2]->GetLabel(), "English");
  EXPECT_FALSE(items[2]->HasProperty("emby.language"));

  EXPECT_EQ(items[3]->GetLabel(), "特效字幕");
  EXPECT_EQ(items[3]->GetLabel2(), "ASS");

  // a file has no title: its language is its name
  EXPECT_EQ(items[4]->GetLabel(), "English");
  EXPECT_TRUE(items[4]->GetLabel2().starts_with("SRT "));
  EXPECT_EQ(items[4]->GetProperty("emby.index").asInteger(), 7);
  EXPECT_EQ(items[4]->GetPath(), ROOT + "item/157?source=mediasource_157&subtitle=7");
}

TEST_F(TestEmbyItems, TellsTheServerWhatIsFavouriteAndWhatIsWatched)
{
  const std::string user{"/Users/" + SERVER.userId};
  m_transport.Answer(user + "/FavoriteItems/7", HTTP_OK, R"({"IsFavorite": true})");
  m_transport.Answer(user + "/FavoriteItems/7/Delete", HTTP_OK, R"({"IsFavorite": false})");
  m_transport.Answer(user + "/PlayedItems/7", HTTP_OK, R"({"Played": true})");
  m_transport.Answer(user + "/PlayedItems/7/Delete", HTTP_OK, R"({"Played": false})");

  EXPECT_TRUE(SetFavourite(m_client, "7", true));
  EXPECT_TRUE(SetFavourite(m_client, "7", false));
  EXPECT_TRUE(SetPlayed(m_client, "7", true));
  EXPECT_TRUE(SetPlayed(m_client, "7", false));

  ASSERT_EQ(m_transport.m_requests.size(), 4U);
  for (const HttpRequest& request : m_transport.m_requests)
    EXPECT_TRUE(request.post);

  // an item the server does not know
  EXPECT_FALSE(SetPlayed(m_client, "8", true));
}
