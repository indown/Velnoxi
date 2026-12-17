/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIDialogEmbyLogin.h"

#include "EmbyService.h"
#include "ServiceBroker.h"
#include "dialogs/GUIDialogBusy.h"
#include "dialogs/GUIDialogKaiToast.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIKeyboardFactory.h"
#include "guilib/GUIMessage.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "input/actions/Action.h"
#include "input/actions/ActionIDs.h"
#include "input/keyboard/XBMC_vkeys.h"
#include "input/keymaps/keyboard/KeyIDs.h"
#include "messaging/ApplicationMessenger.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "textinput/GUIDialogTextInput.h"
#include "textinput/PhoneInput.h"
#include "threads/IRunnable.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"

#include <utility>

using namespace KODI::EMBY;

namespace
{
constexpr int CONTROL_ADDRESS{2};
constexpr int CONTROL_USER{3};
constexpr int CONTROL_PASSWORD{4};
constexpr int CONTROL_SIGN_IN{5};

constexpr int LABEL_SERVER_ADDRESS{1009};
constexpr int LABEL_USERNAME{20142};
constexpr int LABEL_PASSWORD{733};
constexpr int LABEL_LOGGED_IN_AS{35295};
constexpr int LABEL_SIGN_IN{38907};

constexpr int HTTP_UNAUTHORIZED{401};

// whether people have a keyboard at hand, or the remote of a TV
#if defined(TARGET_ANDROID)
constexpr bool HAS_KEYBOARD{false};
#else
constexpr bool HAS_KEYBOARD{true};
#endif

bool IsField(int control)
{
  return control >= CONTROL_ADDRESS && control <= CONTROL_PASSWORD;
}

class CSignIn : public IRunnable
{
public:
  CSignIn(std::string address, std::string userName, std::string password)
    : m_address(std::move(address)),
      m_userName(std::move(userName)),
      m_password(std::move(password))
  {
  }

  void Run() override
  {
    m_status = CServiceBroker::GetEmbyService().SignIn(m_address, m_userName, m_password, m_server);
  }

  int m_status{0};
  Server m_server;

private:
  const std::string m_address;
  const std::string m_userName;
  const std::string m_password;
};
} // namespace

CGUIDialogEmbyLogin::CGUIDialogEmbyLogin()
  : CGUIDialog(WINDOW_DIALOG_EMBY_LOGIN, "DialogEmbyLogin.xml")
{
  m_loadType = KEEP_IN_MEMORY;
}

CGUIDialogEmbyLogin::~CGUIDialogEmbyLogin() = default;

bool CGUIDialogEmbyLogin::OnAction(const CAction& action)
{
  const bool isClick{action.GetID() == ACTION_MOUSE_LEFT_CLICK};
  // the focus would follow the pointer, and with it what is being typed
  if (action.IsMouse() && !isClick && action.GetID() != ACTION_MOUSE_RIGHT_CLICK)
    return true;

  if (isClick)
  {
    // gives the focus to what is below the pointer, and takes it away if that is nothing
    const int previous{GetFocusedControlID()};
    CGUIDialog::OnAction(CAction(ACTION_MOUSE_MOVE, 0, action.GetAmount(0), action.GetAmount(1),
                                 action.GetAmount(2), action.GetAmount(3)));
    if (GetFocusedControlID() == 0)
    {
      SET_CONTROL_FOCUS(previous, 0);
      return true;
    }
  }

  const int control{GetFocusedControlID()};
  if (!IsField(control))
    return CGUIDialog::OnAction(action);

  if (isClick)
  {
    if (!HAS_KEYBOARD)
      AskFor(control);
    return true;
  }

  switch (action.GetID())
  {
    case ACTION_SELECT_ITEM:
    case ACTION_ENTER:
      if (m_typedIn != control)
        AskFor(control);
      else if (control == CONTROL_PASSWORD)
        SignIn();
      else
        GoOnFrom(control);
      return true;

    case KEY_VKEY | XBMCVK_TAB:
      SET_CONTROL_FOCUS(control + 1, 0);
      return true;

    case KEY_VKEY | XBMCVK_BACK:
      // Android has the same key for the Back of a remote
      if (!HAS_KEYBOARD && (m_typedIn != control || GetText(control).empty()))
        return CGUIDialog::OnAction(CAction(ACTION_NAV_BACK));
      [[fallthrough]];

    case KEY_UNICODE:
    case KEY_VKEY | XBMCVK_DELETE:
    case ACTION_PASTE:
      // a password is typed from the start, as what is there already cannot be seen
      if (control == CONTROL_PASSWORD && m_typedIn != control)
        SetText(control, "");
      m_typedIn = control;
      break;

    default:
      break;
  }
  return CGUIDialog::OnAction(action);
}

bool CGUIDialogEmbyLogin::OnMessage(CGUIMessage& message)
{
  switch (message.GetMessage())
  {
    case GUI_MSG_WINDOW_INIT:
    {
      const bool handled{CGUIDialog::OnMessage(message)};
      FillIn(message.GetStringParam());
      OpenToPhone();
      return handled;
    }

    case GUI_MSG_WINDOW_DEINIT:
      m_phoneInput.reset();
      SetText(CONTROL_PASSWORD, "");
      m_typedIn = 0;
      break;

    case GUI_MSG_SETFOCUS:
      if (message.GetControlId() != m_typedIn)
        m_typedIn = 0;
      break;

    case GUI_MSG_CLICKED:
      if (message.GetSenderId() == CONTROL_SIGN_IN)
      {
        SignIn();
        return true;
      }
      break;

    case GUI_MSG_SET_TEXT:
      // from an application on a phone, which also says when the text is complete
      if (IsField(message.GetControlId()) && message.GetParam1())
      {
        const bool handled{CGUIDialog::OnMessage(message)};
        GoOnFrom(message.GetControlId());
        return handled;
      }
      break;

    case TEXTINPUT::GUI_MSG_PHONE_INPUT:
      if (m_phoneInput)
      {
        // the user may have begun to fill in a field here
        CGUIWindow* keyboard{
            CServiceBroker::GetGUI()->GetWindowManager().GetWindow(WINDOW_DIALOG_KEYBOARD)};
        if (keyboard && keyboard->IsDialogRunning())
          keyboard->Close(true);
        for (int i = 0; i < static_cast<int>(message.GetNumStringParams()); ++i)
          SetText(CONTROL_ADDRESS + i, message.GetStringParam(i));
        m_typedIn = 0;
        SignIn();
      }
      return true;

    default:
      break;
  }
  return CGUIDialog::OnMessage(message);
}

std::string CGUIDialogEmbyLogin::GetText(int field)
{
  CGUIMessage message{GUI_MSG_ITEM_SELECTED, GetID(), field};
  OnMessage(message);
  return message.GetLabel();
}

void CGUIDialogEmbyLogin::SetText(int field, const std::string& text)
{
  SET_CONTROL_LABEL2(field, text);
}

void CGUIDialogEmbyLogin::FillIn(const std::string& serverId)
{
  SetProperty("error", "");
  for (const Server& server : CServiceBroker::GetEmbyService().GetServers())
  {
    if (server.id == serverId)
    {
      SetText(CONTROL_ADDRESS, server.address);
      SetText(CONTROL_USER, server.userName);
      SET_CONTROL_FOCUS(CONTROL_PASSWORD, 0);
    }
  }
}

void CGUIDialogEmbyLogin::OpenToPhone()
{
  using enum TEXTINPUT::TextKind;
  const CLocalizeStrings& strings{CServiceBroker::GetResourcesComponent().GetLocalizeStrings()};
  m_phoneInput = std::make_unique<TEXTINPUT::CPhoneInput>(
      strings.Get(LABEL_SIGN_IN),
      std::vector<TEXTINPUT::PhoneField>{
          {strings.Get(LABEL_SERVER_ADDRESS), ADDRESS, GetText(CONTROL_ADDRESS)},
          {strings.Get(LABEL_USERNAME), USERNAME, GetText(CONTROL_USER)},
          {strings.Get(LABEL_PASSWORD), PASSWORD, ""}},
      TEXTINPUT::CPhoneInput::ToWindow(GetID()));
  SetProperty("qrcode", m_phoneInput->GetQRCode());
}

void CGUIDialogEmbyLogin::AskFor(int field)
{
  const bool isPassword{field == CONTROL_PASSWORD};
  const int heading{isPassword              ? LABEL_PASSWORD
                    : field == CONTROL_USER ? LABEL_USERNAME
                                            : LABEL_SERVER_ADDRESS};
  std::string text{isPassword ? "" : GetText(field)};
  if (field == CONTROL_ADDRESS)
    TEXTINPUT::CGUIDialogTextInput::Expect(TEXTINPUT::TextKind::ADDRESS);
  if (CGUIKeyboardFactory::ShowAndGetInput(text, CVariant{heading}, isPassword, isPassword))
  {
    if (!text.empty())
      SetText(field, text);
    GoOnFrom(field);
  }
}

void CGUIDialogEmbyLogin::GoOnFrom(int field)
{
  SetProperty("error", "");

  int next{field + 1};
  while (IsField(next) && !GetText(next).empty())
    next++;
  SET_CONTROL_FOCUS(next, 0);
}

void CGUIDialogEmbyLogin::SignIn()
{
  const std::string address{GetText(CONTROL_ADDRESS)};
  const std::string userName{GetText(CONTROL_USER)};
  if (address.empty())
    return Complain("address", CONTROL_ADDRESS);
  if (userName.empty())
    return Complain("user", CONTROL_USER);
  SetProperty("error", "");

  // the server may take its time to answer, which must not freeze the screen
  CSignIn signIn{address, userName, GetText(CONTROL_PASSWORD)};
  CGUIDialogBusy::Wait(&signIn, 100, false);

  if (signIn.m_status == HTTP_UNAUTHORIZED)
    return Complain("denied", CONTROL_PASSWORD);
  if (signIn.m_status != HTTP_OK)
    return Complain("unreachable", CONTROL_ADDRESS);

  const std::string& loggedInAs{
      CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(LABEL_LOGGED_IN_AS)};
  CGUIDialogKaiToast::QueueNotification(CGUIDialogKaiToast::Info, signIn.m_server.name,
                                        StringUtils::Format(loggedInAs, signIn.m_server.userName));
  SetText(CONTROL_ADDRESS, "");
  SetText(CONTROL_USER, "");
  // without fading out, or the home window would set its focus while this is still on top
  Close(true);
  // everything on screen belongs to the server that was in use
  CServiceBroker::GetAppMessenger()->PostMsg(TMSG_GUI_ACTIVATE_WINDOW, WINDOW_HOME, 1);
}

void CGUIDialogEmbyLogin::Complain(const std::string& error, int field)
{
  SetProperty("error", error);
  m_typedIn = 0;
  SET_CONTROL_FOCUS(field, 0);
}
