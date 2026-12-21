/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "PhoneInput.h"

#include "ServiceBroker.h"
#include "guilib/GUIMessage.h"
#include "messaging/ApplicationMessenger.h"

#include <utility>

#if defined(HAS_WEB_SERVER)
#include "PhoneInputPage.h"
#include "QRCode.h"
#include "filesystem/File.h"
#include "jobs/JobManager.h"
#include "network/Network.h"
#include "network/WebServer.h"
#include "utils/StringUtils.h"
#include "utils/XTimeUtils.h"

#include <chrono>
#include <random>
#include <string_view>
#endif

using namespace KODI::TEXTINPUT;

#if defined(HAS_WEB_SERVER)

namespace
{
using namespace std::chrono_literals;

// How long the server goes on when the page is no longer needed, so that the phone gets its answer
constexpr auto LINGER_TIME{2s};

// Capitals and digits, which make a small QR code, without those that look alike
constexpr std::string_view CHARACTERS{"23456789ABCDEFGHJKLMNPQRSTUVWXYZ"};
constexpr int CODE_LENGTH{8};

std::string MakeCode()
{
  std::random_device device;
  std::uniform_int_distribution<size_t> pick{0, CHARACTERS.size() - 1};
  std::string code;
  for (int i = 0; i < CODE_LENGTH; ++i)
    code += CHARACTERS[pick(device)];
  return code;
}
} // namespace

class CPhoneInput::CServer
{
public:
  CServer(const std::string& path,
          const std::string& heading,
          std::vector<PhoneField> fields,
          Receiver receiver)
    : m_page(path, heading, std::move(fields), std::move(receiver))
  {
    m_server.RegisterRequestHandler(&m_page);
  }

  ~CServer() { m_server.Stop(); }

  bool Start() { return m_server.Start(0, "", ""); }
  uint16_t GetPort() const { return m_server.GetPort(); }
  void ClosePage() { m_page.Close(); }

private:
  CPhoneInputPage m_page;
  CWebServer m_server;
};

CPhoneInput::CPhoneInput(const std::string& heading,
                         std::vector<PhoneField> fields,
                         Receiver receiver)
{
  const CNetworkInterface* network{CServiceBroker::GetNetwork().GetFirstConnectedInterface()};
  const std::string host{network ? network->GetCurrentIPAddress() : ""};
  if (host.empty())
    return;

  const std::string code{MakeCode()};
  auto server{
      std::make_shared<CServer>("/" + code, heading, std::move(fields), std::move(receiver))};
  if (!server->Start())
    return;

  const std::string address{StringUtils::Format("http://{}:{}/{}", host, server->GetPort(), code)};
  const std::string file{"special://temp/phone-" + code + ".png"};
  if (!WriteQRCode(MakeQRCode(address), file))
    return;

  m_server = std::move(server);
  m_qrCode = file;
}

CPhoneInput::~CPhoneInput()
{
  if (!m_server)
    return;

  XFILE::CFile::Delete(m_qrCode);
  m_server->ClosePage();
  CServiceBroker::GetJobManager()->Submit([server = std::move(m_server)]
                                          { KODI::TIME::Sleep(LINGER_TIME); });
}

#else

class CPhoneInput::CServer
{
};

CPhoneInput::CPhoneInput(const std::string&, std::vector<PhoneField>, Receiver)
{
}

CPhoneInput::~CPhoneInput() = default;

#endif

CPhoneInput::Receiver CPhoneInput::ToWindow(int window)
{
  return [window](const std::vector<std::string>& values)
  {
    CGUIMessage message(GUI_MSG_PHONE_INPUT, 0, window);
    message.SetStringParams(values);
    CServiceBroker::GetAppMessenger()->SendGUIMessage(message, window);
  };
}
