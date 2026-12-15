/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyVoiceSearch.h"

#include "EmbyService.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "dialogs/GUIDialogKaiToast.h"
#include "messaging/ApplicationMessenger.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "speech/ISpeechRecognition.h"
#include "speech/ISpeechRecognitionListener.h"
#include "speech/SpeechRecognitionErrors.h"
#include "utils/StringUtils.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>
#if defined(TARGET_ANDROID)
#include "platform/android/activity/XBMCApp.h"

#include <androidjni/SpeechRecognizer.h>
#endif

using namespace KODI::EMBY;

namespace
{
constexpr int LABEL_SEARCH{137};
constexpr int LABEL_NOT_AVAILABLE{39178};
constexpr int LABEL_NO_MATCH{39180};
constexpr int LABEL_FAILED{39181};
constexpr int LABEL_NOT_PERMITTED{39185};

void SetListening(bool listening)
{
  CServiceBroker::GetEmbyService().Publish("emby.listening", listening ? "true" : "");
}

class CListener : public speech::ISpeechRecognitionListener
{
public:
  void OnReadyForSpeech() override { SetListening(true); }

  void OnError(int error) override
  {
    SetListening(false);
    if (error == speech::RecognitionError::SPEECH_TIMEOUT)
      return;

    int label{LABEL_FAILED};
    if (error == speech::RecognitionError::SERVICE_NOT_AVAILABLE)
      label = LABEL_NOT_AVAILABLE;
    else if (error == speech::RecognitionError::NO_MATCH)
      label = LABEL_NO_MATCH;
    else if (error == speech::RecognitionError::INSUFFICIENT_PERMISSIONS)
      label = LABEL_NOT_PERMITTED;

    const CLocalizeStrings& strings{CServiceBroker::GetResourcesComponent().GetLocalizeStrings()};
    CGUIDialogKaiToast::QueueNotification(CGUIDialogKaiToast::Error, strings.Get(LABEL_SEARCH),
                                          strings.Get(label));
  }

  void OnResults(const std::vector<std::string>& results) override
  {
    SetListening(false);

    const std::optional<Server> server{CServiceBroker::GetEmbyService().GetActiveServer()};
    if (results.empty() || !server)
      return;
    const std::string path{"emby://" + server->id + "/search/" + CURL::Encode(results.front())};
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_EXECUTE_BUILT_IN, -1, -1, nullptr,
                                               "Emby.Open(" + StringUtils::Paramify(path) + ")");
  }
};
} // namespace

bool KODI::EMBY::IsVoiceSearchAvailable()
{
#if defined(TARGET_ANDROID)
  return CJNISpeechRecognizer::isRecognitionAvailable(CXBMCApp::Get());
#else
  return false;
#endif
}

void KODI::EMBY::StartVoiceSearch()
{
  if (!CServiceBroker::GetEmbyService().GetActiveServer())
    return;

  const auto listener{std::make_shared<CListener>()};
  if (const auto recognition{CServiceBroker::GetSpeechRecognition()})
    recognition->StartSpeechRecognition(listener);
  else
    listener->OnError(speech::RecognitionError::SERVICE_NOT_AVAILABLE);
}
