/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "FileItem.h"
#include "emby/EmbyContextMenu.h"
#include "emby/EmbyItems.h"
#include "utils/JSONVariantParser.h"
#include "utils/Variant.h"
#include "video/ContextMenus.h"

#include <memory>
#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

class TestEmbyContextMenu : public testing::Test
{
protected:
  // an item as a list of the server describes it
  std::shared_ptr<CFileItem> Make(const std::string& json)
  {
    CVariant dto;
    EXPECT_TRUE(CJSONVariantParser::Parse(json, dto));
    return CreateFileItem(dto, CEmbyClient{SERVER, DEVICE, m_transport});
  }

  CTransport m_transport;
};

TEST_F(TestEmbyContextMenu, FilmThatWasBegun)
{
  const auto film{Make(R"({"Id": "1", "Type": "Movie", "Name": "Film", "RunTimeTicks": 36000000000,
                          "UserData": {"PlaybackPositionTicks": 6000000000, "Played": false}})")};
  ContextMenuView menu{GetContextMenu(*film)};
  // go on, from the start, watched, favourite
  ASSERT_EQ(menu.size(), 4U);
  EXPECT_TRUE(std::dynamic_pointer_cast<const CONTEXTMENU::CVideoResume>(menu[0]));
  EXPECT_TRUE(std::dynamic_pointer_cast<const CONTEXTMENU::CVideoPlay>(menu[1]));

  // in the list of what to go on watching it can be taken out of that
  film->SetProperty("emby.resume", true);
  EXPECT_EQ(GetContextMenu(*film).size(), 5U);
}

TEST_F(TestEmbyContextMenu, EpisodeIsNoFavourite)
{
  const auto episode{Make(R"({"Id": "2", "Type": "Episode", "Name": "Pilot", "SeriesId": "3",
                             "UserData": {"Played": true}})")};
  const ContextMenuView menu{GetContextMenu(*episode)};
  // play, what to play it with, watched
  ASSERT_EQ(menu.size(), 3U);
  EXPECT_TRUE(std::dynamic_pointer_cast<const CONTEXTMENU::CVideoPlay>(menu[0]));
  EXPECT_FALSE(std::dynamic_pointer_cast<const CONTEXTMENU::CVideoPlay>(menu[1]));
}

TEST_F(TestEmbyContextMenu, SeriesIsNotPlayedFromTheMenu)
{
  const auto series{Make(R"({"Id": "3", "Type": "Series", "Name": "Series", "IsFolder": true,
                            "UserData": {"UnplayedItemCount": 2, "Played": false}})")};
  // watched, favourite
  const ContextMenuView menu{GetContextMenu(*series)};
  ASSERT_EQ(menu.size(), 2U);
  EXPECT_FALSE(std::dynamic_pointer_cast<const CONTEXTMENU::CVideoPlay>(menu[0]));
}

TEST_F(TestEmbyContextMenu, LibraryHasNoMenu)
{
  const auto library{Make(R"({"Id": "4", "Type": "CollectionFolder", "Name": "Films",
                             "IsFolder": true, "CollectionType": "movies"})")};
  EXPECT_TRUE(HasOwnContextMenu(*library));
  EXPECT_TRUE(GetContextMenu(*library).empty());
}

TEST_F(TestEmbyContextMenu, OnlyForItemsOfAServer)
{
  EXPECT_FALSE(HasOwnContextMenu(CFileItem{"/storage/film.mkv", false}));
}
