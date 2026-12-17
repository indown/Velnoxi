/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "dialogs/GUIDialogKeyboardGeneric.h"

#include <memory>
#include <string>

namespace jni
{
class CJNISystemKeyboard;
}

namespace KODI::TEXTINPUT
{

//! \brief What a text is for, which decides the keys the keyboard of the system shows
enum class TextKind
{
  PLAIN,
  SEARCH,
  ADDRESS,
  PASSWORD,
};

/*!
 * \brief The window for typing a text, on its own keys or on the keyboard of the system.
 *
 * On Android the keyboard of the system is used, unless the user prefers the keys of this window.
 * The window then only shows the heading and the text, and its property "systemkeyboard" is "true"
 * for the skin to leave the keys out. They take over, with the text there is, when the keyboard of
 * the system does not come up, goes away or takes no remote.
 */
class CGUIDialogTextInput : public CGUIDialogKeyboardGeneric
{
public:
  CGUIDialogTextInput();
  ~CGUIDialogTextInput() override;

  bool OnMessage(CGUIMessage& message) override;

  //! \brief Say what the next text asked for is, if it is neither a plain one nor a password.
  static void Expect(TextKind kind);

protected:
  void OnInitWindow() override;
  void OnDeinitWindow(int nextWindowID) override;

private:
  TextKind m_kind{TextKind::PLAIN};

#if defined(TARGET_ANDROID)
  void UseOwnKeys();

  std::unique_ptr<jni::CJNISystemKeyboard> m_systemKeyboard;
#endif
};

} // namespace KODI::TEXTINPUT
