/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace KODI::EMBY
{

struct HttpRequest
{
  std::string url;
  std::vector<std::pair<std::string, std::string>> headers;
  bool post{false};
  std::string body;
};

class ITransport
{
public:
  virtual ~ITransport() = default;

  /*!
   * \brief Send a request and wait for the answer.
   * \param[out] response the body of the answer
   * \return the HTTP status, 0 if the server gave no answer
   */
  virtual int Send(const HttpRequest& request, std::string& response) = 0;
};

class CCurlTransport : public ITransport
{
public:
  int Send(const HttpRequest& request, std::string& response) override;
};

//! \brief Passes requests on to another transport and tells an observer how each of them went.
class CObservedTransport : public ITransport
{
public:
  using Observer = std::function<void(const std::string& url, int status)>;

  CObservedTransport(ITransport& transport, Observer observer);

  int Send(const HttpRequest& request, std::string& response) override;

private:
  ITransport& m_transport;
  Observer m_observer;
};

} // namespace KODI::EMBY
