/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyDirectory.h"

#include "EmbyClient.h"
#include "EmbyItems.h"
#include "EmbyPinyin.h"
#include "EmbyPlayback.h"
#include "EmbyService.h"
#include "FileItem.h"
#include "FileItemList.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "utils/LabelFormatter.h"
#include "utils/SortUtils.h"
#include "utils/StringUtils.h"
#include "utils/URIUtils.h"
#include "utils/UrlOptions.h"
#include "utils/Variant.h"
#include "utils/log.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace KODI::EMBY;

namespace
{
constexpr int LABEL_CONTINUE_WATCHING{13362};
constexpr int LABEL_NEXT_UP{38900};
constexpr int LABEL_RECENTLY_ADDED{20382};
constexpr int LABEL_SORT_DEFAULT{571};

// No search shows more than this
constexpr int SEARCH_LIMIT{100};

void AddNode(const std::string& path, int label, CFileItemList& items)
{
  auto item{std::make_shared<CFileItem>(path, true)};
  item->SetLabel(CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(label));
  items.Add(std::move(item));
}

std::string GetOption(const CUrlOptions& options, const std::string& key)
{
  CVariant value;
  return options.GetOption(key, value) ? value.asString() : "";
}

// The orders a wall can be asked for: what the API sorts by for each, and whether its natural
// direction is downwards
struct WallSort
{
  std::string_view option;
  std::string_view sortBy;
  bool descending;
};
constexpr std::array<WallSort, 4> WALL_SORTS{{
    {"name", "SortName", false},
    {"added", "DateCreated,SortName", true},
    {"released", "ProductionYear,PremiereDate,SortName", true},
    {"rating", "CommunityRating,SortName", true},
}};

struct WallOrder
{
  bool byName{true};
  bool descending{false};
};

/*!
 * \brief Ask for a wall in the order its path wants, without what the path wants left out.
 * \param fallback the order of a path that asks for none
 * \param filters what this wall leaves out anyway
 */
WallOrder AddWallParams(const CUrlOptions& options,
                        std::string_view fallback,
                        std::string filters,
                        Params& params)
{
  auto sort{std::ranges::find(WALL_SORTS, std::string_view{GetOption(options, "sort")},
                              &WallSort::option)};
  if (sort == WALL_SORTS.end())
    sort = std::ranges::find(WALL_SORTS, fallback, &WallSort::option);

  const std::string order{GetOption(options, "order")};
  const bool descending{order == "descending" || (order != "ascending" && sort->descending)};
  params.emplace_back("SortBy", std::string{sort->sortBy});
  params.emplace_back("SortOrder", descending ? "Descending" : "Ascending");

  const std::string filter{GetOption(options, "filter")};
  if (filter == "unplayed" || filter == "favourite")
    filters += (filters.empty() ? "" : ",") + std::string{filter == "unplayed" ? "IsUnplayed"
                                                                               : "IsFavorite"};
  if (!filters.empty())
    params.emplace_back("Filters", filters);
  if (const std::string genre{GetOption(options, "genre")}; !genre.empty())
    params.emplace_back("GenreIds", genre);

  return {.byName = sort->option == "name", .descending = descending};
}

/*!
 * \brief Put the titles of a wall under their first letters, in the order the server has them
 * within a letter.
 *
 * By name, a server set up for Chinese has the Chinese titles first, by their reading, and all
 * others after them; one that is not has Chinese titles in no order a reader would look them
 * up by. The first character of an item's sort label is its letter; the property emby.letters
 * of the list holds the letters that have titles.
 */
void FileUnderLetters(bool descending, CFileItemList& items)
{
  std::vector<std::shared_ptr<CFileItem>> sorted{items.GetList()};
  const auto letter = [](const std::shared_ptr<CFileItem>& item)
  { return item->GetSortLabel().empty() ? L'#' : item->GetSortLabel().front(); };
  if (descending)
    std::ranges::stable_sort(sorted, std::ranges::greater{}, letter);
  else
    std::ranges::stable_sort(sorted, std::ranges::less{}, letter);

  std::string letters;
  items.ClearItems();
  for (std::shared_ptr<CFileItem>& item : sorted)
  {
    const char own{static_cast<char>(letter(item))};
    if (letters.empty() || letters.back() != own)
      letters += own;
    items.Add(std::move(item));
  }
  items.SetProperty("emby.letters", letters);
}

// Have a list of sound tracks or subtitles begin with what plays unless the user says otherwise
void PutDefaultFirst(CFileItemList& items)
{
  std::vector<std::shared_ptr<CFileItem>> sorted{items.GetList()};
  std::ranges::stable_partition(sorted, [](const std::shared_ptr<CFileItem>& item)
                                { return item->GetProperty("emby.default").asBoolean(); });
  items.ClearItems();
  for (std::shared_ptr<CFileItem>& item : sorted)
    items.Add(std::move(item));
}

// Whether a text to search for may be the first letters of the reading of a title, which a
// server does not search by
bool MayBeInitials(const std::string& text)
{
  return text.size() > 1 &&
         std::ranges::all_of(text, [](char c)
                             { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                      (c >= '0' && c <= '9'); });
}

/*!
 * \brief Add to what a search found the movies and series whose titles have characters that
 * begin with the letters searched for: first those that start with them.
 */
void AddTitlesByInitials(const CEmbyClient& client,
                         const std::string& letters,
                         CFileItemList& items)
{
  CVariant result;
  if (client.Get("/Users/" + client.GetServer().userId + "/Items",
                 {{"IncludeItemTypes", "Movie,Series"},
                  {"Recursive", "true"},
                  {"SortBy", "SortName"},
                  {"EnableImageTypes", "Primary"},
                  {"ImageTypeLimit", "1"}},
                 result) != HTTP_OK)
    return;

  std::set<std::string> found;
  for (const auto& item : items)
    found.insert(item->GetProperty("emby.id").asString());

  std::vector<std::shared_ptr<CFileItem>> within;
  const CVariant& dtos{result["Items"]};
  for (auto it = dtos.begin_array(); it != dtos.end_array(); ++it)
  {
    bool atStart{false};
    if (found.contains((*it)["Id"].asString()) ||
        !MatchesInitials((*it)["Name"].asString(), letters, atStart))
      continue;
    if (std::shared_ptr<CFileItem> item{CreateFileItem(*it, client)})
    {
      if (atStart)
        items.Add(std::move(item));
      else
        within.emplace_back(std::move(item));
    }
  }
  for (std::shared_ptr<CFileItem>& item : within)
    items.Add(std::move(item));
  while (items.Size() > SEARCH_LIMIT)
    items.Remove(items.Size() - 1);
}
} // namespace

bool CEmbyDirectory::GetDirectory(const CURL& url, CFileItemList& items)
{
  CEmbyService& service{CServiceBroker::GetEmbyService()};

  // what follows a ? is no part of the path, not even where a server is expected
  std::string serverId{url.GetHostName()};
  serverId.erase(std::min(serverId.find('?'), serverId.size()));
  if (serverId.empty())
  {
    // a skin asks for the lists of the server in use even while there is none
    if (!url.GetFileName().empty())
      return true;

    for (const Server& server : service.GetServers())
    {
      auto item{std::make_shared<CFileItem>("emby://" + server.id + "/", true)};
      item->SetLabel(server.name);
      item->SetLabel2(server.userName);
      item->SetProperty("emby.id", server.id);
      items.Add(std::move(item));
    }
    return true;
  }

  const std::optional<CEmbyClient> client{service.GetClient(serverId)};
  if (!client)
  {
    CLog::Log(LOGERROR, "Emby: not signed in on server {}", serverId);
    return false;
  }

  if (url.GetFileName().empty())
  {
    const std::string root{"emby://" + serverId + "/"};
    AddNode(root + "resume/", LABEL_CONTINUE_WATCHING, items);
    AddNode(root + "nextup/", LABEL_NEXT_UP, items);
    AddNode(root + "latest/", LABEL_RECENTLY_ADDED, items);
  }
  if (!GetDirectory(*client, url, items))
    return false;
  if (items.HasProperty("emby.letters"))
    service.Publish("emby.letters", items.GetProperty("emby.letters").asString());
  return true;
}

bool CEmbyDirectory::GetDirectory(const CEmbyClient& client, const CURL& url, CFileItemList& items)
{
  const std::string& userId{client.GetServer().userId};
  const std::string userPath{"/Users/" + userId};

  std::string fileName{url.GetFileName()};
  const size_t mark{std::min(fileName.find('?'), fileName.size())};
  const CUrlOptions options{fileName.substr(mark)};
  fileName.erase(mark);
  URIUtils::RemoveSlashAtEnd(fileName);
  std::vector<std::string> parts{StringUtils::Split(fileName, '/')};
  if (parts.empty())
    parts.emplace_back();
  for (std::string& part : parts)
    part = CURL::Decode(part);
  const std::string& node{parts[0]};
  const std::string id{parts.size() > 1 ? parts[1] : ""};

  // a skin builds paths from the ids of what is selected, which it may not know yet
  static constexpr std::array<std::string_view, 12> NEEDS_ID{
      "audio",  "details", "folder",  "genres",    "people",   "person",
      "search", "series",  "similar", "subtitles", "trailers", "versions"};
  if (parts.size() == 1 && std::ranges::find(NEEDS_ID, std::string_view{node}) != NEEDS_ID.end())
    return true;

  std::string path;
  std::string content;
  Params params{{"Fields", ITEM_FIELDS},
                {"EnableImageTypes", "Primary,Backdrop,Thumb,Logo,Banner"},
                {"ImageTypeLimit", "1"}};

  // nothing limits the length of these, so they ask for no more than a wall shows of an item
  static constexpr std::array<std::string_view, 5> WALLS{"favourites", "folder", "movies",
                                                         "person", "tvshows"};
  const bool wall{std::ranges::find(WALLS, std::string_view{node}) != WALLS.end()};
  if (wall)
    params = {{"EnableImageTypes", "Primary"}, {"ImageTypeLimit", "1"}};
  WallOrder order;
  std::string wallFields;

  if ((node.empty() || node == "views") && parts.size() == 1)
  {
    path = userPath + "/Views";
  }
  else if (node == "resume" && parts.size() == 1)
  {
    path = userPath + "/Items/Resume";
    params.insert(params.end(), {{"MediaTypes", "Video"}, {"Recursive", "true"}});
    content = "videos";
  }
  else if (node == "nextup" && parts.size() <= 2)
  {
    path = "/Shows/NextUp";
    // newer servers fold this list into "continue watching" unless asked for the classic one
    params.insert(params.end(), {{"UserId", userId}, {"Legacynextup", "true"}});
    if (!id.empty())
      params.insert(params.end(), {{"SeriesId", id}, {"Limit", "1"}});
    content = "episodes";
  }
  else if (node == "latest" && parts.size() <= 2)
  {
    path = userPath + "/Items/Latest";
    if (!id.empty())
      params.insert(params.end(), {{"ParentId", id}, {"Limit", "6"}});
    content = "videos";
  }
  else if ((node == "movies" || node == "tvshows") && parts.size() <= 2)
  {
    path = userPath + "/Items";
    params.insert(params.end(), {{"IncludeItemTypes", node == "movies" ? "Movie" : "Series"},
                                 {"Recursive", "true"}});
    order = AddWallParams(options, "name", "", params);
    if (!id.empty())
      params.emplace_back("ParentId", id);
    content = node;
  }
  else if (node == "series" && parts.size() == 2)
  {
    path = "/Shows/" + id + "/Seasons";
    params.emplace_back("UserId", userId);
    content = "seasons";
  }
  else if (node == "series" && parts.size() == 3)
  {
    path = "/Shows/" + id + "/Episodes";
    params.insert(params.end(), {{"SeasonId", parts[2]}, {"UserId", userId}});
    content = "episodes";
  }
  else if (node == "folder" && parts.size() == 2)
  {
    path = userPath + "/Items";
    params.emplace_back("ParentId", id);
    order = AddWallParams(options, "name", "", params);
    // by name, what can be gone into comes first, unless it all goes under letters
    if (order.byName && !order.descending && GetOption(options, "letters") != "true")
    {
      for (auto& [name, value] : params)
      {
        if (name == "SortBy")
          value = "IsFolder,SortName";
      }
    }
    content = "videos";
  }
  else if (node == "search" && parts.size() == 2)
  {
    path = userPath + "/Items";
    params.insert(params.end(), {{"SearchTerm", id},
                                 {"Recursive", "true"},
                                 {"IncludeItemTypes", "Movie,Series,Episode"},
                                 {"Limit", std::to_string(SEARCH_LIMIT)}});
    content = "videos";
  }
  else if (node == "favourites" && parts.size() == 1)
  {
    path = userPath + "/Items";
    params.insert(params.end(), {{"Recursive", "true"}, {"IncludeItemTypes", "Movie,Series"}});
    order = AddWallParams(options, "name", "IsFavorite", params);
    content = "videos";
  }
  else if (node == "person" && parts.size() == 2)
  {
    path = userPath + "/Items";
    params.insert(params.end(), {{"PersonIds", id},
                                 {"Recursive", "true"},
                                 {"IncludeItemTypes", "Movie,Series"}});
    order = AddWallParams(options, "released", "", params);
    // what tells the films of one person apart at a glance
    wallFields = "ProductionYear";
    content = "videos";
  }
  else if (node == "genres" && (id == "movies" || id == "tvshows") && parts.size() <= 3)
  {
    path = "/Genres";
    params = {{"UserId", userId},
              {"IncludeItemTypes", id == "movies" ? "Movie" : "Series"},
              {"Recursive", "true"},
              {"SortBy", "SortName"},
              {"EnableImages", "false"},
              {"EnableUserData", "false"}};
    if (parts.size() == 3)
      params.emplace_back("ParentId", parts[2]);
  }
  else if (node == "details" && parts.size() == 2)
  {
    path = userPath + "/Items/" + id;
    content = "videos";
  }
  else if (node == "people" && parts.size() == 2)
  {
    path = userPath + "/Items/" + id;
    params = {{"Fields", "People"}};
  }
  else if (node == "similar" && parts.size() == 2)
  {
    path = "/Items/" + id + "/Similar";
    params.insert(params.end(), {{"UserId", userId}, {"Limit", "12"}});
    content = "videos";
  }
  else if (node == "trailers" && parts.size() == 2)
  {
    path = userPath + "/Items/" + id + "/LocalTrailers";
    content = "videos";
  }
  else if ((node == "versions" && parts.size() == 2) ||
           ((node == "audio" || node == "subtitles") && (parts.size() == 2 || parts.size() == 3)))
  {
    path = "/Items/" + id + "/PlaybackInfo";
    params = {{"UserId", userId}};
  }
  else
  {
    CLog::Log(LOGERROR, "Emby: {} is not something that can be listed", url.GetRedacted());
    return false;
  }

  // titles go under the letter the server sorts them by, which the answer then has to say
  const bool letters{wall && order.byName && GetOption(options, "letters") == "true"};
  if (letters)
    wallFields += wallFields.empty() ? "SortName" : ",SortName";
  if (!wallFields.empty())
    params.emplace_back("Fields", wallFields);

  CVariant result;
  if (client.Get(path, params, result) != HTTP_OK)
    return false;

  const auto add = [&items, &client, letters](const CVariant& dto)
  {
    std::shared_ptr<CFileItem> item{CreateFileItem(dto, client)};
    if (!item)
      return;
    if (letters)
    {
      const std::string& name{dto.isMember("SortName") ? dto["SortName"].asString()
                                                       : item->GetLabel()};
      item->SetSortLabel(GetInitial(name) + item->GetLabel());
    }
    items.Add(std::move(item));
  };
  if (node == "people")
  {
    const CVariant& people{result["People"]};
    for (auto it = people.begin_array(); it != people.end_array(); ++it)
      items.Add(CreatePersonItem(*it, client));
  }
  else if (node == "details")
    add(result);
  else if (node == "genres")
  {
    const CVariant& genres{result["Items"]};
    for (auto it = genres.begin_array(); it != genres.end_array(); ++it)
    {
      auto item{std::make_shared<CFileItem>((*it)["Name"].asString())};
      item->SetProperty("emby.id", (*it)["Id"].asString());
      items.Add(std::move(item));
    }
  }
  else if (node == "versions")
  {
    const CVariant& sources{result["MediaSources"]};
    for (auto it = sources.begin_array(); it != sources.end_array(); ++it)
      items.Add(CreateVersionItem(*it, id, client));
  }
  else if (node == "audio" || node == "subtitles")
  {
    if (const CVariant * source{FindVersion(result["MediaSources"], parts.size() > 2 ? parts[2] : "")})
      AddStreamItems(*source, id, node == "audio" ? StreamKind::AUDIO : StreamKind::SUBTITLE,
                     client, items);
    if (GetOption(options, "default") == "first")
      PutDefaultFirst(items);
  }
  else
  {
    // most lists come wrapped with their total, the latest items and trailers come bare
    const CVariant& dtos{result.isArray() ? result : result["Items"]};
    for (auto it = dtos.begin_array(); it != dtos.end_array(); ++it)
      add(*it);
  }

  if (letters)
    FileUnderLetters(order.descending, items);
  if (node == "search" && MayBeInitials(id))
    AddTitlesByInitials(client, id, items);

  // for the menu of such an item, which can take it out of this list
  if (node == "resume")
  {
    for (const auto& item : items)
      item->SetProperty("emby.resume", true);
  }

  // the answer is as fresh as it gets and already in the order the server means it to have
  items.SetCacheToDisc(CFileItemList::CacheType::NEVER);
  items.SetContent(content);
  items.AddSortMethod(SortBy::NONE, LABEL_SORT_DEFAULT, LABEL_MASKS("%L", "%D", "%L", ""));
  return true;
}

bool CEmbyDirectory::Resolve(CFileItem& item) const
{
  const std::string serverId{CURL{item.GetPath()}.GetHostName()};
  const std::optional<CEmbyClient> client{CServiceBroker::GetEmbyService().GetClient(serverId)};
  if (!client)
  {
    CLog::Log(LOGERROR, "Emby: not signed in on server {}", serverId);
    return false;
  }
  return PrepareForPlayback(*client, item);
}
