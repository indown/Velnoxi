/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <atomic>
#include <chrono>
#include <string>

namespace KODI::EMBY
{

/*!
 * \brief A WebSocket connection to a server, which sends messages over it as it sees fit.
 *
 * Belongs to one thread. Only Wake() may be called from others.
 */
class CEmbySocket
{
public:
  CEmbySocket();
  ~CEmbySocket();
  CEmbySocket(const CEmbySocket&) = delete;
  CEmbySocket& operator=(const CEmbySocket&) = delete;

  /*!
   * \brief Connect, which blocks until the server has agreed to it or not.
   * \param url a ws:// or wss:// address
   * \param interrupted gives the attempt up once it is true
   */
  bool Open(const std::string& url, const std::atomic<bool>& interrupted);
  void Close();

  enum class Result
  {
    MESSAGE,
    NOTHING,
    CLOSED,
  };

  //! \brief Wait for the next message, until the time is up or Wake() is called.
  Result Receive(std::string& message, std::chrono::milliseconds timeout);

  //! \brief Ask the other side for a sign of life, which HasHeard() then tells of.
  bool Ping();

  //! \brief Whether anything at all has arrived since the last Ping().
  bool HasHeard() const { return m_heard; }

  void Wake();

private:
  void* m_connection{nullptr};
  void* m_waiting;
  std::string m_partial;
  bool m_heard{false};
};

} // namespace KODI::EMBY
