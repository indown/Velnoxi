/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyFile.h"

#include "EmbyClient.h"
#include "EmbyItems.h"
#include "EmbyService.h"
#include "ServiceBroker.h"
#include "URL.h"

#include <optional>
#include <string>

using namespace KODI::EMBY;

CEmbyFile::CEmbyFile() : COverrideFile(false)
{
}

std::string CEmbyFile::TranslatePath(const CURL& url)
{
  std::string serverId;
  std::string apiPath;
  if (!ParseSubtitlePath(url.Get(), serverId, apiPath))
    return "";

  const std::optional<CEmbyClient> client{CServiceBroker::GetEmbyService().GetClient(serverId)};
  return client ? client->GetUrlWithToken(apiPath, {}) : "";
}
