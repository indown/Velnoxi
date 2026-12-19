/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "emby/EmbyClient.h"
#include "emby/EmbyTransport.h"
#include "filesystem/File.h"
#include "test/TestUtils.h"

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace KODI::EMBY::TEST
{

inline const Server SERVER{.id = "feedfacefeedfacefeedfacefeedface",
                           .name = "Test Server",
                           .address = "http://emby.test:8096",
                           .userId = "0123456789abcdef0123456789abcdef",
                           .userName = "tester",
                           .accessToken = "test-token"};
inline const Device DEVICE{.id = "device-1", .name = R"(Living Room "TV", 客厅)"};

//! \brief What the server answered when the recording of that name was made.
inline std::string LoadRecording(const std::string& name)
{
  std::vector<uint8_t> content;
  XFILE::CFile().LoadFile(XBMC_REF_FILE_PATH("xbmc/emby/test/data/" + name), content);
  return {content.begin(), content.end()};
}

//! \brief Stands in for a server: answers each API path with what was prepared for it.
class CTransport : public ITransport
{
public:
  void Answer(const std::string& path, int status, std::string body)
  {
    m_answers[path] = {status, std::move(body)};
  }

  //! \brief Answer the next request for a path with this, before what else is prepared for it.
  void AnswerOnce(const std::string& path, int status, std::string body)
  {
    m_once[path].emplace_back(status, std::move(body));
  }

  int Send(const HttpRequest& request, std::string& response) override
  {
    m_requests.emplace_back(request);

    // http://host/emby<path>?<parameters>
    const size_t start{request.url.find("/emby/") + 5};
    const std::string path{request.url.substr(start, request.url.find('?') - start)};
    if (const auto once{m_once.find(path)}; once != m_once.end() && !once->second.empty())
    {
      const int status{once->second.front().first};
      response = std::move(once->second.front().second);
      once->second.pop_front();
      return status;
    }
    const auto answer{m_answers.find(path)};
    if (answer == m_answers.end())
      return 404;
    response = answer->second.second;
    return answer->second.first;
  }

  //! \brief The value a request header has, empty if the request does not have it.
  static std::string GetHeader(const HttpRequest& request, const std::string& name)
  {
    for (const auto& [header, value] : request.headers)
    {
      if (header == name)
        return value;
    }
    return "";
  }

  std::vector<HttpRequest> m_requests;

private:
  std::map<std::string, std::pair<int, std::string>> m_answers;
  std::map<std::string, std::deque<std::pair<int, std::string>>> m_once;
};

} // namespace KODI::EMBY::TEST
