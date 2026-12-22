/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "emby/EmbyWalls.h"
#include "filesystem/File.h"
#include "test/TestUtils.h"

#include <optional>
#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;

namespace
{
const std::string SERVER_ID{"feedfacefeedfacefeedfacefeedface"};
const Wall MOVIES{.list = "movies/101", .kind = "movies", .title = "电影"};
const Wall FOLDER{.list = "folder/1610", .kind = "folder", .title = "其他"};

class TestEmbyWalls : public testing::Test
{
protected:
  TestEmbyWalls() : m_file(XBMC_CREATETEMPFILE(".json")), m_path(XBMC_TEMPFILEPATH(m_file))
  {
    // Only its name is used. Windows lets nobody else write a file that is open.
    m_file->Close();
  }
  ~TestEmbyWalls() override { XBMC_DELETETEMPFILE(m_file); }

  XFILE::CFile* m_file;
  const std::string m_path;
};
} // namespace

TEST_F(TestEmbyWalls, StartsWithoutAWall)
{
  CEmbyWalls walls{m_path};

  EXPECT_FALSE(walls.GetCurrent().has_value());
  EXPECT_EQ(walls.GetDepth(), 0U);
  EXPECT_FALSE(walls.Back());
}

TEST_F(TestEmbyWalls, AWallComesByNameWithEverythingOnIt)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);

  const std::optional<Wall> wall{walls.GetCurrent()};
  ASSERT_TRUE(wall.has_value());
  EXPECT_EQ(wall->list, "movies/101");
  EXPECT_EQ(wall->title, "电影");
  EXPECT_EQ(wall->sort, "name");
  EXPECT_FALSE(wall->descending);
  EXPECT_TRUE(wall->HasLetters());
  EXPECT_EQ(wall->GetOptions(), "sort=name&order=ascending&letters=true&");
}

TEST_F(TestEmbyWalls, WorkOfAPersonAndACollectionComeByRelease)
{
  CEmbyWalls walls{m_path};

  walls.Open(SERVER_ID, {.list = "person/538", .kind = "person", .title = "克里斯托弗·诺兰"}, false);
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=released&order=descending&");

  walls.Open(SERVER_ID, {.list = "folder/1638", .kind = "boxset", .title = "沙丘系列"}, false);
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=released&order=ascending&");
}

TEST_F(TestEmbyWalls, AnOrderIsReversedWhenItRunsAgainstItsUsualDirection)
{
  CEmbyWalls walls{m_path};

  walls.Open(SERVER_ID, MOVIES, false);
  EXPECT_FALSE(walls.GetCurrent()->IsReversed());
  walls.SetSort("name");
  EXPECT_TRUE(walls.GetCurrent()->IsReversed());
  walls.SetSort("rating");
  EXPECT_FALSE(walls.GetCurrent()->IsReversed());

  // a collection begins with its first film, and going back to that order does too
  walls.Open(SERVER_ID, {.list = "folder/1638", .kind = "boxset", .title = "沙丘系列"}, false);
  EXPECT_FALSE(walls.GetCurrent()->IsReversed());
  walls.SetSort("name");
  walls.SetSort("released");
  EXPECT_FALSE(walls.GetCurrent()->descending);
  EXPECT_FALSE(walls.GetCurrent()->IsReversed());
  walls.SetSort("released");
  EXPECT_TRUE(walls.GetCurrent()->IsReversed());
}

TEST_F(TestEmbyWalls, FoldersDoNotGoUnderLetters)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, FOLDER, false);

  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=name&order=ascending&");
}

TEST_F(TestEmbyWalls, AnotherOrderRunsDownwardsAndTurnsRoundWhenAskedForAgain)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);

  walls.SetSort("added");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=added&order=descending&");
  walls.SetSort("added");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=added&order=ascending&");
  walls.SetSort("name");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=name&order=ascending&letters=true&");
  walls.SetSort("name");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=name&order=descending&letters=true&");
}

TEST_F(TestEmbyWalls, AnOrderThereIsNotChangesNothing)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);

  walls.SetSort("size");
  EXPECT_EQ(walls.GetCurrent()->sort, "name");
}

TEST_F(TestEmbyWalls, LeavesOutWhatWasWatchedAndOtherGenres)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);

  walls.SetFilter("unplayed");
  walls.SetGenre("163", "动画");
  EXPECT_EQ(walls.GetCurrent()->genreName, "动画");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(),
            "sort=name&order=ascending&filter=unplayed&genre=163&letters=true&");

  walls.SetFilter("bogus");
  EXPECT_EQ(walls.GetCurrent()->filter, "unplayed");

  walls.SetFilter("");
  walls.SetGenre("", "");
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=name&order=ascending&letters=true&");
}

TEST_F(TestEmbyWalls, GoesIntoWhatAWallHoldsAndComesBack)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, FOLDER, false);
  walls.Open(SERVER_ID, {.list = "folder/1624", .kind = "folder", .title = "旅行 2024"}, true);

  EXPECT_EQ(walls.GetDepth(), 2U);
  EXPECT_EQ(walls.GetCurrent()->list, "folder/1624");
  EXPECT_EQ(walls.GetParentTitle(), "其他");

  EXPECT_TRUE(walls.Back());
  EXPECT_EQ(walls.GetCurrent()->list, "folder/1610");
  EXPECT_EQ(walls.GetParentTitle(), "");
  EXPECT_FALSE(walls.Back());
  EXPECT_EQ(walls.GetDepth(), 1U);
}

TEST_F(TestEmbyWalls, AWallFromElsewhereStartsAfresh)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, FOLDER, false);
  walls.Open(SERVER_ID, {.list = "folder/1624", .kind = "folder", .title = "旅行 2024"}, true);
  walls.Open(SERVER_ID, MOVIES, false);

  EXPECT_EQ(walls.GetDepth(), 1U);
  EXPECT_EQ(walls.GetCurrent()->list, "movies/101");
}

TEST_F(TestEmbyWalls, WhatWasLeftOutComesBackWithTheWall)
{
  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);
  walls.SetFilter("unplayed");
  walls.SetGenre("163", "动画");

  walls.Open(SERVER_ID, MOVIES, false);
  EXPECT_EQ(walls.GetCurrent()->filter, "");
  EXPECT_EQ(walls.GetCurrent()->genreId, "");
}

TEST_F(TestEmbyWalls, KeepsTheOrderOfAListBetweenRuns)
{
  {
    CEmbyWalls walls{m_path};
    walls.Open(SERVER_ID, MOVIES, false);
    walls.SetSort("rating");
    walls.SetSort("rating");
  }

  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);
  EXPECT_EQ(walls.GetCurrent()->GetOptions(), "sort=rating&order=ascending&");

  // of that list on that server only
  walls.Open(SERVER_ID, {.list = "movies/1608", .kind = "movies", .title = "动漫"}, false);
  EXPECT_EQ(walls.GetCurrent()->sort, "name");
  walls.Open("another-server", MOVIES, false);
  EXPECT_EQ(walls.GetCurrent()->sort, "name");
}

TEST_F(TestEmbyWalls, TheOrderOfAPersonsWorkIsNotKept)
{
  const Wall person{.list = "person/538", .kind = "person", .title = "克里斯托弗·诺兰"};
  {
    CEmbyWalls walls{m_path};
    walls.Open(SERVER_ID, person, false);
    walls.SetSort("name");
    EXPECT_EQ(walls.GetCurrent()->sort, "name");
  }

  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, person, false);
  EXPECT_EQ(walls.GetCurrent()->sort, "released");
}

TEST_F(TestEmbyWalls, StartsInTheUsualOrderWhenTheFileIsDamaged)
{
  XFILE::CFile file;
  ASSERT_TRUE(file.OpenForWrite(m_path, true));
  const std::string content{"{ this is not JSON"};
  file.Write(content.data(), content.size());
  file.Close();

  CEmbyWalls walls{m_path};
  walls.Open(SERVER_ID, MOVIES, false);
  EXPECT_EQ(walls.GetCurrent()->sort, "name");
}
