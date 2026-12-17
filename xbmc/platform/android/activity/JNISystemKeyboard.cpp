/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "JNISystemKeyboard.h"

#include "CompileInfo.h"
#include "ServiceBroker.h"
#include "guilib/GUIMessage.h"
#include "guilib/WindowIDs.h"
#include "messaging/ApplicationMessenger.h"

#include <atomic>
#include <string>
#include <vector>

#include <androidjni/Context.h>
#include <androidjni/jutils-details.hpp>

using namespace KODI::TEXTINPUT;
using namespace jni;

namespace
{
constexpr int SENDER_DONE{300};
constexpr int SENDER_CANCEL{301};

const std::string CLASS_NAME{std::string(CCompileInfo::GetClass()) + "/SystemKeyboard"};

// Which keyboard is on screen: what still comes from one that was closed is of no interest
std::atomic<int> session{0};

// Not as strings of JNI, which cannot hold every character there is
jhbyteArray ToBytes(const std::string& text)
{
  return jcast<jhbyteArray>(std::vector<char>(text.begin(), text.end()));
}

void Send(int from, const CGUIMessage& message)
{
  if (from == session)
    CServiceBroker::GetAppMessenger()->SendGUIMessage(message, WINDOW_DIALOG_KEYBOARD);
}

void Click(int from, int sender)
{
  Send(from, CGUIMessage(GUI_MSG_CLICKED, sender, WINDOW_DIALOG_KEYBOARD));
}

// What the Java side calls, on the main thread of Android

void OnText(JNIEnv*, jclass, jint from, jbyteArray text, jint cursor)
{
  const std::vector<char> bytes{jcast<std::vector<char>>(text)};
  CGUIMessage message(GUI_MSG_SET_TEXT, WINDOW_DIALOG_KEYBOARD, 0, 0, cursor + 1);
  message.SetLabel(std::string(bytes.begin(), bytes.end()));
  Send(from, message);
}

void OnDone(JNIEnv*, jclass, jint from)
{
  Click(from, SENDER_DONE);
}

void OnCancel(JNIEnv*, jclass, jint from)
{
  Click(from, SENDER_CANCEL);
}

void OnGone(JNIEnv*, jclass, jint from)
{
  Click(from, CJNISystemKeyboard::SENDER_GONE);
}
} // namespace

CJNISystemKeyboard::CJNISystemKeyboard(const std::string& text, TextKind kind)
  : CJNIBase(CLASS_NAME)
{
  m_object =
      new_object(CJNIContext::getClassLoader().loadClass(ToDotClassName(CLASS_NAME)), "<init>",
                 "(I[BI)V", static_cast<jint>(++session), ToBytes(text), static_cast<jint>(kind));
  m_object.setGlobal();
}

CJNISystemKeyboard::~CJNISystemKeyboard()
{
  ++session;
  call_method<void>(m_object, "close", "()V");
}

void CJNISystemKeyboard::SetText(const std::string& text)
{
  call_method<void>(m_object, "setText", "([B)V", ToBytes(text));
}

void CJNISystemKeyboard::RegisterNatives(JNIEnv* env)
{
  if (jclass cls = env->FindClass(CLASS_NAME.c_str()))
  {
    const JNINativeMethod methods[] = {
        {"_onText", "(I[BI)V", reinterpret_cast<void*>(&OnText)},
        {"_onDone", "(I)V", reinterpret_cast<void*>(&OnDone)},
        {"_onCancel", "(I)V", reinterpret_cast<void*>(&OnCancel)},
        {"_onGone", "(I)V", reinterpret_cast<void*>(&OnGone)},
    };
    env->RegisterNatives(cls, methods, std::size(methods));
  }
}
