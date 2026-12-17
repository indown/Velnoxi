/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "TextKind.h"
#include "dialogs/GUIDialogKeyboardGeneric.h"

#include <memory>
#include <string>

namespace jni
{
class CJNISystemKeyboard;
}

namespace KODI::TEXTINPUT
{

class CPhoneInput;

/*!
 * \brief The window for typing a text, on its own keys, on the keyboard of the system or on a phone.
 *
 * On Android the keyboard of the system is used, unless the user prefers the keys of this window.
 * The window then only shows the heading and the text, and its property "systemkeyboard" is "true"
 * for the skin to leave the keys out. They take over, with the text there is, when the keyboard of
 * the system does not come up, goes away or takes no remote.
 *
 * Property "qrcode" is the picture of the code to scan for typing on a phone. A text that is sent
 * from there finishes the input.
 */
class CGUIDialogTextInput : public CGUIDialogKeyboardGeneric
{
public:
  CGUIDialogTextInput();
  ~CGUIDialogTextInput() override;

  bool ShowAndGetInput(char_callback_t callback,
                       const std::string& initialString,
                       std::string& typedString,
                       const std::string& heading,
                       bool hiddenInput) override;
  bool OnMessage(CGUIMessage& message) override;

  //! \brief Say what the next text asked for is, if it is neither a plain one nor a password.
  static void Expect(TextKind kind);

protected:
  void OnInitWindow() override;
  void OnDeinitWindow(int nextWindowID) override;

private:
  TextKind m_kind{TextKind::PLAIN};
  std::string m_heading;
  std::unique_ptr<CPhoneInput> m_phoneInput;

#if defined(TARGET_ANDROID)
  void UseOwnKeys();

  std::unique_ptr<jni::CJNISystemKeyboard> m_systemKeyboard;
#endif
};

} // namespace KODI::TEXTINPUT
