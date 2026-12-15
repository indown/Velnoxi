/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "emby/EmbyClient.h"
#include "emby/EmbyLiveUpdates.h"

#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

TEST(TestEmbyLiveUpdates, AddressOfTheConnection)
{
  Server server{SERVER};
  const std::string signIn{"/embywebsocket?api_key=test-token&deviceId=device-1"};
  EXPECT_EQ(GetLiveUrl(server, DEVICE), "ws://emby.test:8096" + signIn);

  server.address = "https://media.test/emby-server";
  EXPECT_EQ(GetLiveUrl(server, DEVICE), "wss://media.test/emby-server" + signIn);
}

TEST(TestEmbyLiveUpdates, WhatAnotherDeviceDidIsNews)
{
  const std::string played{
      R"({"MessageType": "UserDataChanged", "MessageId": "1",
          "Data": {"UserId": "u", "UserDataList": [{"Played": true, "ItemId": "1127"},
                                                   {"UnplayedItemCount": 0, "ItemId": "1122"}]}})"};

  EXPECT_TRUE(IsNews(played, ""));
  EXPECT_TRUE(IsNews(played, "142"));

  // the server tells everyone, also who it has it from
  EXPECT_FALSE(IsNews(played, "1127"));
}

TEST(TestEmbyLiveUpdates, ChangesOfTheLibraryAreNews)
{
  EXPECT_TRUE(IsNews(R"({"MessageType": "LibraryChanged",
                         "Data": {"ItemsAdded": ["9"], "IsEmpty": false}})",
                     "9"));
  EXPECT_FALSE(
      IsNews(R"({"MessageType": "LibraryChanged", "Data": {"ItemsAdded": [], "IsEmpty": true}})",
             ""));
}

TEST(TestEmbyLiveUpdates, TheRestIsNot)
{
  EXPECT_FALSE(
      IsNews(R"({"MessageType": "RefreshProgress", "Data": {"ItemId": "101", "Progress": "0"}})",
             ""));
  EXPECT_FALSE(IsNews(R"({"MessageType": "RestartRequired", "Data": ""})", ""));
  EXPECT_FALSE(IsNews("", ""));
  EXPECT_FALSE(IsNews("not JSON", ""));
}
