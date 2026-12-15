/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "EmbySocket.h"
#include "threads/CriticalSection.h"
#include "threads/Event.h"
#include "threads/Thread.h"

#include <atomic>
#include <chrono>
#include <string>

namespace KODI::EMBY
{

class CEmbyService;
struct Device;
struct Server;

//! \brief Where a server tells a signed-in user of changes while they happen.
std::string GetLiveUrl(const Server& server, const Device& device);

/*!
 * \brief Whether lists read from a server may be stale after a message from it.
 * \param ownItemId an item that was just changed from here, if any: the server tells everyone
 * of a change, also who made it
 */
bool IsNews(const std::string& message, const std::string& ownItemId);

/*!
 * \brief Has lists read again when something changes on the server in use: what the user plays
 * or marks on another device, and what is added to its libraries, edited or removed.
 *
 * The server says so over a connection that stays open. Where there can be none, as behind a
 * proxy that does not let it through, lists are as fresh as when they were last read.
 */
class CEmbyLiveUpdates : private CThread
{
public:
  explicit CEmbyLiveUpdates(CEmbyService& service);
  ~CEmbyLiveUpdates() override;

  //! \brief Listen to another server from now on.
  //! \param url what GetLiveUrl() says, empty for none
  void Follow(const std::string& url);

  //! \brief Expect the server to tell of a change that was made from here.
  void ExpectOwnChange(const std::string& itemId);

private:
  void Process() override;
  void Listen();
  void OnMessage(const std::string& message);

  CEmbyService& m_service;
  CEmbySocket m_socket;
  CEvent m_wake;
  std::atomic<bool> m_interrupted{false};

  CCriticalSection m_lock;
  std::string m_url;
  bool m_missed{false};
  std::string m_ownItemId;
  std::chrono::steady_clock::time_point m_ownChangeUntil;
};

} // namespace KODI::EMBY
