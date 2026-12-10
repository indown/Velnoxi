/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <string>
#include <utility>
#include <vector>

class CVariant;

namespace KODI::EMBY
{

class ITransport;

//! \brief A server and the user signed in on it.
struct Server
{
  std::string id;
  std::string name;
  std::string address; //!< without a trailing slash, e.g. http://192.168.1.10:8096
  std::string userId;
  std::string userName;
  std::string accessToken;
};

//! \brief How this installation introduces itself to a server.
struct Device
{
  std::string id;
  std::string name;
};

using Params = std::vector<std::pair<std::string, std::string>>;

inline constexpr int HTTP_OK = 200;
inline constexpr int HTTP_NO_CONTENT = 204;

/*!
 * \brief The REST API of one server, used on behalf of the user signed in on it.
 *
 * Calls block until the server has answered. They return the HTTP status, 0 if there was no
 * answer at all.
 */
class CEmbyClient
{
public:
  CEmbyClient(Server server, Device device, ITransport& transport);

  /*!
   * \brief Sign in with a user name and password.
   * \param address what the user typed; a missing scheme is taken to be http
   * \param[out] server the server and its signed-in user, on success
   */
  static int SignIn(ITransport& transport,
                    const Device& device,
                    const std::string& address,
                    const std::string& userName,
                    const std::string& password,
                    Server& server);

  const Server& GetServer() const { return m_server; }

  int Get(const std::string& path, const Params& params, CVariant& result) const;
  int Post(const std::string& path, const Params& params, const CVariant& body) const;
  int Post(const std::string& path,
           const Params& params,
           const CVariant& body,
           CVariant& result) const;

  //! \brief The address of something the server offers without signing in, such as an image.
  std::string GetUrl(const std::string& path, const Params& params = {}) const;

  //! \brief The address of something only the signed-in user may fetch, such as a video.
  std::string GetUrlWithToken(const std::string& path, Params params) const;

private:
  int Send(const std::string& path,
           const Params& params,
           const CVariant* body,
           CVariant& result) const;

  Server m_server;
  Device m_device;
  ITransport& m_transport;
};

} // namespace KODI::EMBY
