/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "EmbyClient.h"
#include "EmbyLiveUpdates.h"
#include "EmbyPlayback.h"
#include "EmbyServers.h"
#include "EmbyTransport.h"
#include "EmbyWalls.h"

#include <atomic>
#include <optional>
#include <string>
#include <vector>

class CFileItem;

namespace KODI::EMBY
{

/*!
 * \brief Everything the application keeps alive to work with Emby servers.
 *
 * Skins learn about the server in use from properties of the home window: emby.server (its id,
 * empty when signed out), emby.servername, emby.username, emby.revision, which changes whenever
 * lists read from the server may have become stale, emby.status, which is "offline" while the
 * server does not answer, "expired" once it no longer accepts the sign-in, and else empty, and
 * emby.voice, which is "true" where the user can search by voice.
 *
 * Of the wall on screen, which the commands Emby.Browse and Emby.Wall... put there and change,
 * they learn from vx.library, where its list is below the server, and from emby.wall.kind,
 * emby.wall.title, emby.wall.parent (the title of the wall it was opened from),
 * emby.wall.depth (how many walls the user went through to it), emby.wall.image,
 * emby.wall.sort, emby.wall.order, emby.wall.reversed ("true" where the order runs against its
 * usual direction), emby.wall.filter, emby.wall.genre, emby.wall.genrename and
 * emby.wall.options, which is what follows the ? of the path of its list. emby.letters holds
 * the letters that have titles on the wall that was read last under letters.
 */
class CEmbyService
{
public:
  CEmbyService();

  std::vector<Server> GetServers();
  std::optional<Server> GetActiveServer();
  std::optional<CEmbyClient> GetClient(const std::string& serverId);

  //! \brief Make another of the servers the user is signed in on the one in use.
  bool SetActiveServer(const std::string& serverId);

  /*!
   * \brief Let lists that show what is on the server read it again.
   * \param ownItemId the item, if it was changed from here
   */
  void NotifyChanged(const std::string& ownItemId = "");

  //! \brief Tell skins something through a property of the home window.
  void Publish(const std::string& property, const std::string& value);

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

  //! \brief Have a server remember whether an item is a favourite of the user.
  bool SetFavourite(const std::string& serverId, const std::string& itemId, bool favourite);

  //! \brief Have a server leave an item out of what to go on watching, until it is played again.
  bool HideFromResume(const std::string& serverId, const std::string& itemId);

  //! \brief Have a server remember whether the user has watched an item.
  bool SetPlayed(const std::string& serverId, const std::string& itemId, bool played);

  CEmbyPlaybackReporter& GetPlaybackReporter() { return m_playbackReporter; }

  CEmbyWalls& GetWalls() { return m_walls; }

  //! \brief Tell skins about the wall on screen.
  void PublishWall();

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
  CEmbyLiveUpdates m_liveUpdates;
  CEmbyPlaybackReporter m_playbackReporter;
  CEmbyWalls m_walls;
};

/*!
 * \brief Have the server an item comes from remember whether the user has watched it.
 * \return false for an item that is no server's
 */
bool MarkWatched(const CFileItem& item, bool watched);

} // namespace KODI::EMBY
