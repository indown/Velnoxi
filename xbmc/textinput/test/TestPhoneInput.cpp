/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ServiceBroker.h"
#include "filesystem/CurlFile.h"
#include "network/DNSNameCache.h"
#include "network/WebServer.h"
#include "textinput/PhoneInputPage.h"
#include "textinput/QRCode.h"
#include "utils/StringUtils.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>

using namespace KODI::TEXTINPUT;

namespace
{
constexpr auto PATH{"/CODE"};
} // namespace

class TestPhoneInput : public testing::Test
{
protected:
  void SetUp() override
  {
    CServiceBroker::RegisterDNSNameCache(std::make_shared<CDNSNameCache>());
    m_server.RegisterRequestHandler(&m_page);
    ASSERT_TRUE(m_server.Start(0, "", ""));
  }

  void TearDown() override
  {
    m_server.Stop();
    CServiceBroker::UnregisterDNSNameCache();
  }

  std::string GetUrl(const std::string& path) const
  {
    return StringUtils::Format("http://127.0.0.1:{}{}", m_server.GetPort(), path);
  }

  std::string Get()
  {
    XFILE::CCurlFile curl;
    std::string page;
    EXPECT_TRUE(curl.Get(GetUrl(PATH), page));
    return page;
  }

  // as a browser sends the form
  bool Post(const std::string& form)
  {
    XFILE::CCurlFile curl;
    curl.SetMimeType("text/plain");
    std::string page;
    return curl.Post(GetUrl(PATH), form, page);
  }

  std::optional<std::vector<std::string>> m_received;
  CPhoneInputPage m_page{PATH,
                         "Sign <in>",
                         {{"Server", TextKind::ADDRESS, "host\"1"},
                          {"User", TextKind::USERNAME, ""},
                          {"Password", TextKind::PASSWORD, ""}},
                         [this](const std::vector<std::string>& values) { m_received = values; }};
  CWebServer m_server;
};

TEST_F(TestPhoneInput, ShowsForm)
{
  const std::string page{Get()};
  EXPECT_NE(page.find("<h1>Sign &lt;in&gt;</h1>"), std::string::npos);
  EXPECT_NE(page.find("<label>Server<input name=\"0\" value=\"host&quot;1\""), std::string::npos);
  EXPECT_NE(page.find("<label>Password<input name=\"2\" value=\"\" type=\"password\""),
            std::string::npos);
}

TEST_F(TestPhoneInput, IsOnlyFoundAtItsAddress)
{
  XFILE::CCurlFile curl;
  std::string page;
  EXPECT_FALSE(curl.Get(GetUrl("/"), page));
  EXPECT_FALSE(curl.Get(GetUrl("/CODE2"), page));
}

TEST_F(TestPhoneInput, TakesForm)
{
  EXPECT_TRUE(Post("0= 192.168.1.10:8096 \r\n1=用户\r\n2= a=b \r\n"));
  ASSERT_TRUE(m_received);
  EXPECT_EQ(*m_received, (std::vector<std::string>{"192.168.1.10:8096", "用户", " a=b "}));

  // what may have to be corrected is still there, the password is not
  const std::string page{Get()};
  EXPECT_NE(page.find("value=\"192.168.1.10:8096\""), std::string::npos);
  EXPECT_NE(page.find("value=\"用户\""), std::string::npos);
  EXPECT_EQ(page.find("a=b"), std::string::npos);
}

TEST_F(TestPhoneInput, TakesFormWithoutPassword)
{
  EXPECT_TRUE(Post("0=host\r\n1=user\r\n2=\r\n"));
  ASSERT_TRUE(m_received);
  EXPECT_EQ(*m_received, (std::vector<std::string>{"host", "user", ""}));
}

TEST_F(TestPhoneInput, TakesNothingOnceClosed)
{
  m_page.Close();
  EXPECT_EQ(Get().find("<form"), std::string::npos);
  EXPECT_TRUE(Post("0=host\r\n1=user\r\n2=\r\n"));
  EXPECT_FALSE(m_received);
}

TEST(TestQRCode, KeepsCodeOfAddressSmall)
{
  // 25 squares, instead of 29 for an address with lower case letters
  EXPECT_EQ(MakeQRCode("http://192.168.255.255:65535/ABCDEFGH").size(), 25U);
  EXPECT_EQ(MakeQRCode("http://192.168.255.255:65535/abcdefgh").size(), 29U);
}
