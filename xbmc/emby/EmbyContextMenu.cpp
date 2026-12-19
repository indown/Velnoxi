/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyContextMenu.h"

#include "ContextMenuItem.h"
#include "EmbyService.h"
#include "FileItem.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "interfaces/builtins/Builtins.h"
#include "jobs/JobManager.h"
#include "media/MediaType.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"
#include "video/ContextMenus.h"
#include "video/VideoInfoTag.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

using namespace KODI::EMBY;

namespace
{
constexpr int LABEL_MARK_WATCHED{16103};
constexpr int LABEL_MARK_UNWATCHED{16104};
constexpr int LABEL_ADD_FAVOURITE{38908};
constexpr int LABEL_REMOVE_FAVOURITE{38909};
constexpr int LABEL_HIDE_FROM_RESUME{38910};
constexpr int LABEL_CHOOSE_STREAMS{38911};

// The page the Velnoxi skin has for choosing what to play an item with. It learns which item
// from the properties vx.choose, its id, and vx.choosetitle of the home window.
constexpr auto PAGE_CHOICES{"1124"};

//! \brief Has the server remember something about an item; the lists that show it follow.
class CServerAction : public IContextMenuItem
{
public:
  using Action = std::function<void(CEmbyService&)>;

  CServerAction(int label, Action action) : m_label(label), m_action(std::move(action)) {}

  bool IsVisible(const CFileItem&) const override { return true; }
  std::string GetLabel(const CFileItem&) const override
  {
    return CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(m_label);
  }
  bool Execute(const std::shared_ptr<CFileItem>&) const override
  {
    CServiceBroker::GetJobManager()->Submit([action = m_action]
                                            { action(CServiceBroker::GetEmbyService()); });
    return true;
  }

private:
  const int m_label;
  const Action m_action;
};

//! \brief Opens the page on which the user chooses what to play an episode with.
class CChooseStreams : public IContextMenuItem
{
public:
  bool IsVisible(const CFileItem&) const override { return true; }
  std::string GetLabel(const CFileItem&) const override
  {
    return CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(LABEL_CHOOSE_STREAMS);
  }
  bool Execute(const std::shared_ptr<CFileItem>& item) const override
  {
    const CVideoInfoTag& tag{*item->GetVideoInfoTag()};
    CEmbyService& service{CServiceBroker::GetEmbyService()};
    service.Publish("vx.choose", item->GetProperty("emby.id").asString());
    service.Publish("vx.choosetitle", StringUtils::Format("S{} E{}　{}", tag.m_iSeason,
                                                          tag.m_iEpisode, tag.GetTitle()));
    CBuiltins::GetInstance().Execute(std::string{"ActivateWindow("} + PAGE_CHOICES + ")");
    return true;
  }
};
} // namespace

bool KODI::EMBY::HasOwnContextMenu(const CFileItem& item)
{
  return CURL{item.GetPath()}.IsProtocol("emby");
}

ContextMenuView KODI::EMBY::GetContextMenu(const CFileItem& item)
{
  const std::string serverId{CURL{item.GetPath()}.GetHostName()};
  const std::string itemId{item.GetProperty("emby.id").asString()};
  if (itemId.empty() || !item.HasVideoInfoTag())
    return {};

  ContextMenuView menu;
  const CVideoInfoTag& tag{*item.GetVideoInfoTag()};

  // Not for a series: that would start with its first episode, wherever the user is
  if (!item.IsFolder())
  {
    if (const CONTEXTMENU::CVideoResume resume; resume.IsVisible(item))
      menu.emplace_back(std::make_shared<CONTEXTMENU::CVideoResume>());
    menu.emplace_back(std::make_shared<CONTEXTMENU::CVideoPlay>());
  }

  // a film has its page for this, an episode is played from a list
  if (tag.m_type == MediaTypeEpisode)
    menu.emplace_back(std::make_shared<CChooseStreams>());

  const bool watched{tag.GetPlayCount() > 0};
  menu.emplace_back(
      std::make_shared<CServerAction>(watched ? LABEL_MARK_UNWATCHED : LABEL_MARK_WATCHED,
                                      [serverId, itemId, watched](auto& service)
                                      { service.SetPlayed(serverId, itemId, !watched); }));

  if (tag.m_type == MediaTypeMovie || tag.m_type == MediaTypeTvShow)
  {
    const bool favourite{item.GetProperty("emby.favourite").asBoolean()};
    menu.emplace_back(
        std::make_shared<CServerAction>(favourite ? LABEL_REMOVE_FAVOURITE : LABEL_ADD_FAVOURITE,
                                        [serverId, itemId, favourite](auto& service)
                                        { service.SetFavourite(serverId, itemId, !favourite); }));
  }

  if (item.GetProperty("emby.resume").asBoolean())
  {
    menu.emplace_back(
        std::make_shared<CServerAction>(LABEL_HIDE_FROM_RESUME, [serverId, itemId](auto& service)
                                        { service.HideFromResume(serverId, itemId); }));
  }
  return menu;
}
