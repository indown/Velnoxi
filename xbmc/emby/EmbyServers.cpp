/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyServers.h"

#include "filesystem/File.h"
#include "utils/JSONVariantParser.h"
#include "utils/JSONVariantWriter.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"
#include "utils/log.h"

#include <algorithm>
#include <mutex>
#include <utility>

using namespace KODI::EMBY;

CEmbyServers::CEmbyServers(std::string file) : m_file(std::move(file))
{
}

std::string CEmbyServers::GetDeviceId()
{
  std::unique_lock lock(m_lock);
  Load();
  if (m_deviceId.empty())
  {
    m_deviceId = StringUtils::CreateUUID();
    Save();
  }
  return m_deviceId;
}

std::vector<Server> CEmbyServers::GetAll()
{
  std::unique_lock lock(m_lock);
  Load();
  return m_servers;
}

std::optional<Server> CEmbyServers::Get(const std::string& id)
{
  std::unique_lock lock(m_lock);
  Load();
  const auto it{std::ranges::find(m_servers, id, &Server::id)};
  if (it == m_servers.end())
    return std::nullopt;
  return *it;
}

std::optional<Server> CEmbyServers::GetActive()
{
  std::unique_lock lock(m_lock);
  Load();
  if (m_servers.empty())
    return std::nullopt;
  const auto it{std::ranges::find(m_servers, m_activeId, &Server::id)};
  return it == m_servers.end() ? m_servers.front() : *it;
}

bool CEmbyServers::SetActive(const std::string& id)
{
  std::unique_lock lock(m_lock);
  Load();
  if (std::ranges::find(m_servers, id, &Server::id) == m_servers.end())
    return false;
  m_activeId = id;
  return Save();
}

bool CEmbyServers::Add(const Server& server)
{
  std::unique_lock lock(m_lock);
  Load();
  const auto it{std::ranges::find(m_servers, server.id, &Server::id)};
  if (it == m_servers.end())
    m_servers.emplace_back(server);
  else
    *it = server;
  m_activeId = server.id;
  return Save();
}

bool CEmbyServers::Remove(const std::string& id)
{
  std::unique_lock lock(m_lock);
  Load();
  if (std::erase_if(m_servers, [&id](const Server& server) { return server.id == id; }) == 0)
    return false;
  return Save();
}

void CEmbyServers::Load()
{
  if (m_loaded)
    return;
  m_loaded = true;

  std::vector<uint8_t> content;
  if (!XFILE::CFile::Exists(m_file) || XFILE::CFile().LoadFile(m_file, content) <= 0)
    return;

  CVariant root;
  if (!CJSONVariantParser::Parse(std::string(content.begin(), content.end()), root))
  {
    CLog::Log(LOGERROR, "Emby: {} is not readable, starting without servers", m_file);
    return;
  }

  m_deviceId = root["deviceId"].asString();
  m_activeId = root["active"].asString();
  for (auto it = root["servers"].begin_array(); it != root["servers"].end_array(); ++it)
  {
    const CVariant& entry{*it};
    m_servers.emplace_back(Server{.id = entry["id"].asString(),
                                  .name = entry["name"].asString(),
                                  .address = entry["address"].asString(),
                                  .userId = entry["userId"].asString(),
                                  .userName = entry["userName"].asString(),
                                  .accessToken = entry["accessToken"].asString()});
  }
}

bool CEmbyServers::Save() const
{
  CVariant root{CVariant::VariantTypeObject};
  root["deviceId"] = m_deviceId;
  root["active"] = m_activeId;
  root["servers"] = CVariant{CVariant::VariantTypeArray};
  for (const Server& server : m_servers)
  {
    CVariant entry{CVariant::VariantTypeObject};
    entry["id"] = server.id;
    entry["name"] = server.name;
    entry["address"] = server.address;
    entry["userId"] = server.userId;
    entry["userName"] = server.userName;
    entry["accessToken"] = server.accessToken;
    root["servers"].push_back(std::move(entry));
  }

  std::string content;
  XFILE::CFile file;
  if (!CJSONVariantWriter::Write(root, content, false) || !file.OpenForWrite(m_file, true) ||
      file.Write(content.data(), content.size()) != static_cast<ssize_t>(content.size()))
  {
    CLog::Log(LOGERROR, "Emby: unable to write {}", m_file);
    return false;
  }
  return true;
}
