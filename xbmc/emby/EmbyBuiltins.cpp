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
#include "FileItem.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "dialogs/GUIDialogBusy.h"
#include "guilib/GUIBaseContainer.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIKeyboardFactory.h"
#include "guilib/GUIListItem.h"
#include "guilib/GUIMessage.h"
#include "guilib/GUIWindow.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "interfaces/builtins/Builtins.h"
#include "jobs/JobManager.h"
#include "messaging/ApplicationMessenger.h"
#include "textinput/GUIDialogTextInput.h"
#include "threads/IRunnable.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"

#include <cstdlib>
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
constexpr int WINDOW_DETAILS{WINDOW_HOME + 1120};
constexpr int WINDOW_LIBRARY{WINDOW_HOME + 1121};
constexpr int WALL_CONTROL{50};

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
    service.GetWalls().Open(url.GetHostName(),
                            Wall{.list = "search/" + CURL::Encode(what),
                                 .kind = "search",
                                 .title = what},
                            false);
    service.PublishWall();
    ShowPage(PAGE_LIBRARY);
  }
  return 0;
}

/*!
 * \brief Say where the wall is to be once it has been read again: on the item of a path, or
 * without one at the top.
 *
 * A list that is read again stays on the item it was on if it still has one of that path, and
 * else at the position it was at.
 */
void StartWallOn(const std::string& path = "")
{
  CGUIWindowManager& windows{CServiceBroker::GetGUI()->GetWindowManager()};
  CGUIWindow* window{windows.GetWindow(WINDOW_LIBRARY)};
  const auto* wall{window ? dynamic_cast<const CGUIBaseContainer*>(window->GetControl(WALL_CONTROL))
                          : nullptr};
  if (!wall)
    return;

  // to the page itself: it need not be the one on screen
  if (path.empty())
  {
    CGUIMessage select{GUI_MSG_ITEM_SELECT, WINDOW_LIBRARY, WALL_CONTROL, 0};
    window->OnMessage(select);
  }
  if (const std::shared_ptr<CGUIListItem> item{wall->GetListItem(0)}; item && item->IsFileItem())
    std::static_pointer_cast<CFileItem>(item)->SetPath(path);
}

/*! \brief Put one of the long lists of the server in use on screen as a wall.
 *  \param params The parameters.
 *  \details params[0] = Where the list is below the server, like movies/<library>.
 *           params[1] = Of which kind it is: movies, tvshows, boxsets, boxset, folder, person
 *                       or favourites.
 *           params[2] = Its title.
 *           params[3] = A picture to head it with (optional).
 */
int Browse(const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  const std::optional<Server> server{service.GetActiveServer()};
  if (!server)
    return 0;

  // From a wall the user goes into what it holds, and from the page of something they opened
  // on a wall to someone's work. Either way Back leads to that wall again, and on it to what
  // they left it from.
  CGUIWindowManager& windows{CServiceBroker::GetGUI()->GetWindowManager()};
  const int active{windows.GetActiveWindow()};
  const bool onWall{active == WINDOW_LIBRARY};
  const bool within{onWall || (active == WINDOW_DETAILS && service.GetWalls().GetDepth() > 0)};
  const std::string root{"emby://" + server->id + "/"};
  std::string from;
  if (onWall)
    from = root + params[0] + "/";
  else if (const CGUIWindow* home{windows.GetWindow(WINDOW_HOME)}; within && home)
  {
    const std::string id{home->GetProperty("vx.id").asString()};
    from = home->GetProperty("vx.kind").asString() == "series" ? root + "series/" + id + "/"
                                                                : root + "item/" + id;
  }
  service.GetWalls().Open(server->id,
                          Wall{.list = params[0],
                               .kind = params[1],
                               .title = params[2],
                               .image = params.size() > 3 ? params[3] : "",
                               .from = from},
                          within);
  StartWallOn();
  if (!onWall)
  {
    // The page opens anew. It would come back where it was left and with what it showed then:
    // a window remembers the place of its lists, and a list what it held.
    if (CGUIWindow* page{windows.GetWindow(WINDOW_LIBRARY)})
    {
      page->ResetControlStates();
      if (CGUIControl* wall{page->GetControl(WALL_CONTROL)})
        wall->FreeResources(true);
    }
  }
  service.PublishWall();
  if (!onWall)
    CBuiltins::GetInstance().Execute(std::string{"ActivateWindow("} + PAGE_LIBRARY + ")");
  return 0;
}

/*! \brief Go back to the wall the one on screen was opened from, if there is one.
 *  \param params (ignored)
 */
int BrowseBack(const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  const std::optional<Wall> left{service.GetWalls().GetCurrent()};
  if (left && service.GetWalls().Back())
  {
    StartWallOn(left->from);
    service.PublishWall();
  }
  return 0;
}

/*! \brief Forget the walls the user went through to the one on screen.
 *  \param params (ignored)
 */
int BrowseEnd(const std::vector<std::string>& params)
{
  CServiceBroker::GetEmbyService().GetWalls().End();
  return 0;
}

/*! \brief Order the wall on screen; asking for the order it is in turns that round.
 *  \param params The parameters.
 *  \details params[0] = name, added, released or rating.
 */
int WallSort(const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  service.GetWalls().SetSort(params[0]);
  StartWallOn();
  service.PublishWall();
  return 0;
}

/*! \brief Leave out of the wall on screen what the user has watched, or what is no favourite.
 *  \param params The parameters.
 *  \details params[0] = unplayed or favourite; nothing to leave nothing out (optional).
 */
int WallFilter(const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  service.GetWalls().SetFilter(params.empty() ? "" : params[0]);
  StartWallOn();
  service.PublishWall();
  return 0;
}

/*! \brief Leave out of the wall on screen what is not of a genre.
 *  \param params The parameters.
 *  \details params[0] = The id of the genre; nothing for every genre (optional).
 *           params[1] = Its name (optional).
 */
int WallGenre(const std::vector<std::string>& params)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};
  service.GetWalls().SetGenre(params.empty() ? "" : params[0], params.size() > 1 ? params[1] : "");
  StartWallOn();
  service.PublishWall();
  return 0;
}

/*! \brief Bring the first title under a letter into view on a wall that stands under letters.
 *  \param params The parameters.
 *  \details params[0] = The id of the control that holds the wall.
 *           params[1] = The letter, # for what is under no letter.
 */
int JumpToLetter(const std::vector<std::string>& params)
{
  CGUIWindowManager& windows{CServiceBroker::GetGUI()->GetWindowManager()};
  const int windowId{windows.GetActiveWindow()};
  const int controlId{std::atoi(params[0].c_str())};
  CGUIWindow* window{windows.GetWindow(windowId)};
  const auto* wall{window ? dynamic_cast<const CGUIBaseContainer*>(window->GetControl(controlId))
                          : nullptr};
  if (!wall || params[1].empty())
    return 0;

  const wchar_t letter{static_cast<wchar_t>(params[1][0])};
  for (int i = 0;; ++i)
  {
    const std::shared_ptr<CGUIListItem> item{wall->GetListItem(i, INFOFLAG_LISTITEM_ABSOLUTE)};
    if (!item)
      break;
    if (!item->GetSortLabel().empty() && item->GetSortLabel().front() == letter)
    {
      CGUIMessage select{GUI_MSG_ITEM_SELECT, windowId, controlId, i};
      windows.SendMessage(select);
      break;
    }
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
///     <b>`Emby.Browse(list\,kind\,title[\,image])`</b>
///     ,
///     Put one of the long lists of the Emby server in use on screen as a wall\,
///     in the order the user last put it into. Called from a wall\, or from the
///     page of something the user opened from a wall\, it goes on from that
///     wall\, and Emby.BrowseBack comes back to it. The properties of the home
///     window that EmbyService.h lists tell about the wall on screen.
///     @param[in] list                  Where the list is below the server\, like movies/library.
///     @param[in] kind                  movies\, tvshows\, boxsets\, boxset\, folder\, person or favourites.
///     @param[in] title                 Its title.
///     @param[in] image                 A picture to head it with (optional).
///   }
///   \table_row2_l{
///     <b>`Emby.BrowseBack`</b>
///     ,
///     Go back to the wall the one on screen was opened from. Does nothing on
///     the wall the user started from.
///   }
///   \table_row2_l{
///     <b>`Emby.BrowseEnd`</b>
///     ,
///     Forget the walls the user went through: a skin says so when they leave
///     them for the home window.
///   }
///   \table_row2_l{
///     <b>`Emby.JumpToLetter(control\,letter)`</b>
///     ,
///     Bring the first title under a letter into view on a wall that stands
///     under letters.
///     @param[in] control               The id of the control that holds the wall.
///     @param[in] letter                The letter\, # for what is under no letter.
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
///     <b>`Emby.WallFilter([filter])`</b>
///     ,
///     Leave out of the wall on screen what the user has watched or what they
///     do not count among their favourites.
///     @param[in] filter                unplayed or favourite; nothing to leave nothing out.
///   }
///   \table_row2_l{
///     <b>`Emby.WallGenre([genre\,name])`</b>
///     ,
///     Leave out of the wall on screen what is not of a genre.
///     @param[in] genre                 The id emby://server/genres/ lists it with; nothing for every genre.
///     @param[in] name                  Its name.
///   }
///   \table_row2_l{
///     <b>`Emby.WallSort(order)`</b>
///     ,
///     Order the wall on screen. Asking for the order it is in turns that
///     round. The order of a list is remembered.
///     @param[in] order                 name\, added\, released or rating.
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
  return {{"emby.browse", {"Put a list of an Emby server on screen as a wall", 3, Browse}},
          {"emby.browseback", {"Go back to the wall the one on screen came from", 0, BrowseBack}},
          {"emby.browseend", {"Forget the walls the user went through", 0, BrowseEnd}},
          {"emby.jumptoletter", {"Bring the titles under a letter into view", 2, JumpToLetter}},
          {"emby.login", {"Sign in on an Emby server", 0, Login}},
          {"emby.logout", {"Sign out of an Emby server", 1, Logout}},
          {"emby.open", {"Play or show what is below an emby:// path", 1, Open}},
          {"emby.refresh", {"Read the lists of the Emby server in use again", 0, Refresh}},
          {"emby.search", {"Search an Emby server for what the user types", 0, Search}},
          {"emby.setfavourite", {"Mark an item as a favourite or no longer", 2, SetFavourite}},
          {"emby.setplayed", {"Mark an item as watched or not watched", 2, SetPlayed}},
          {"emby.setserver", {"Make an Emby server the one in use", 1, SetServer}},
          {"emby.skipsegment", {"Leave the marked part of what is being played", 0, SkipSegment}},
          {"emby.voicesearch", {"Search an Emby server for what the user says", 0, VoiceSearch}},
          {"emby.wallfilter", {"Leave something out of the wall on screen", 0, WallFilter}},
          {"emby.wallgenre", {"Show one genre on the wall on screen", 0, WallGenre}},
          {"emby.wallsort", {"Order the wall on screen", 1, WallSort}}};
}
