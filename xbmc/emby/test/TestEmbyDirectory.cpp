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
#include "URL.h"
#include "emby/EmbyClient.h"
#include "emby/EmbyDirectory.h"
#include "utils/JSONVariantParser.h"
#include "utils/JSONVariantWriter.h"
#include "utils/Variant.h"
#include "video/Bookmark.h"
#include "video/VideoInfoTag.h"

#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
const std::string ROOT{"emby://" + SERVER.id + "/"};
const std::string API{"http://emby.test:8096/emby"};
const std::string USER{"/Users/" + SERVER.userId};

class TestEmbyDirectory : public testing::Test
{
protected:
  bool List(const std::string& path)
  {
    return CEmbyDirectory::GetDirectory(m_client, CURL{ROOT + path}, m_items);
  }

  //! \brief The only request that was made, as a URL whose options are its parameters.
  CURL Request() const
  {
    EXPECT_EQ(m_transport.m_requests.size(), 1U);
    return m_transport.m_requests.empty() ? CURL{} : CURL{m_transport.m_requests[0].url};
  }

  CTransport m_transport;
  const CEmbyClient m_client{SERVER, DEVICE, m_transport};
  CFileItemList m_items;
};
} // namespace

TEST_F(TestEmbyDirectory, ServerRootListsLibraries)
{
  m_transport.Answer(USER + "/Views", HTTP_OK, LoadRecording("views.json"));

  ASSERT_TRUE(List(""));
  EXPECT_EQ(Request().GetWithoutOptions(), API + USER + "/Views");
  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "movies/101/");
  EXPECT_EQ(m_items[1]->GetPath(), ROOT + "tvshows/103/");
}

TEST_F(TestEmbyDirectory, Views)
{
  m_transport.Answer(USER + "/Views", HTTP_OK, LoadRecording("views.json"));

  ASSERT_TRUE(List("views/"));
  EXPECT_EQ(m_items.Size(), 2);
}

TEST_F(TestEmbyDirectory, MoviesOfALibrary)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/101/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetWithoutOptions(), API + USER + "/Items");
  EXPECT_EQ(request.GetOption("ParentId"), "101");
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Movie");
  EXPECT_EQ(request.GetOption("Recursive"), "true");
  EXPECT_EQ(request.GetOption("SortBy"), "SortName");
  EXPECT_FALSE(request.HasOption("Fields"));
  EXPECT_EQ(request.GetOption("EnableImageTypes"), "Primary");

  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_EQ(m_items[0]->GetLabel(), "蝙蝠侠：黑暗骑士");
  EXPECT_EQ(m_items[1]->GetLabel(), "盗梦空间");
  EXPECT_EQ(m_items[2]->GetLabel(), "沙丘");
  EXPECT_EQ(m_items.GetContent(), "movies");
}

TEST_F(TestEmbyDirectory, MoviesOfAllLibraries)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/"));
  EXPECT_FALSE(Request().HasOption("ParentId"));
  EXPECT_EQ(m_items.Size(), 3);
}

TEST_F(TestEmbyDirectory, SeriesOfALibrary)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("tvshows.json"));

  ASSERT_TRUE(List("tvshows/103/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("ParentId"), "103");
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Series");

  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "series/1112/");
  EXPECT_EQ(m_items.GetContent(), "tvshows");
}

TEST_F(TestEmbyDirectory, SeasonsOfASeries)
{
  m_transport.Answer("/Shows/1112/Seasons", HTTP_OK, LoadRecording("seasons.json"));

  ASSERT_TRUE(List("series/1112/"));
  EXPECT_EQ(Request().GetOption("UserId"), SERVER.userId);

  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "series/1112/1122/");
  EXPECT_EQ(m_items.GetContent(), "seasons");
}

TEST_F(TestEmbyDirectory, EpisodesOfASeason)
{
  m_transport.Answer("/Shows/1112/Episodes", HTTP_OK, LoadRecording("episodes.json"));

  ASSERT_TRUE(List("series/1112/1122/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("SeasonId"), "1122");
  EXPECT_EQ(request.GetOption("UserId"), SERVER.userId);

  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_EQ(m_items[2]->GetPath(), ROOT + "item/1127");
  EXPECT_EQ(m_items.GetContent(), "episodes");
}

TEST_F(TestEmbyDirectory, ContinueWatching)
{
  m_transport.Answer(USER + "/Items/Resume", HTTP_OK, LoadRecording("resume.json"));

  ASSERT_TRUE(List("resume/"));
  EXPECT_EQ(Request().GetOption("MediaTypes"), "Video");

  // an episode and a movie, in the order the server put them
  CVariant recording;
  ASSERT_TRUE(CJSONVariantParser::Parse(LoadRecording("resume.json"), recording));
  ASSERT_EQ(m_items.Size(), 2);
  for (int i = 0; i < m_items.Size(); ++i)
  {
    EXPECT_EQ(m_items[i]->GetPath(), ROOT + "item/" + recording["Items"][i]["Id"].asString());
    EXPECT_TRUE(m_items[i]->GetVideoInfoTag()->GetResumePoint().IsSet());
  }
}

TEST_F(TestEmbyDirectory, NextUp)
{
  m_transport.Answer("/Shows/NextUp", HTTP_OK, LoadRecording("nextup.json"));

  ASSERT_TRUE(List("nextup/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("UserId"), SERVER.userId);
  EXPECT_EQ(request.GetOption("Legacynextup"), "true");

  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/1119");
}

TEST_F(TestEmbyDirectory, LatestComesAsBareList)
{
  m_transport.Answer(USER + "/Items/Latest", HTTP_OK, LoadRecording("latest.json"));

  ASSERT_TRUE(List("latest/"));
  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/144");
  EXPECT_EQ(m_items[1]->GetPath(), ROOT + "series/1112/");
}

TEST_F(TestEmbyDirectory, Search)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("search.json"));

  ASSERT_TRUE(List("search/" + CURL::Encode("沙丘 2") + "/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("SearchTerm"), "沙丘 2");
  EXPECT_EQ(request.GetOption("Recursive"), "true");
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Movie,Series,Episode");
  EXPECT_EQ(m_items.Size(), 2);
}

TEST_F(TestEmbyDirectory, SearchAlsoFindsTitlesByTheFirstLettersOfTheirReading)
{
  // nothing is called that, then every movie and series
  m_transport.AnswerOnce(USER + "/Items", HTTP_OK, R"({"Items": [], "TotalRecordCount": 0})");
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies-letters.json"));

  ASSERT_TRUE(List("search/xjcy/"));
  ASSERT_EQ(m_transport.m_requests.size(), 2U);
  const CURL names{m_transport.m_requests[1].url};
  EXPECT_FALSE(names.HasOption("SearchTerm"));
  EXPECT_EQ(names.GetOption("IncludeItemTypes"), "Movie,Series");
  EXPECT_EQ(names.GetOption("Recursive"), "true");
  EXPECT_FALSE(names.HasOption("Fields"));

  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetLabel(), "星际穿越");
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/157");
}

TEST_F(TestEmbyDirectory, TitlesThatBeginWithTheLettersComeBeforeThoseThatHoldThem)
{
  m_transport.AnswerOnce(USER + "/Items", HTTP_OK, R"({"Items": [], "TotalRecordCount": 0})");
  m_transport.Answer(USER + "/Items", HTTP_OK,
                     R"({"Items": [{"Id": "1", "Name": "流浪地球", "Type": "Movie"},
                                   {"Id": "2", "Name": "地球脉动", "Type": "Series", "IsFolder": true},
                                   {"Id": "3", "Name": "千与千寻", "Type": "Movie"}]})");

  ASSERT_TRUE(List("search/dq/"));
  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetLabel(), "地球脉动");
  EXPECT_EQ(m_items[1]->GetLabel(), "流浪地球");
}

TEST_F(TestEmbyDirectory, WhatASearchFoundIsNotListedTwice)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("search.json"));

  ASSERT_TRUE(List("search/sq/"));
  EXPECT_EQ(m_transport.m_requests.size(), 2U);
  EXPECT_EQ(m_items.Size(), 2);
}

TEST_F(TestEmbyDirectory, ASearchWithOtherThanLettersAndDigitsAsksOnce)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("search.json"));

  ASSERT_TRUE(List("search/" + CURL::Encode("s q") + "/"));
  EXPECT_EQ(m_transport.m_requests.size(), 1U);
  m_transport.m_requests.clear();
  m_items.Clear();
  ASSERT_TRUE(List("search/s/"));
  EXPECT_EQ(m_transport.m_requests.size(), 1U);
}

TEST_F(TestEmbyDirectory, Folder)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, R"({"Items": [], "TotalRecordCount": 0})");

  ASSERT_TRUE(List("folder/55/"));
  EXPECT_EQ(Request().GetOption("ParentId"), "55");
  EXPECT_EQ(m_items.Size(), 0);
}

TEST_F(TestEmbyDirectory, Favourites)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("favourites/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("Filters"), "IsFavorite");
  EXPECT_EQ(request.GetOption("Recursive"), "true");
  EXPECT_EQ(m_items.Size(), 3);
}

TEST_F(TestEmbyDirectory, DetailsOfOneItem)
{
  m_transport.Answer(USER + "/Items/136", HTTP_OK, LoadRecording("item.json"));

  ASSERT_TRUE(List("details/136/"));
  EXPECT_TRUE(Request().HasOption("Fields"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/136");
  EXPECT_EQ(m_items[0]->GetLabel(), "寻龙记");
}

TEST_F(TestEmbyDirectory, AnItemSaysHowManyTrailersItHas)
{
  CVariant film;
  ASSERT_TRUE(CJSONVariantParser::Parse(LoadRecording("item.json"), film));
  film["LocalTrailerCount"] = 2;
  std::string answer;
  ASSERT_TRUE(CJSONVariantWriter::Write(film, answer, true));
  m_transport.Answer(USER + "/Items/136", HTTP_OK, answer);

  ASSERT_TRUE(List("details/136/"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetProperty("emby.trailers").asInteger(), 2);

  // and nothing of the kind when it has none
  m_transport.Answer(USER + "/Items/136", HTTP_OK, LoadRecording("item.json"));
  m_items.Clear();
  ASSERT_TRUE(List("details/136/"));
  EXPECT_FALSE(m_items[0]->HasProperty("emby.trailers"));
}

TEST_F(TestEmbyDirectory, TrailersOfAnItem)
{
  m_transport.Answer(USER + "/Items/149/LocalTrailers", HTTP_OK, LoadRecording("trailers.json"));

  ASSERT_TRUE(List("trailers/149/"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_FALSE(m_items[0]->IsFolder());
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/1639");
  EXPECT_EQ(m_items[0]->GetLabel(), "盗梦空间 - Trailer");
}

TEST_F(TestEmbyDirectory, CastAndCrew)
{
  m_transport.Answer(USER + "/Items/159", HTTP_OK, LoadRecording("people.json"));

  ASSERT_TRUE(List("people/159/"));
  EXPECT_EQ(Request().GetOption("Fields"), "People");
  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_EQ(m_items[0]->GetLabel(), "提莫西·查拉梅");
  EXPECT_EQ(m_items[0]->GetLabel2(), "Paul Atreides");
  EXPECT_EQ(m_items[0]->GetProperty("emby.id").asString(), "550");
  EXPECT_EQ(m_items[0]->GetProperty("emby.type").asString(), "Actor");
  EXPECT_NE(m_items[0]->GetArt("thumb").find("/Items/550/Images/Primary?tag="), std::string::npos);
  EXPECT_FALSE(m_items[0]->IsFolder());
}

TEST_F(TestEmbyDirectory, SimilarItems)
{
  m_transport.Answer("/Items/159/Similar", HTTP_OK, LoadRecording("similar.json"));

  ASSERT_TRUE(List("similar/159/"));
  EXPECT_EQ(Request().GetOption("UserId"), SERVER.userId);
  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/157");
}

TEST_F(TestEmbyDirectory, NextEpisodeOfASeries)
{
  m_transport.Answer("/Shows/NextUp", HTTP_OK, LoadRecording("nextup-series.json"));

  ASSERT_TRUE(List("nextup/1112/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("SeriesId"), "1112");
  EXPECT_EQ(request.GetOption("Limit"), "1");
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/1127");
}

TEST_F(TestEmbyDirectory, VersionsOfAnItem)
{
  m_transport.Answer("/Items/159/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-versions.json"));

  ASSERT_TRUE(List("versions/159/"));
  EXPECT_FALSE(m_transport.m_requests[0].post);
  EXPECT_EQ(Request().GetOption("UserId"), SERVER.userId);
  ASSERT_EQ(m_items.Size(), 2);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/159?source=mediasource_158");
  EXPECT_EQ(m_items[1]->GetPath(), ROOT + "item/159?source=mediasource_159");
}

TEST_F(TestEmbyDirectory, SoundTracksAndSubtitlesOfAVersion)
{
  m_transport.Answer("/Items/159/PlaybackInfo", HTTP_OK,
                     LoadRecording("playbackinfo-versions.json"));

  ASSERT_TRUE(List("audio/159/mediasource_159/?rev=3"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/159?audio=1&source=mediasource_159");

  // of the version listed first unless told which
  m_items.Clear();
  ASSERT_TRUE(List("audio/159/"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/159?audio=1&source=mediasource_158");

  // without subtitles there is still the choice of none
  m_items.Clear();
  ASSERT_TRUE(List("subtitles/159/mediasource_159/"));
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "item/159?source=mediasource_159&subtitle=-1");
}

TEST_F(TestEmbyDirectory, AWallInAnotherOrder)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/101/?sort=added&rev=3"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("SortBy"), "DateCreated,SortName");
  EXPECT_EQ(request.GetOption("SortOrder"), "Descending");
  EXPECT_EQ(request.GetOption("ParentId"), "101");
  EXPECT_FALSE(request.HasOption("Filters"));
  EXPECT_FALSE(request.HasOption("GenreIds"));
  EXPECT_FALSE(request.HasOption("Fields"));
  EXPECT_EQ(m_items.Size(), 3);
}

TEST_F(TestEmbyDirectory, AWallTheOtherWayRound)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/?sort=rating&order=ascending"));
  EXPECT_EQ(Request().GetOption("SortBy"), "CommunityRating,SortName");
  EXPECT_EQ(Request().GetOption("SortOrder"), "Ascending");
}

TEST_F(TestEmbyDirectory, NamesDownwards)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/?sort=name&order=descending"));
  EXPECT_EQ(Request().GetOption("SortBy"), "SortName");
  EXPECT_EQ(Request().GetOption("SortOrder"), "Descending");
}

TEST_F(TestEmbyDirectory, AnOrderThereIsNotIsTheUsualOne)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("movies/?sort=bogus&order=sideways"));
  EXPECT_EQ(Request().GetOption("SortBy"), "SortName");
  EXPECT_EQ(Request().GetOption("SortOrder"), "Ascending");
}

TEST_F(TestEmbyDirectory, AWallOfOneGenreWithoutWhatWasWatched)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("tvshows.json"));

  ASSERT_TRUE(List("tvshows/?sort=released&filter=unplayed&genre=163"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Series");
  EXPECT_EQ(request.GetOption("SortBy"), "ProductionYear,PremiereDate,SortName");
  EXPECT_EQ(request.GetOption("Filters"), "IsUnplayed");
  EXPECT_EQ(request.GetOption("GenreIds"), "163");
}

TEST_F(TestEmbyDirectory, FavouritesNotYetWatched)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies.json"));

  ASSERT_TRUE(List("favourites/?filter=unplayed"));
  EXPECT_EQ(Request().GetOption("Filters"), "IsFavorite,IsUnplayed");
}

TEST_F(TestEmbyDirectory, TitlesUnderTheirFirstLetters)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies-letters.json"));

  ASSERT_TRUE(List("movies/?letters=true"));
  EXPECT_EQ(Request().GetOption("Fields"), "SortName");

  // the server has the Chinese titles first and the others after them
  ASSERT_EQ(m_items.Size(), 6);
  EXPECT_EQ(m_items[0]->GetLabel(), "奥本海默");
  EXPECT_EQ(m_items[1]->GetLabel(), "Charge");
  EXPECT_EQ(m_items[2]->GetLabel(), "盗梦空间");
  EXPECT_EQ(m_items[3]->GetLabel(), "沙丘");
  EXPECT_EQ(m_items[4]->GetLabel(), "Spring");
  EXPECT_EQ(m_items[5]->GetLabel(), "星际穿越");
  EXPECT_EQ(m_items[0]->GetSortLabel().front(), L'A');
  EXPECT_EQ(m_items[1]->GetSortLabel().front(), L'C');
  EXPECT_EQ(m_items[4]->GetSortLabel().front(), L'S');
  EXPECT_EQ(m_items[5]->GetSortLabel().front(), L'X');
  EXPECT_EQ(m_items.GetProperty("emby.letters").asString(), "ACDSX");
}

TEST_F(TestEmbyDirectory, LettersDownwards)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies-letters.json"));

  ASSERT_TRUE(List("movies/?letters=true&order=descending"));
  EXPECT_EQ(Request().GetOption("SortOrder"), "Descending");
  ASSERT_EQ(m_items.Size(), 6);
  EXPECT_EQ(m_items[0]->GetLabel(), "星际穿越");
  EXPECT_EQ(m_items[5]->GetLabel(), "奥本海默");
  EXPECT_EQ(m_items.GetProperty("emby.letters").asString(), "XSDCA");
}

TEST_F(TestEmbyDirectory, NoLettersInAnotherOrder)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("movies-letters.json"));

  ASSERT_TRUE(List("movies/?letters=true&sort=added"));
  EXPECT_FALSE(Request().HasOption("Fields"));
  ASSERT_EQ(m_items.Size(), 6);
  EXPECT_EQ(m_items[1]->GetLabel(), "盗梦空间");
  EXPECT_FALSE(m_items.HasProperty("emby.letters"));
}

TEST_F(TestEmbyDirectory, LibrariesSayWhatTheyAre)
{
  m_transport.Answer(USER + "/Views", HTTP_OK, LoadRecording("libraries.json"));

  ASSERT_TRUE(List("views/"));
  ASSERT_EQ(m_items.Size(), 5);
  EXPECT_EQ(m_items[1]->GetPath(), ROOT + "movies/1608/");
  EXPECT_EQ(m_items[1]->GetProperty("emby.kind").asString(), "movies");
  EXPECT_EQ(m_items[1]->GetProperty("emby.list").asString(), "movies/1608");
  EXPECT_EQ(m_items[2]->GetProperty("emby.kind").asString(), "tvshows");
  EXPECT_EQ(m_items[3]->GetPath(), ROOT + "folder/1610/");
  EXPECT_EQ(m_items[3]->GetProperty("emby.kind").asString(), "folder");
  EXPECT_EQ(m_items[4]->GetProperty("emby.kind").asString(), "boxsets");
  EXPECT_EQ(m_items[4]->GetProperty("emby.list").asString(), "folder/1637");
}

TEST_F(TestEmbyDirectory, ACollectionIsAWallOfItsOwn)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("boxsets.json"));

  ASSERT_TRUE(List("folder/1637/"));
  EXPECT_EQ(Request().GetOption("SortBy"), "IsFolder,SortName");
  ASSERT_EQ(m_items.Size(), 1);
  EXPECT_EQ(m_items[0]->GetLabel(), "沙丘系列");
  EXPECT_EQ(m_items[0]->GetPath(), ROOT + "folder/1638/");
  EXPECT_EQ(m_items[0]->GetProperty("emby.kind").asString(), "boxset");
  EXPECT_EQ(m_items[0]->GetProperty("emby.list").asString(), "folder/1638");
}

TEST_F(TestEmbyDirectory, UnderLettersAFolderIsByNameAlone)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("boxsets.json"));

  ASSERT_TRUE(List("folder/1637/?letters=true"));
  EXPECT_EQ(Request().GetOption("SortBy"), "SortName");
  EXPECT_EQ(m_items.GetProperty("emby.letters").asString(), "S");
}

TEST_F(TestEmbyDirectory, FoldersWithinAFolder)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("folder-mixed.json"));

  ASSERT_TRUE(List("folder/1610/?sort=added"));
  EXPECT_EQ(Request().GetOption("SortBy"), "DateCreated,SortName");
  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_TRUE(m_items[0]->IsFolder());
  EXPECT_EQ(m_items[0]->GetProperty("emby.kind").asString(), "folder");
  EXPECT_EQ(m_items[0]->GetProperty("emby.list").asString(), "folder/1623");
  EXPECT_FALSE(m_items[2]->IsFolder());
  EXPECT_EQ(m_items[2]->GetPath(), ROOT + "item/1622");
  EXPECT_FALSE(m_items[2]->HasProperty("emby.kind"));
}

TEST_F(TestEmbyDirectory, WorkOfAPerson)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("person.json"));

  ASSERT_TRUE(List("person/538/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetOption("PersonIds"), "538");
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Movie,Series");
  EXPECT_EQ(request.GetOption("Recursive"), "true");
  EXPECT_EQ(request.GetOption("SortBy"), "ProductionYear,PremiereDate,SortName");
  EXPECT_EQ(request.GetOption("SortOrder"), "Descending");
  EXPECT_EQ(request.GetOption("Fields"), "ProductionYear");

  ASSERT_EQ(m_items.Size(), 5);
  EXPECT_EQ(m_items[0]->GetLabel(), "奥本海默");
  EXPECT_EQ(m_items[0]->GetVideoInfoTag()->GetYear(), 2023);
  EXPECT_EQ(m_items[4]->GetVideoInfoTag()->GetYear(), 2008);
}

TEST_F(TestEmbyDirectory, WorkOfAPersonUnderLetters)
{
  m_transport.Answer(USER + "/Items", HTTP_OK, LoadRecording("person.json"));

  ASSERT_TRUE(List("person/538/?sort=name&letters=true"));
  EXPECT_EQ(Request().GetOption("Fields"), "ProductionYear,SortName");
  EXPECT_EQ(m_items.GetProperty("emby.letters").asString(), "ABDX");
}

TEST_F(TestEmbyDirectory, GenresOfALibrary)
{
  m_transport.Answer("/Genres", HTTP_OK, LoadRecording("genres.json"));

  ASSERT_TRUE(List("genres/movies/101/"));
  const CURL request{Request()};
  EXPECT_EQ(request.GetWithoutOptions(), API + "/Genres");
  EXPECT_EQ(request.GetOption("UserId"), SERVER.userId);
  EXPECT_EQ(request.GetOption("IncludeItemTypes"), "Movie");
  EXPECT_EQ(request.GetOption("ParentId"), "101");
  EXPECT_EQ(request.GetOption("Recursive"), "true");

  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_EQ(m_items[0]->GetLabel(), "爱情");
  EXPECT_EQ(m_items[0]->GetProperty("emby.id").asString(), "1436");
  EXPECT_FALSE(m_items[0]->IsFolder());
}

TEST_F(TestEmbyDirectory, GenresOfTheSeriesOfAllLibraries)
{
  m_transport.Answer("/Genres", HTTP_OK, LoadRecording("genres.json"));

  ASSERT_TRUE(List("genres/tvshows/"));
  EXPECT_EQ(Request().GetOption("IncludeItemTypes"), "Series");
  EXPECT_FALSE(Request().HasOption("ParentId"));
}

TEST_F(TestEmbyDirectory, LatestOfALibrary)
{
  m_transport.Answer(USER + "/Items/Latest", HTTP_OK, LoadRecording("latest-library.json"));

  ASSERT_TRUE(List("latest/1608/"));
  EXPECT_EQ(Request().GetOption("ParentId"), "1608");
  EXPECT_EQ(Request().GetOption("Limit"), "6");
  EXPECT_EQ(m_items.Size(), 5);
}

TEST_F(TestEmbyDirectory, SoundTracksAndSubtitlesBeginWithWhatPlaysWhenAsked)
{
  CVariant playbackInfo;
  ASSERT_TRUE(CJSONVariantParser::Parse(LoadRecording("playbackinfo-streams.json"), playbackInfo));
  playbackInfo["MediaSources"][0]["DefaultAudioStreamIndex"] = 3;
  playbackInfo["MediaSources"][0]["DefaultSubtitleStreamIndex"] = 5;
  std::string answer;
  ASSERT_TRUE(CJSONVariantWriter::Write(playbackInfo, answer, true));
  m_transport.Answer("/Items/157/PlaybackInfo", HTTP_OK, answer);

  ASSERT_TRUE(List("audio/157/?default=first"));
  ASSERT_EQ(m_items.Size(), 3);
  EXPECT_EQ(m_items[0]->GetProperty("emby.index").asInteger(), 3);
  EXPECT_EQ(m_items[1]->GetProperty("emby.index").asInteger(), 1);
  EXPECT_EQ(m_items[2]->GetProperty("emby.index").asInteger(), 2);

  m_items.Clear();
  ASSERT_TRUE(List("subtitles/157/?default=first"));
  ASSERT_EQ(m_items.Size(), 5);
  EXPECT_EQ(m_items[0]->GetProperty("emby.index").asInteger(), 5);
  EXPECT_EQ(m_items[1]->GetProperty("emby.index").asInteger(), -1);

  // as the server has them otherwise, after the entry for none
  m_items.Clear();
  ASSERT_TRUE(List("subtitles/157/"));
  ASSERT_EQ(m_items.Size(), 5);
  EXPECT_EQ(m_items[0]->GetProperty("emby.index").asInteger(), -1);
  EXPECT_EQ(m_items[2]->GetProperty("emby.index").asInteger(), 5);
}

TEST_F(TestEmbyDirectory, IgnoresWhatFollowsAQuestionMark)
{
  m_transport.Answer(USER + "/Items/Resume", HTTP_OK, LoadRecording("resume.json"));

  ASSERT_TRUE(List("resume/?rev=7"));
  EXPECT_EQ(Request().GetWithoutOptions(), API + USER + "/Items/Resume");
  EXPECT_EQ(m_items.Size(), 2);
}

TEST_F(TestEmbyDirectory, NothingToListWhileAnIdIsMissing)
{
  EXPECT_TRUE(List("details/"));
  EXPECT_TRUE(List("series/?rev=2"));
  EXPECT_TRUE(List("similar"));
  EXPECT_TRUE(List("versions/"));
  EXPECT_TRUE(List("audio/?rev=2"));
  EXPECT_TRUE(List("subtitles"));
  EXPECT_TRUE(List("person/"));
  EXPECT_TRUE(List("genres"));
  EXPECT_EQ(m_items.Size(), 0);
  EXPECT_TRUE(m_transport.m_requests.empty());
}

TEST_F(TestEmbyDirectory, NothingElseCanBeListed)
{
  EXPECT_FALSE(List("bogus/"));
  EXPECT_FALSE(List("item/142"));
  EXPECT_FALSE(List("resume/142/"));
  EXPECT_FALSE(List("genres/music/"));
  EXPECT_TRUE(m_transport.m_requests.empty());
}

TEST_F(TestEmbyDirectory, FailsWhenTheServerDoes)
{
  m_transport.Answer(USER + "/Items", 500, "");

  EXPECT_FALSE(List("movies/101/"));
  EXPECT_EQ(m_items.Size(), 0);
}
