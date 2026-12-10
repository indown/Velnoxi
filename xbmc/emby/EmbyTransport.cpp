/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyTransport.h"

#include "URL.h"
#include "filesystem/CurlFile.h"
#include "utils/HttpHeader.h"
#include "utils/StringUtils.h"

#include <cstdlib>
#include <utility>

using namespace KODI::EMBY;

namespace
{
// A server that is there accepts the connection quickly; waiting longer only delays the bad news
constexpr int CONNECT_TIMEOUT_SECONDS{10};
} // namespace

int CCurlTransport::Send(const HttpRequest& request, std::string& response)
{
  XFILE::CCurlFile curl;
  curl.SetTimeout(CONNECT_TIMEOUT_SECONDS);
  for (const auto& [name, value] : request.headers)
    curl.SetRequestHeader(name, value);

  // an error answer is still an answer: the caller tells them apart by status
  CURL url{request.url};
  url.SetProtocolOption("failonerror", "false");

  const bool answered{request.post ? curl.Post(url.Get(), request.body, response)
                                   : curl.Get(url.Get(), response)};
  if (!answered)
    return 0;

  // "HTTP/1.1 200 OK"
  const std::vector<std::string> protoLine{
      StringUtils::Split(curl.GetHttpHeader().GetProtoLine(), ' ')};
  return protoLine.size() < 2 ? 0 : std::atoi(protoLine[1].c_str());
}

CObservedTransport::CObservedTransport(ITransport& transport, Observer observer)
  : m_transport(transport),
    m_observer(std::move(observer))
{
}

int CObservedTransport::Send(const HttpRequest& request, std::string& response)
{
  const int status{m_transport.Send(request, response)};
  m_observer(request.url, status);
  return status;
}
