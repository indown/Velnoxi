/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyClient.h"

#include "CompileInfo.h"
#include "EmbyTransport.h"
#include "URL.h"
#include "utils/JSONVariantParser.h"
#include "utils/JSONVariantWriter.h"
#include "utils/StringUtils.h"
#include "utils/SystemInfo.h"
#include "utils/Variant.h"
#include "utils/log.h"

#include <utility>

using namespace KODI::EMBY;

namespace
{
std::string NormalizeAddress(std::string address)
{
  StringUtils::Trim(address);
  if (address.find("://") == std::string::npos)
    address.insert(0, "http://");
  while (address.ends_with('/'))
    address.pop_back();
  return address;
}

// The server URL-decodes each value, so a device name may hold quotes, commas or non-ASCII text
std::string GetAuthorization(const Device& device)
{
  return StringUtils::Format(R"(Emby Client="{}", Device="{}", DeviceId="{}", Version="{}")",
                             CURL::Encode(CCompileInfo::GetAppName()), CURL::Encode(device.name),
                             CURL::Encode(device.id), CURL::Encode(CSysInfo::GetVersionShort()));
}
} // namespace

CEmbyClient::CEmbyClient(Server server, Device device, ITransport& transport)
  : m_server(std::move(server)),
    m_device(std::move(device)),
    m_transport(transport)
{
}

int CEmbyClient::SignIn(ITransport& transport,
                        const Device& device,
                        const std::string& address,
                        const std::string& userName,
                        const std::string& password,
                        Server& server)
{
  Server candidate;
  candidate.address = NormalizeAddress(address);
  const CEmbyClient client{candidate, device, transport};

  CVariant info;
  if (const int status{client.Get("/System/Info/Public", {}, info)}; status != HTTP_OK)
    return status;

  CVariant credentials{CVariant::VariantTypeObject};
  credentials["Username"] = userName;
  credentials["Pw"] = password;
  CVariant session;
  if (const int status{client.Post("/Users/AuthenticateByName", {}, credentials, session)};
      status != HTTP_OK)
    return status;

  candidate.id = info["Id"].asString();
  candidate.name = info["ServerName"].asString();
  candidate.userId = session["User"]["Id"].asString();
  candidate.userName = session["User"]["Name"].asString();
  candidate.accessToken = session["AccessToken"].asString();
  if (candidate.id.empty() || candidate.userId.empty() || candidate.accessToken.empty())
  {
    CLog::Log(LOGERROR, "Emby: {} did not answer like an Emby server", candidate.address);
    return 0;
  }

  server = std::move(candidate);
  return HTTP_OK;
}

int CEmbyClient::Get(const std::string& path, const Params& params, CVariant& result) const
{
  return Send(path, params, nullptr, result);
}

int CEmbyClient::Post(const std::string& path, const Params& params, const CVariant& body) const
{
  CVariant result;
  return Send(path, params, &body, result);
}

int CEmbyClient::Post(const std::string& path,
                      const Params& params,
                      const CVariant& body,
                      CVariant& result) const
{
  return Send(path, params, &body, result);
}

std::string CEmbyClient::GetUrl(const std::string& path, const Params& params /* = {} */) const
{
  std::string url{m_server.address + "/emby" + path};
  char separator{'?'};
  for (const auto& [name, value] : params)
  {
    url += separator + CURL::Encode(name) + '=' + CURL::Encode(value);
    separator = '&';
  }
  return url;
}

std::string CEmbyClient::GetUrlWithToken(const std::string& path, Params params) const
{
  params.emplace_back("api_key", m_server.accessToken);
  return GetUrl(path, params);
}

int CEmbyClient::Send(const std::string& path,
                      const Params& params,
                      const CVariant* body,
                      CVariant& result) const
{
  HttpRequest request;
  request.url = GetUrl(path, params);
  request.headers = {{"Accept", "application/json"},
                     {"X-Emby-Authorization", GetAuthorization(m_device)}};
  if (!m_server.accessToken.empty())
    request.headers.emplace_back("X-Emby-Token", m_server.accessToken);
  if (body)
  {
    request.post = true;
    if (!body->isNull())
    {
      CJSONVariantWriter::Write(*body, request.body, true);
      request.headers.emplace_back("Content-Type", "application/json");
    }
  }

  std::string response;
  const int status{m_transport.Send(request, response)};

  result.clear();
  if (status != HTTP_OK && status != HTTP_NO_CONTENT)
  {
    CLog::Log(LOGERROR, "Emby: {} {} failed with status {}", request.post ? "POST" : "GET", path,
              status);
    return status;
  }

  if (!response.empty() && !CJSONVariantParser::Parse(response, result))
  {
    CLog::Log(LOGERROR, "Emby: {} {} did not answer with JSON", request.post ? "POST" : "GET",
              path);
    return 0;
  }
  return status;
}
