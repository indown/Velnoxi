/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "EmbyClient.h"
#include "EmbyPlayback.h"
#include "EmbyServers.h"
#include "EmbyTransport.h"

#include <atomic>
#include <optional>
#include <string>
#include <vector>

namespace KODI::EMBY
{

/*!
 * \brief Everything the application keeps alive to work with Emby servers.
 *
 * Skins learn about the server in use from properties of the home window: emby.server (its id,
 * empty when signed out), emby.servername, emby.username, emby.revision, which changes whenever
 * lists read from the server may have become stale, and emby.status, which is "offline" while
 * the server does not answer, "expired" once it no longer accepts the sign-in, and else empty.
 */
class CEmbyService
{
public:
  CEmbyService();

  std::vector<Server> GetServers();
  std::optional<CEmbyClient> GetClient(const std::string& serverId);

  //! \brief Make another of the servers the user is signed in on the one in use.
  bool SetActiveServer(const std::string& serverId);

  //! \brief Let lists that show what is on the server read it again.
  void NotifyChanged();

  //! \brief Find out whether the server in use answers, then have the lists read again.
  void Refresh();

  /*!
   * \brief Sign in on a server and remember it.
   * \param[out] server the server and its signed-in user, on success
   * \return the HTTP status of the server's answer, 0 if there was none
   */
  int SignIn(const std::string& address,
             const std::string& userName,
             const std::string& password,
             Server& server);

  //! \brief Give the access to a server back and forget it.
  void SignOut(const std::string& serverId);

  CEmbyPlaybackReporter& GetPlaybackReporter() { return m_playbackReporter; }

private:
  enum class Status
  {
    OK,
    OFFLINE,
    EXPIRED,
  };

  Device GetDevice();
  void PublishActiveServer();
  void OnAnswer(const std::string& url, int status);
  void PublishStatus(Status status);

  std::atomic<int> m_revision{0};
  std::atomic<Status> m_status{Status::OK};
  CCurlTransport m_curl;
  CObservedTransport m_transport;
  CEmbyServers m_servers;
  CEmbyPlaybackReporter m_playbackReporter;
};

} // namespace KODI::EMBY
