/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "GUIUserMessages.h"
#include "TextKind.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace KODI::TEXTINPUT
{

//! \brief What the user entered on a phone, one string parameter for each field
constexpr int GUI_MSG_PHONE_INPUT{GUI_MSG_USER + 500};

struct PhoneField
{
  std::string label; //!< empty if the heading says it all
  TextKind kind{TextKind::PLAIN};
  std::string value; //!< what is in it to begin with
};

/*!
 * \brief A page on which the user can type with a phone, for as long as this object exists.
 *
 * This device serves it in the local network, on a free port and at an address that is made up anew
 * each time. Nothing but a QR code tells that address.
 */
class CPhoneInput
{
public:
  //! \brief Called for every form that is sent, on a thread of the server
  using Receiver = std::function<void(const std::vector<std::string>& values)>;

  CPhoneInput(const std::string& heading, std::vector<PhoneField> fields, Receiver receiver);
  ~CPhoneInput();

  //! \brief A receiver that hands the values to a window, as GUI_MSG_PHONE_INPUT
  static Receiver ToWindow(int window);

  //! \brief The picture of the QR code, empty if the page could not be served
  const std::string& GetQRCode() const { return m_qrCode; }

private:
  class CServer;

  std::shared_ptr<CServer> m_server;
  std::string m_qrCode;
};

} // namespace KODI::TEXTINPUT
