/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "guilib/GUIDialog.h"

#include <memory>
#include <string>

namespace KODI::TEXTINPUT
{
class CPhoneInput;
}

namespace KODI::EMBY
{

/*!
 * \brief The page for signing in on a server: its address, the user name and the password.
 *
 * Opened with the id of a server the user is to sign in on again, it only lacks the password.
 *
 * A skin gives it the edit controls 2 (address), 3 (user name) and 4 (password) and the button 5.
 * Window property "error" says what went wrong: "address" or "user" was left out, the server is
 * "unreachable", or the sign-in was "denied". Property "qrcode" is the picture of the code to scan
 * for filling everything in on a phone.
 */
class CGUIDialogEmbyLogin : public CGUIDialog
{
public:
  CGUIDialogEmbyLogin();
  ~CGUIDialogEmbyLogin() override;

  bool OnAction(const CAction& action) override;
  bool OnMessage(CGUIMessage& message) override;

private:
  std::string GetText(int field);
  void SetText(int field, const std::string& text);

  void FillIn(const std::string& serverId);
  void OpenToPhone();
  void AskFor(int field);
  void GoOnFrom(int field);
  void SignIn();
  void Complain(const std::string& error, int field);

  int m_typedIn{0}; //!< the field that is being filled in with a real keyboard
  std::unique_ptr<TEXTINPUT::CPhoneInput> m_phoneInput;
};

} // namespace KODI::EMBY
