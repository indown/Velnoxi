/*
 *  Copyright (C) 2012-2022 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "platform/android/activity/JNIXBMCSpeechRecognitionListener.h"

#include <memory>

namespace speech
{
class ISpeechRecognitionListener;
}

class CJNISpeechRecognizer;
class ISpeechRecognitionCallback;

class CSpeechRecognitionListenerAndroid : public jni::CJNIXBMCSpeechRecognitionListener
{
public:
  CSpeechRecognitionListenerAndroid(
      const std::shared_ptr<speech::ISpeechRecognitionListener>& listener,
      ISpeechRecognitionCallback& callback);
  ~CSpeechRecognitionListenerAndroid() override;

  void onReadyForSpeech(CJNIBundle bundle) override;
  void onError(int error) override;
  void onResults(CJNIBundle bundle) override;

  //! \brief Let go of the recognizer, too, once the listener has done its work
  void SetRecognizer(const CJNISpeechRecognizer& recognizer);

private:
  CSpeechRecognitionListenerAndroid() = delete;

  std::shared_ptr<speech::ISpeechRecognitionListener> m_listener;
  ISpeechRecognitionCallback& m_callback;
  jni::jhobject m_recognizer;
};
