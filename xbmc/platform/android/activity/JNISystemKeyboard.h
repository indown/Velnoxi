/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "textinput/GUIDialogTextInput.h"

#include <string>

#include <androidjni/JNIBase.h>

namespace jni
{

/*!
 * \brief The keyboard of the system, on screen for as long as this object exists.
 *
 * What the user does there comes to the window for typing a text as messages: GUI_MSG_SET_TEXT for
 * every change, whose second parameter is the position of the cursor counted from 1, and
 * GUI_MSG_CLICKED from the key "done" or "cancel", or from SENDER_GONE when there is no keyboard of
 * the system to type on.
 */
class CJNISystemKeyboard : public CJNIBase
{
public:
  static constexpr int SENDER_GONE{500};

  CJNISystemKeyboard(const std::string& text, KODI::TEXTINPUT::TextKind kind);
  ~CJNISystemKeyboard() override;

  void SetText(const std::string& text);

  static void RegisterNatives(JNIEnv* env);
};

} // namespace jni
