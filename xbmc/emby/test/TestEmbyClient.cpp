/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTestUtils.h"
#include "emby/EmbyClient.h"
#include "utils/JSONVariantParser.h"
#include "utils/Variant.h"

#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using namespace KODI::EMBY;
using namespace KODI::EMBY::TEST;

namespace
{
constexpr int HTTP_UNAUTHORIZED = 401;

class TestEmbyClient : public testing::Test
{
protected:
  CTransport m_transport;
};
} // namespace

TEST_F(TestEmbyClient, SignInRemembersServerAndUser)
{
  m_transport.Answer("/System/Info/Public", HTTP_OK, LoadRecording("system-info-public.json"));
  m_transport.Answer("/Users/AuthenticateByName", HTTP_OK, LoadRecording("authenticate.json"));

  Server server;
  EXPECT_EQ(
      CEmbyClient::SignIn(m_transport, DEVICE, " emby.test:8096/ ", "tester", "secret", server),
      HTTP_OK);

  EXPECT_EQ(server.id, SERVER.id);
  EXPECT_EQ(server.name, SERVER.name);
  EXPECT_EQ(server.address, SERVER.address);
  EXPECT_EQ(server.userId, SERVER.userId);
  EXPECT_EQ(server.userName, SERVER.userName);
  EXPECT_EQ(server.accessToken, SERVER.accessToken);

  ASSERT_EQ(m_transport.m_requests.size(), 2U);
  const HttpRequest& request{m_transport.m_requests[1]};
  EXPECT_EQ(request.url, "http://emby.test:8096/emby/Users/AuthenticateByName");
  EXPECT_TRUE(request.post);
  EXPECT_EQ(CTransport::GetHeader(request, "Content-Type"), "application/json");

  CVariant credentials;
  ASSERT_TRUE(CJSONVariantParser::Parse(request.body, credentials));
  EXPECT_EQ(credentials["Username"].asString(), "tester");
  EXPECT_EQ(credentials["Pw"].asString(), "secret");
}

TEST_F(TestEmbyClient, SignInKeepsExplicitScheme)
{
  m_transport.Answer("/System/Info/Public", HTTP_OK, LoadRecording("system-info-public.json"));
  m_transport.Answer("/Users/AuthenticateByName", HTTP_OK, LoadRecording("authenticate.json"));

  Server server;
  EXPECT_EQ(
      CEmbyClient::SignIn(m_transport, DEVICE, "https://emby.test", "tester", "secret", server),
      HTTP_OK);
  EXPECT_EQ(server.address, "https://emby.test");
}

TEST_F(TestEmbyClient, SignInFailsOnWrongPassword)
{
  m_transport.Answer("/System/Info/Public", HTTP_OK, LoadRecording("system-info-public.json"));
  m_transport.Answer("/Users/AuthenticateByName", HTTP_UNAUTHORIZED, "");

  Server server;
  EXPECT_EQ(CEmbyClient::SignIn(m_transport, DEVICE, "emby.test:8096", "tester", "wrong", server),
            HTTP_UNAUTHORIZED);
  EXPECT_TRUE(server.accessToken.empty());
}

TEST_F(TestEmbyClient, SignInFailsWhenNotAnEmbyServer)
{
  m_transport.Answer("/System/Info/Public", HTTP_OK, "{}");
  m_transport.Answer("/Users/AuthenticateByName", HTTP_OK, "{}");

  Server server;
  EXPECT_EQ(CEmbyClient::SignIn(m_transport, DEVICE, "emby.test:8096", "tester", "secret", server),
            0);
}

TEST_F(TestEmbyClient, RequestsIntroduceDeviceAndUser)
{
  m_transport.Answer("/Users/" + SERVER.userId + "/Views", HTTP_OK, LoadRecording("views.json"));
  const CEmbyClient client{SERVER, DEVICE, m_transport};

  CVariant result;
  EXPECT_EQ(
      client.Get("/Users/" + SERVER.userId + "/Views", {{"Fields", "Overview,Genres"}}, result),
      HTTP_OK);
  EXPECT_EQ(result["Items"].size(), 2U);

  ASSERT_EQ(m_transport.m_requests.size(), 1U);
  const HttpRequest& request{m_transport.m_requests[0]};
  EXPECT_EQ(request.url, "http://emby.test:8096/emby/Users/" + SERVER.userId +
                             "/Views?Fields=Overview%2cGenres");
  EXPECT_FALSE(request.post);
  EXPECT_EQ(CTransport::GetHeader(request, "X-Emby-Token"), SERVER.accessToken);

  // a device name cannot break out of its quotes
  const std::string authorization{CTransport::GetHeader(request, "X-Emby-Authorization")};
  EXPECT_NE(authorization.find(R"(Device="Living%20Room%20%22TV%22%2c%20%e5%ae%a2%e5%8e%85")"),
            std::string::npos)
      << authorization;
  EXPECT_NE(authorization.find(R"(DeviceId="device-1")"), std::string::npos) << authorization;
}

TEST_F(TestEmbyClient, AnswerThatIsNotJsonCountsAsNoAnswer)
{
  m_transport.Answer("/System/Info/Public", HTTP_OK, "<html>It works!</html>");
  const CEmbyClient client{SERVER, DEVICE, m_transport};

  CVariant result;
  EXPECT_EQ(client.Get("/System/Info/Public", {}, result), 0);
  EXPECT_TRUE(result.isNull());
}

TEST_F(TestEmbyClient, UrlsOfVideosCarryTheToken)
{
  const CEmbyClient client{SERVER, DEVICE, m_transport};

  EXPECT_EQ(client.GetUrl("/Items/1/Images/Primary", {{"tag", "abc"}}),
            "http://emby.test:8096/emby/Items/1/Images/Primary?tag=abc");
  EXPECT_EQ(client.GetUrlWithToken("/Videos/1/stream.mkv", {{"static", "true"}}),
            "http://emby.test:8096/emby/Videos/1/stream.mkv?static=true&api_key=test-token");
}

TEST_F(TestEmbyClient, ObserverLearnsHowEachRequestWent)
{
  std::vector<std::pair<std::string, int>> seen;
  CObservedTransport observed{m_transport, [&seen](const std::string& url, int status)
                              { seen.emplace_back(url, status); }};
  m_transport.Answer("/System/Info/Public", HTTP_OK, LoadRecording("system-info-public.json"));
  const CEmbyClient client{SERVER, DEVICE, observed};

  CVariant result;
  EXPECT_EQ(client.Get("/System/Info/Public", {}, result), HTTP_OK);
  EXPECT_EQ(result["ServerName"].asString(), SERVER.name);
  EXPECT_EQ(client.Get("/Users/unknown", {}, result), 404);

  ASSERT_EQ(seen.size(), 2U);
  EXPECT_EQ(seen[0].first, "http://emby.test:8096/emby/System/Info/Public");
  EXPECT_EQ(seen[0].second, HTTP_OK);
  EXPECT_EQ(seen[1].second, 404);
}
