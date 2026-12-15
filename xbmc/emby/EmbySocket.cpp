/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbySocket.h"

#include "ServiceBroker.h"
#include "filesystem/DllLibCurl.h"
#include "filesystem/File.h"
#include "filesystem/SpecialProtocol.h"
#include "settings/AdvancedSettings.h"
#include "settings/SettingsComponent.h"

#include <array>
#include <memory>
#include <utility>

using namespace KODI::EMBY;

namespace
{
constexpr long CONNECT_TIMEOUT_SECONDS{10};

// curl connects and shakes hands, then leaves the connection to curl_ws_recv() and curl_ws_send()
constexpr long CONNECT_ONLY_WEBSOCKET{2};

int OnProgress(void* interrupted, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
  return *static_cast<const std::atomic<bool>*>(interrupted) ? 1 : 0;
}
} // namespace

// Nothing is ever transferred through the multi handle: it lends its way of waiting, which
// another thread can end.
CEmbySocket::CEmbySocket() : m_waiting(g_curlInterface.multi_init())
{
}

CEmbySocket::~CEmbySocket()
{
  Close();
  g_curlInterface.multi_cleanup(m_waiting);
}

bool CEmbySocket::Open(const std::string& url, const std::atomic<bool>& interrupted)
{
  Close();
  m_connection = g_curlInterface.easy_init();
  if (!m_connection)
    return false;

  const std::shared_ptr<CAdvancedSettings> settings{
      CServiceBroker::GetSettingsComponent()->GetAdvancedSettings()};
  g_curlInterface.easy_setopt(m_connection, CURLOPT_URL, url.c_str());
  g_curlInterface.easy_setopt(m_connection, CURLOPT_CONNECT_ONLY, CONNECT_ONLY_WEBSOCKET);
  g_curlInterface.easy_setopt(m_connection, CURLOPT_CONNECTTIMEOUT, CONNECT_TIMEOUT_SECONDS);
  g_curlInterface.easy_setopt(m_connection, CURLOPT_NOSIGNAL, 1L);
  g_curlInterface.easy_setopt(m_connection, CURLOPT_USERAGENT, settings->m_userAgent.c_str());
  const std::string certificates{CSpecialProtocol::TranslatePath(settings->m_caTrustFile)};
  if (!certificates.empty() && XFILE::CFile::Exists(certificates))
    g_curlInterface.easy_setopt(m_connection, CURLOPT_CAINFO, certificates.c_str());

  g_curlInterface.easy_setopt(m_connection, CURLOPT_NOPROGRESS, 0L);
  g_curlInterface.easy_setopt(m_connection, CURLOPT_XFERINFOFUNCTION, OnProgress);
  g_curlInterface.easy_setopt(m_connection, CURLOPT_XFERINFODATA,
                              const_cast<std::atomic<bool>*>(&interrupted));

  if (g_curlInterface.easy_perform(m_connection) == CURLE_OK)
    return true;
  Close();
  return false;
}

void CEmbySocket::Close()
{
  if (m_connection)
    g_curlInterface.easy_cleanup(std::exchange(m_connection, nullptr));
  m_partial.clear();
  m_heard = false;
}

CEmbySocket::Result CEmbySocket::Receive(std::string& message, std::chrono::milliseconds timeout)
{
  bool waited{false};
  while (true)
  {
    std::array<char, 4096> buffer;
    size_t received{0};
    const curl_ws_frame* frame{nullptr};
    const CURLcode result{
        curl_ws_recv(m_connection, buffer.data(), buffer.size(), &received, &frame)};

    if (result == CURLE_AGAIN)
    {
      if (waited)
        return Result::NOTHING;

      curl_socket_t socket{CURL_SOCKET_BAD};
      g_curlInterface.easy_getinfo(m_connection, CURLINFO_ACTIVESOCKET, &socket);
      curl_waitfd incoming{socket, CURL_WAIT_POLLIN, 0};
      curl_multi_poll(m_waiting, &incoming, 1, static_cast<int>(timeout.count()), nullptr);
      waited = true;
      continue;
    }
    if (result != CURLE_OK || (frame->flags & CURLWS_CLOSE))
      return Result::CLOSED;

    m_heard = true;
    if (!(frame->flags & CURLWS_TEXT))
      continue;

    m_partial.append(buffer.data(), received);
    if (frame->bytesleft == 0 && !(frame->flags & CURLWS_CONT))
    {
      message = std::exchange(m_partial, {});
      return Result::MESSAGE;
    }
  }
}

bool CEmbySocket::Ping()
{
  m_heard = false;
  size_t sent{0};
  return curl_ws_send(m_connection, "", 0, &sent, 0, CURLWS_PING) == CURLE_OK;
}

void CEmbySocket::Wake()
{
  curl_multi_wakeup(m_waiting);
}
