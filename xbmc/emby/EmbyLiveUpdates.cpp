/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyLiveUpdates.h"

#include "EmbyClient.h"
#include "EmbyService.h"
#include "URL.h"
#include "utils/JSONVariantParser.h"
#include "utils/Variant.h"
#include "utils/log.h"

#include <algorithm>
#include <mutex>
#include <utility>

using namespace KODI::EMBY;
using namespace std::chrono_literals;

namespace
{
// What stands between here and the server drops a connection that is silent for long, often
// after a minute
constexpr std::chrono::seconds PING_INTERVAL{30};

constexpr std::chrono::milliseconds FIRST_RETRY{2s};
constexpr std::chrono::milliseconds LAST_RETRY{60s};

// A connection that lasted this long was a good one: losing it is no reason to be patient
constexpr std::chrono::seconds LASTING{60};

// Waiting in short steps shows when the device was asleep in between: far more time has then
// passed on the clock than was waited for
constexpr std::chrono::milliseconds STEP{5s};
constexpr std::chrono::seconds ASLEEP{10};

// The server collects changes for half a second before it tells of them
constexpr std::chrono::seconds OWN_CHANGE{3};
} // namespace

std::string KODI::EMBY::GetLiveUrl(const Server& server, const Device& device)
{
  // http becomes ws and https wss. The sign-in has to be part of the address: with headers the
  // server takes the connection as well, and then never says a word.
  return "ws" + server.address.substr(std::min<size_t>(4, server.address.size())) +
         "/embywebsocket?api_key=" + CURL::Encode(server.accessToken) +
         "&deviceId=" + CURL::Encode(device.id);
}

bool KODI::EMBY::IsNews(const std::string& message, const std::string& ownItemId)
{
  CVariant parsed;
  if (!CJSONVariantParser::Parse(message, parsed))
    return false;

  const std::string type{parsed["MessageType"].asString()};
  const CVariant& data{parsed["Data"]};
  if (type == "LibraryChanged")
    return !data["IsEmpty"].asBoolean();
  if (type != "UserDataChanged")
    return false;

  const CVariant& items{data["UserDataList"]};
  return ownItemId.empty() ||
         std::none_of(items.begin_array(), items.end_array(), [&ownItemId](const CVariant& item)
                      { return item["ItemId"].asString() == ownItemId; });
}

CEmbyLiveUpdates::CEmbyLiveUpdates(CEmbyService& service)
  : CThread("EmbyLiveUpdates"),
    m_service(service)
{
  Create();
}

CEmbyLiveUpdates::~CEmbyLiveUpdates()
{
  m_bStop = true;
  m_interrupted = true;
  m_socket.Wake();
  StopThread();
}

void CEmbyLiveUpdates::Follow(const std::string& url)
{
  {
    std::unique_lock lock(m_lock);
    m_url = url;
    m_missed = false;
    m_interrupted = true;
  }
  m_socket.Wake();
  m_wake.Set();
}

void CEmbyLiveUpdates::ExpectOwnChange(const std::string& itemId)
{
  std::unique_lock lock(m_lock);
  m_ownItemId = itemId;
  m_ownChangeUntil = std::chrono::steady_clock::now() + OWN_CHANGE;
}

void CEmbyLiveUpdates::Process()
{
  std::chrono::milliseconds retry{FIRST_RETRY};
  while (!m_bStop)
  {
    std::string url;
    {
      std::unique_lock lock(m_lock);
      url = m_url;
      m_interrupted = m_bStop.load();
    }
    if (url.empty())
    {
      AbortableWait(m_wake);
      continue;
    }

    const auto started{std::chrono::steady_clock::now()};
    if (m_socket.Open(url, m_interrupted))
    {
      CLog::Log(LOGINFO, "Emby: the server tells of changes from now on");
      bool missed;
      {
        std::unique_lock lock(m_lock);
        missed = std::exchange(m_missed, true);
      }
      // what happened while there was no connection was told to nobody
      if (missed)
        m_service.Refresh();
      Listen();
      m_socket.Close();
    }
    else
    {
      std::unique_lock lock(m_lock);
      m_missed = true;
    }

    if (m_interrupted)
    {
      retry = FIRST_RETRY;
      continue;
    }
    if (std::chrono::steady_clock::now() - started >= LASTING)
      retry = FIRST_RETRY;
    CLog::Log(LOGDEBUG, "Emby: no connection that tells of changes, trying again in {} ms",
              retry.count());
    if (AbortableWait(m_wake, retry) == WAIT_TIMEDOUT)
      retry = std::min(retry * 2, LAST_RETRY);
    else
      retry = FIRST_RETRY;
  }
}

void CEmbyLiveUpdates::Listen()
{
  m_socket.Ping();
  auto lastPing{std::chrono::steady_clock::now()};
  while (!m_interrupted)
  {
    const auto clock{std::chrono::system_clock::now()};
    std::string message;
    const CEmbySocket::Result result{m_socket.Receive(message, STEP)};
    if (result == CEmbySocket::Result::CLOSED)
      return;
    if (result == CEmbySocket::Result::MESSAGE)
      OnMessage(message);

    if (std::chrono::system_clock::now() - clock > STEP + ASLEEP)
      return;

    if (const auto now{std::chrono::steady_clock::now()}; now - lastPing >= PING_INTERVAL)
    {
      if (!m_socket.HasHeard() || !m_socket.Ping())
        return;
      lastPing = now;
    }
  }
}

void CEmbyLiveUpdates::OnMessage(const std::string& message)
{
  std::string ownItemId;
  {
    std::unique_lock lock(m_lock);
    if (std::chrono::steady_clock::now() < m_ownChangeUntil)
      ownItemId = m_ownItemId;
  }
  if (IsNews(message, ownItemId))
    m_service.NotifyChanged();
}
