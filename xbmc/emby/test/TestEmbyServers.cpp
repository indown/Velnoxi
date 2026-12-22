/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "emby/EmbyServers.h"
#include "filesystem/File.h"
#include "test/TestUtils.h"

#include <optional>
#include <string>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
class TestEmbyServers : public testing::Test
{
protected:
  TestEmbyServers() : m_file(XBMC_CREATETEMPFILE(".json")), m_path(XBMC_TEMPFILEPATH(m_file))
  {
    // Only its name is used. Windows lets nobody else write a file that is open.
    m_file->Close();
  }
  ~TestEmbyServers() override { XBMC_DELETETEMPFILE(m_file); }

  void Write(const std::string& content) const
  {
    XFILE::CFile file;
    ASSERT_TRUE(file.OpenForWrite(m_path, true));
    file.Write(content.data(), content.size());
  }

  XFILE::CFile* m_file;
  const std::string m_path;
};
} // namespace

TEST_F(TestEmbyServers, StartsWithoutServers)
{
  CEmbyServers servers{m_path};

  EXPECT_TRUE(servers.GetAll().empty());
  EXPECT_FALSE(servers.Get(SERVER.id).has_value());
  EXPECT_FALSE(servers.Remove(SERVER.id));
}

TEST_F(TestEmbyServers, KeepsServersBetweenRuns)
{
  {
    CEmbyServers servers{m_path};
    EXPECT_TRUE(servers.Add(SERVER));
  }

  CEmbyServers servers{m_path};
  ASSERT_EQ(servers.GetAll().size(), 1U);
  const std::optional<Server> server{servers.Get(SERVER.id)};
  ASSERT_TRUE(server.has_value());
  EXPECT_EQ(server->name, SERVER.name);
  EXPECT_EQ(server->address, SERVER.address);
  EXPECT_EQ(server->userId, SERVER.userId);
  EXPECT_EQ(server->userName, SERVER.userName);
  EXPECT_EQ(server->accessToken, SERVER.accessToken);
}

TEST_F(TestEmbyServers, SigningInAgainReplacesTheUser)
{
  CEmbyServers servers{m_path};
  servers.Add(SERVER);

  Server other{SERVER};
  other.userId = "another";
  other.accessToken = "another-token";
  servers.Add(other);

  ASSERT_EQ(servers.GetAll().size(), 1U);
  EXPECT_EQ(servers.Get(SERVER.id)->accessToken, "another-token");
}

TEST_F(TestEmbyServers, UsesTheServerChosenLast)
{
  Server second{SERVER};
  second.id = "second";
  {
    CEmbyServers servers{m_path};
    EXPECT_FALSE(servers.GetActive().has_value());

    servers.Add(SERVER);
    servers.Add(second);
    EXPECT_EQ(servers.GetActive()->id, "second");

    EXPECT_TRUE(servers.SetActive(SERVER.id));
    EXPECT_FALSE(servers.SetActive("unknown"));
    EXPECT_EQ(servers.GetActive()->id, SERVER.id);
  }

  // the choice is kept between runs, and another server takes over when the chosen one goes
  CEmbyServers servers{m_path};
  EXPECT_EQ(servers.GetActive()->id, SERVER.id);
  servers.Remove(SERVER.id);
  EXPECT_EQ(servers.GetActive()->id, "second");
}

TEST_F(TestEmbyServers, ForgetsRemovedServers)
{
  {
    CEmbyServers servers{m_path};
    servers.Add(SERVER);
    EXPECT_TRUE(servers.Remove(SERVER.id));
    EXPECT_TRUE(servers.GetAll().empty());
  }

  CEmbyServers servers{m_path};
  EXPECT_TRUE(servers.GetAll().empty());
}

TEST_F(TestEmbyServers, DeviceIdStaysTheSame)
{
  std::string deviceId;
  {
    CEmbyServers servers{m_path};
    deviceId = servers.GetDeviceId();
    EXPECT_FALSE(deviceId.empty());
    EXPECT_EQ(servers.GetDeviceId(), deviceId);
  }

  CEmbyServers servers{m_path};
  EXPECT_EQ(servers.GetDeviceId(), deviceId);
}

TEST_F(TestEmbyServers, StartsOverWhenTheFileIsDamaged)
{
  Write("{\"servers\": [");

  CEmbyServers servers{m_path};
  EXPECT_TRUE(servers.GetAll().empty());
  EXPECT_TRUE(servers.Add(SERVER));
  EXPECT_EQ(servers.GetAll().size(), 1U);
}
