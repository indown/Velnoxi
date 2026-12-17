/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIDialogTextInput.h"

#include "ServiceBroker.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIEditControl.h"
#include "guilib/GUIMacros.h"
#include "guilib/GUIMessage.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"

#if defined(TARGET_ANDROID)
#include "settings/Settings.h"
#include "settings/SettingsComponent.h"

#include "platform/android/activity/JNISystemKeyboard.h"
#endif

using namespace KODI::TEXTINPUT;

namespace
{
#if defined(TARGET_ANDROID)
constexpr int CONTROL_EDIT{312};
#endif
} // namespace

CGUIDialogTextInput::CGUIDialogTextInput() = default;

CGUIDialogTextInput::~CGUIDialogTextInput() = default;

void CGUIDialogTextInput::Expect(TextKind kind)
{
  if (auto* dialog = CServiceBroker::GetGUI()->GetWindowManager().GetWindow<CGUIDialogTextInput>(
          WINDOW_DIALOG_KEYBOARD))
    dialog->m_kind = kind;
}

void CGUIDialogTextInput::OnInitWindow()
{
#if defined(TARGET_ANDROID)
  const bool useSystemKeyboard{!CServiceBroker::GetSettingsComponent()->GetSettings()->GetBool(
      CSettings::SETTING_INPUT_USEBUILTINKEYBOARD)};
  SetProperty("systemkeyboard", useSystemKeyboard ? "true" : "");
#endif

  CGUIDialogKeyboardGeneric::OnInitWindow();

#if defined(TARGET_ANDROID)
  if (useSystemKeyboard)
  {
    SET_CONTROL_FOCUS(CONTROL_EDIT, 0);
    m_systemKeyboard = std::make_unique<jni::CJNISystemKeyboard>(
        GetText(), IsInputHidden() ? TextKind::PASSWORD : m_kind);
  }
#endif
}

void CGUIDialogTextInput::OnDeinitWindow(int nextWindowID)
{
#if defined(TARGET_ANDROID)
  m_systemKeyboard.reset();
#endif
  m_kind = TextKind::PLAIN;
  CGUIDialogKeyboardGeneric::OnDeinitWindow(nextWindowID);
}

bool CGUIDialogTextInput::OnMessage(CGUIMessage& message)
{
#if defined(TARGET_ANDROID)
  if (m_systemKeyboard && message.GetMessage() == GUI_MSG_CLICKED &&
      message.GetSenderId() == jni::CJNISystemKeyboard::SENDER_GONE)
  {
    UseOwnKeys();
    return true;
  }

  if (m_systemKeyboard && message.GetMessage() == GUI_MSG_SET_TEXT)
  {
    const int64_t cursor{message.GetParam2()};
    if (cursor > 0)
    {
      const bool handled{CGUIDialogKeyboardGeneric::OnMessage(message)};
      if (auto* edit = dynamic_cast<CGUIEditControl*>(GetControl(CONTROL_EDIT)))
        edit->SetCursorPosition(static_cast<unsigned int>(cursor - 1));
      return handled;
    }
    // from elsewhere, like an application on a phone
    m_systemKeyboard->SetText(message.GetLabel());
  }
#endif

  return CGUIDialogKeyboardGeneric::OnMessage(message);
}

#if defined(TARGET_ANDROID)
void CGUIDialogTextInput::UseOwnKeys()
{
  m_systemKeyboard.reset();
  SetProperty("systemkeyboard", "");
  SET_CONTROL_FOCUS(m_defaultControl, 0);
}
#endif
