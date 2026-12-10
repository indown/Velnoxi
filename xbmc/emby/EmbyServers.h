/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "EmbyClient.h"
#include "threads/CriticalSection.h"

#include <optional>
#include <string>
#include <vector>

namespace KODI::EMBY
{

/*!
 * \brief The servers the user is signed in on, kept in a file between runs.
 *
 * Holds one user per server: signing in again on a server replaces the previous user.
 */
class CEmbyServers
{
public:
  explicit CEmbyServers(std::string file);

  //! \brief The id this installation is known by on servers, made up on first use.
  std::string GetDeviceId();

  std::vector<Server> GetAll();
  std::optional<Server> Get(const std::string& id);

  //! \brief The server in use: the one chosen or added last, else the first one.
  std::optional<Server> GetActive();
  bool SetActive(const std::string& id);

  //! \brief Remember a server and make it the one in use.
  bool Add(const Server& server);
  bool Remove(const std::string& id);

private:
  void Load();
  bool Save() const;

  CCriticalSection m_lock;
  const std::string m_file;
  bool m_loaded{false};
  std::string m_deviceId;
  std::string m_activeId;
  std::vector<Server> m_servers;
};

} // namespace KODI::EMBY
