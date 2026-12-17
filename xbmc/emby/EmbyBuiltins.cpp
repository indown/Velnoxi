/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyBuiltins.h"

#include "EmbyService.h"
#include "EmbyVoiceSearch.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "dialogs/GUIDialogBusy.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIKeyboardFactory.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "interfaces/builtins/Builtins.h"
#include "jobs/JobManager.h"
#include "messaging/ApplicationMessenger.h"
#include "textinput/GUIDialogTextInput.h"
#include "threads/IRunnable.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"

#include <optional>
#include <string>
#include <vector>

using namespace KODI;
using namespace KODI::EMBY;

namespace
{
// Everything on screen belongs to the server that was in use: start over from the home window
void ShowHome()
{
  CServiceBroker::GetGUI()->GetWindowManager().ActivateWindow(WINDOW_HOME, {}, true);
}

// The pages the Velnoxi skin has for what is on a server. They are told what to show through
// properties of the home window, and Back leads home from them whatever was on screen before.
constexpr auto PAGE_DETAILS{"1120"};
constexpr auto PAGE_LIBRARY{"1121"};

constexpr int LABEL_SEARCH{137};

void ShowPage(const std::string& page)
{
  if (CServiceBroker::GetGUI()->GetWindowManager().GetActiveWindow() != WINDOW_HOME)
    ShowHome();
  CBuiltins::GetInstance().Execute("ActivateWindow(" + page + ")");
}

/*! \brief Open the page for signing in on a server.
 *  \param params The parameters.
 *  \details params[0] = The id of a server the user is to sign in on again (optional).
 */
int Login(const std::vector<std::string>& params)
{
  // not at once, because the home window asks for it while it is being opened itself
  CServiceBroker::GetAppMessenger()->PostMsg(TMSG_GUI_ACTIVATE_WINDOW, WINDOW_DIALOG_EMBY_LOGIN, 0,
                                             nullptr, "", params);
  return 0;
}

/*! \brief Sign out of a server.
 *  \param params The parameters.
 *  \details params[0] = The id of the server.
 */
int Logout(const std::vector<std::string>& params)
{
  CServiceBroker::GetEmbyService().SignOut(params[0]);
  ShowHome();
  return 0;
}

/*! \brief Play or show what something outside of the interface asks for.
 *  \param params The parameters.
 *  \details params[0] = The path: item/<id> is played from where the user left it, details/<id>
 *                       and series/<id> open the page of a film or a series, search/<text> the
 *                       results of a search.
 */
int Open(const std::vector<std::string>& params)
{
  const CURL url{params[0]};
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  const std::optional<Server> active{service.GetActiveServer()};
  if (!active || (active->id != url.GetHostName() && !service.SetActiveServer(url.GetHostName())))
  {
    ShowHome();
    return 0;
  }

  const std::vector<std::string> parts{StringUtils::Split(url.GetFileName(), '/', 2)};
  const std::string& node{parts[0]};
  const std::string what{parts.size() > 1 ? CURL::Decode(parts[1]) : ""};
  if (node == "item")
  {
    CBuiltins::GetInstance().Execute("PlayMedia(" + StringUtils::Paramify(params[0]) + ",resume)");
  }
  else if (node == "details" || node == "series")
  {
    service.Publish("vx.id", what);
    service.Publish("vx.kind", node == "series" ? "series" : "movie");
    ShowPage(PAGE_DETAILS);
  }
  else if (node == "search")
  {
    CBuiltins::GetInstance().Execute("Skin.SetString(vx.search," + StringUtils::Paramify(what) + ")");
    service.Publish("vx.library", "search");
    ShowPage(PAGE_LIBRARY);
  }
  return 0;
}

/*! \brief Ask the server in use whether it is there, and read its lists again.
 *  \param params (ignored)
 */
int Refresh(const std::vector<std::string>& params)
{
  class CRefresh : public IRunnable
  {
  public:
    void Run() override { CServiceBroker::GetEmbyService().Refresh(); }
  };
  CRefresh refresh;
  CGUIDialogBusy::Wait(&refresh, 100, false);

  // the home window may have another state to show now
  if (CServiceBroker::GetGUI()->GetWindowManager().GetActiveWindow() == WINDOW_HOME)
    ShowHome();
  return 0;
}

/*! \brief Ask for a text and show what the server in use has for it.
 *  \param params (ignored)
 */
int Search(const std::vector<std::string>& params)
{
  const std::optional<Server> server{CServiceBroker::GetEmbyService().GetActiveServer()};
  if (!server)
    return 0;

  std::string text;
  TEXTINPUT::CGUIDialogTextInput::Expect(TEXTINPUT::TextKind::SEARCH);
  if (CGUIKeyboardFactory::ShowAndGetInput(text, CVariant{LABEL_SEARCH}, false))
    Open({"emby://" + server->id + "/search/" + CURL::Encode(text)});
  return 0;
}

/*! \brief Make a server the one in use.
 *  \param params The parameters.
 *  \details params[0] = The id of the server.
 */
int SetServer(const std::vector<std::string>& params)
{
  if (CServiceBroker::GetEmbyService().SetActiveServer(params[0]))
    ShowHome();
  return 0;
}

/*! \brief Leave the marked part of what is being played: an intro for where it ends, the
 *         credits of an episode for the next episode.
 *  \param params (ignored)
 */
int SkipSegment(const std::vector<std::string>& params)
{
  CServiceBroker::GetEmbyService().GetPlaybackReporter().SkipSegment();
  return 0;
}

/*! \brief Search the server in use for what the user says.
 *  \param params (ignored)
 */
int VoiceSearch(const std::vector<std::string>& params)
{
  StartVoiceSearch();
  return 0;
}

using SetFlag = bool (CEmbyService::*)(const std::string&, const std::string&, bool);

// The screen goes on while the server is told; its lists read the outcome once it has answered
int SetFlagOfItem(SetFlag setFlag, const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  if (const std::optional<Server> server{service.GetActiveServer()})
  {
    CServiceBroker::GetJobManager()->Submit(
        [&service, setFlag, serverId = server->id, itemId = params[0],
         set = StringUtils::EqualsNoCase(params[1], "true")]
        { (service.*setFlag)(serverId, itemId, set); });
  }
  return 0;
}

/*! \brief Mark an item of the server in use as a favourite, or no longer.
 *  \param params The parameters.
 *  \details params[0] = The id of the item.
 *           params[1] = "true" to mark it, "false" to take the mark away.
 */
int SetFavourite(const std::vector<std::string>& params)
{
  return SetFlagOfItem(&CEmbyService::SetFavourite, params);
}

/*! \brief Mark an item of the server in use as watched, or as not watched.
 *  \param params The parameters.
 *  \details params[0] = The id of the item.
 *           params[1] = "true" for watched, "false" for not watched.
 */
int SetPlayed(const std::vector<std::string>& params)
{
  return SetFlagOfItem(&CEmbyService::SetPlayed, params);
}
} // namespace

// Note: For new Texts with comma add a "\" before!!! Is used for table text.
//
/// \page page_List_of_built_in_functions
/// \section built_in_functions_17 Emby built-in's
///
/// -----------------------------------------------------------------------------
///
/// \table_start
///   \table_h2_l{
///     Function,
///     Description }
///   \table_row2_l{
///     <b>`Emby.Login([server])`</b>
///     ,
///     Open the page for signing in on an Emby server. The server then shows up
///     below emby:// and the home window opens afresh\, as it does after the two
///     commands below.
///     @param[in] server                The id of a server to sign in on again (optional).
///   }
///   \table_row2_l{
///     <b>`Emby.Logout(server)`</b>
///     ,
///     Sign out of an Emby server.
///     @param[in] server                The id of the server\, as in emby://id/.
///   }
///   \table_row2_l{
///     <b>`Emby.Open(path)`</b>
///     ,
///     Play or show what something outside of the interface asks for\, like the
///     home screen of a TV: emby://server/item/id is played from where the user
///     left it\, emby://server/details/id and emby://server/series/id open the
///     page of a film or a series\, emby://server/search/text the results of a
///     search.
///     @param[in] path                  The path.
///   }
///   \table_row2_l{
///     <b>`Emby.Refresh`</b>
///     ,
///     Ask the Emby server in use whether it is there\, and read its lists again.
///   }
///   \table_row2_l{
///     <b>`Emby.Search`</b>
///     ,
///     Ask for a text and show what the Emby server in use has for it.
///   }
///   \table_row2_l{
///     <b>`Emby.SetFavourite(item\,favourite)`</b>
///     ,
///     Mark an item of the Emby server in use as a favourite of the user\, or
///     take that mark away.
///     @param[in] item                  The id of the item.
///     @param[in] favourite             "true" or "false".
///   }
///   \table_row2_l{
///     <b>`Emby.SetPlayed(item\,played)`</b>
///     ,
///     Mark an item of the Emby server in use as watched or as not watched. A
///     series or a season stands for all of its episodes.
///     @param[in] item                  The id of the item.
///     @param[in] played                "true" or "false".
///   }
///   \table_row2_l{
///     <b>`Emby.SkipSegment`</b>
///     ,
///     Leave the part of what is being played that the Emby server has marked:
///     an intro for where it ends\, the credits of an episode for the next
///     episode. Does nothing outside of such a part.
///   }
///   \table_row2_l{
///     <b>`Emby.SetServer(server)`</b>
///     ,
///     Make one of the servers the user is signed in on the one in use.
///     @param[in] server                The id of the server\, as in emby://id/.
///   }
///   \table_row2_l{
///     <b>`Emby.VoiceSearch`</b>
///     ,
///     Listen to the user and show what the Emby server in use has for what was
///     said. Property emby.voice of the home window is "true" where this works\,
///     property emby.listening while the user may speak.
///   }
/// \table_end
///

CBuiltins::CommandMap CEmbyBuiltins::GetOperations() const
{
  return {{"emby.login", {"Sign in on an Emby server", 0, Login}},
          {"emby.logout", {"Sign out of an Emby server", 1, Logout}},
          {"emby.open", {"Play or show what is below an emby:// path", 1, Open}},
          {"emby.refresh", {"Read the lists of the Emby server in use again", 0, Refresh}},
          {"emby.search", {"Search an Emby server for what the user types", 0, Search}},
          {"emby.setfavourite", {"Mark an item as a favourite or no longer", 2, SetFavourite}},
          {"emby.setplayed", {"Mark an item as watched or not watched", 2, SetPlayed}},
          {"emby.setserver", {"Make an Emby server the one in use", 1, SetServer}},
          {"emby.skipsegment", {"Leave the marked part of what is being played", 0, SkipSegment}},
          {"emby.voicesearch", {"Search an Emby server for what the user says", 0, VoiceSearch}}};
}
