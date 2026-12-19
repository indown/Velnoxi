/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyService.h"

#include "EmbyItems.h"
#include "EmbyVoiceSearch.h"
#include "FileItem.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIWindow.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "messaging/ApplicationMessenger.h"
#include "utils/SystemInfo.h"
#include "utils/Variant.h"

#include <utility>

using namespace KODI::EMBY;

namespace
{
constexpr int HTTP_UNAUTHORIZED{401};
constexpr int HTTP_BAD_REQUEST{400};

CGUIWindow* GetHomeWindow()
{
  CGUIComponent* gui{CServiceBroker::GetGUI()};
  return gui ? gui->GetWindowManager().GetWindow(WINDOW_HOME) : nullptr;
}
} // namespace

CEmbyService::CEmbyService()
  : m_transport(m_curl, [this](const std::string& url, int status) { OnAnswer(url, status); }),
    m_servers("special://profile/emby.json"),
    m_liveUpdates(*this),
    m_playbackReporter(*this),
    m_walls("special://profile/emby-walls.json")
{
  PublishActiveServer();
}

std::vector<Server> CEmbyService::GetServers()
{
  return m_servers.GetAll();
}

std::optional<Server> CEmbyService::GetActiveServer()
{
  return m_servers.GetActive();
}

std::optional<CEmbyClient> CEmbyService::GetClient(const std::string& serverId)
{
  std::optional<Server> server{m_servers.Get(serverId)};
  if (!server)
    return std::nullopt;
  return CEmbyClient{std::move(*server), GetDevice(), m_transport};
}

int CEmbyService::SignIn(const std::string& address,
                         const std::string& userName,
                         const std::string& password,
                         Server& server)
{
  // without the observer, which would take a wrong password for the end of the sign-in in use
  const int status{CEmbyClient::SignIn(m_curl, GetDevice(), address, userName, password, server)};
  if (status == HTTP_OK)
  {
    m_servers.Add(server);
    PublishActiveServer();
  }
  return status;
}

void CEmbyService::SignOut(const std::string& serverId)
{
  if (const auto client{GetClient(serverId)})
    client->Post("/Sessions/Logout", {}, CVariant{});
  m_servers.Remove(serverId);
  PublishActiveServer();
}

bool CEmbyService::SetFavourite(const std::string& serverId,
                                const std::string& itemId,
                                bool favourite)
{
  const std::optional<CEmbyClient> client{GetClient(serverId)};
  if (!client || !KODI::EMBY::SetFavourite(*client, itemId, favourite))
    return false;
  NotifyChanged(itemId);
  return true;
}

bool CEmbyService::HideFromResume(const std::string& serverId, const std::string& itemId)
{
  const std::optional<CEmbyClient> client{GetClient(serverId)};
  if (!client || !KODI::EMBY::HideFromResume(*client, itemId))
    return false;
  NotifyChanged(itemId);
  return true;
}

bool CEmbyService::SetPlayed(const std::string& serverId, const std::string& itemId, bool played)
{
  const std::optional<CEmbyClient> client{GetClient(serverId)};
  if (!client || !KODI::EMBY::SetPlayed(*client, itemId, played))
    return false;
  NotifyChanged(itemId);
  return true;
}

bool CEmbyService::SetActiveServer(const std::string& serverId)
{
  if (!m_servers.SetActive(serverId))
    return false;
  PublishActiveServer();
  return true;
}

void CEmbyService::NotifyChanged(const std::string& ownItemId /* = "" */)
{
  if (!ownItemId.empty())
    m_liveUpdates.ExpectOwnChange(ownItemId);
  if (CGUIWindow * home{GetHomeWindow()})
    home->SetProperty("emby.revision", ++m_revision);
}

void CEmbyService::Publish(const std::string& property, const std::string& value)
{
  if (CGUIWindow * home{GetHomeWindow()})
    home->SetProperty(property, value);
}

void CEmbyService::PublishWall()
{
  const Wall wall{m_walls.GetCurrent().value_or(Wall{})};
  Publish("vx.library", wall.list);
  Publish("emby.wall.kind", wall.kind);
  Publish("emby.wall.title", wall.title);
  Publish("emby.wall.parent", m_walls.GetParentTitle());
  Publish("emby.wall.depth", std::to_string(m_walls.GetDepth()));
  Publish("emby.wall.image", wall.image);
  Publish("emby.wall.sort", wall.sort);
  Publish("emby.wall.order", wall.descending ? "descending" : "ascending");
  Publish("emby.wall.reversed", wall.IsReversed() ? "true" : "");
  Publish("emby.wall.filter", wall.filter);
  Publish("emby.wall.genre", wall.genreId);
  Publish("emby.wall.genrename", wall.genreName);
  Publish("emby.wall.options", wall.GetOptions());
}

void CEmbyService::Refresh()
{
  // any answer will do: it is the observer of the transport that draws the conclusion
  if (const std::optional<Server> server{m_servers.GetActive()})
  {
    CVariant info;
    CEmbyClient{*server, GetDevice(), m_transport}.Get("/System/Info", {}, info);
  }
  NotifyChanged();
}

void CEmbyService::PublishActiveServer()
{
  const std::optional<Server> active{m_servers.GetActive()};
  m_liveUpdates.Follow(active ? GetLiveUrl(*active, GetDevice()) : "");

  CGUIWindow* home{GetHomeWindow()};
  if (!home)
    return;

  const Server server{active.value_or(Server{})};
  home->SetProperty("emby.server", server.id);
  home->SetProperty("emby.servername", server.name);
  home->SetProperty("emby.username", server.userName);
  home->SetProperty("emby.voice", IsVoiceSearchAvailable());
  m_status = Status::OK;
  home->SetProperty("emby.status", "");
  NotifyChanged();
}

void CEmbyService::OnAnswer(const std::string& url, int status)
{
  const std::optional<Server> server{m_servers.GetActive()};
  if (!server || !url.starts_with(server->address + "/"))
    return;

  if (status == 0)
    PublishStatus(Status::OFFLINE);
  else if (status == HTTP_UNAUTHORIZED)
    PublishStatus(Status::EXPIRED);
  else if (status < HTTP_BAD_REQUEST)
    PublishStatus(Status::OK);
}

void CEmbyService::PublishStatus(Status status)
{
  if (m_status.exchange(status) == status)
    return;

  CGUIWindow* home{GetHomeWindow()};
  if (!home)
    return;
  home->SetProperty("emby.status", status == Status::OFFLINE   ? "offline"
                                   : status == Status::EXPIRED ? "expired"
                                                               : "");

  // The home window shows other things now, and its focus must be where they are. This is
  // seldom the thread of the GUI, which may itself be waiting for the request to finish.
  const CGUIWindowManager& windows{CServiceBroker::GetGUI()->GetWindowManager()};
  if (windows.GetActiveWindow() == WINDOW_HOME && !windows.HasModalDialog(true))
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_GUI_ACTIVATE_WINDOW, WINDOW_HOME, 1);
}

Device CEmbyService::GetDevice()
{
  return {.id = m_servers.GetDeviceId(), .name = CSysInfo::GetDeviceName()};
}

bool KODI::EMBY::MarkWatched(const CFileItem& item, bool watched)
{
  const CURL url{item.GetPath()};
  if (!url.IsProtocol("emby"))
    return false;

  // lists give every item its id; of something playable the path holds it as well
  std::string serverId;
  std::string itemId{item.GetProperty("emby.id").asString()};
  if (itemId.empty())
    ParseItemPath(item.GetPath(), serverId, itemId);
  if (!itemId.empty())
    CServiceBroker::GetEmbyService().SetPlayed(url.GetHostName(), itemId, watched);
  return true;
}
