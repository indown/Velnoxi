/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyWalls.h"

#include "filesystem/File.h"
#include "utils/JSONVariantParser.h"
#include "utils/JSONVariantWriter.h"
#include "utils/Variant.h"
#include "utils/log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

using namespace KODI::EMBY;

namespace
{
constexpr std::array<std::string_view, 4> SORTS{"name", "added", "released", "rating"};

// What comes first where the user has not said: of a person and in a collection the films by
// their release, the latest of a person and the first of a collection, else names
struct Usual
{
  std::string_view kind;
  std::string_view sort;
  bool descending;
};
constexpr std::array<Usual, 2> USUAL{{{"person", "released", true}, {"boxset", "released", false}}};

// The direction an order usually has: names upwards, anything else downwards, but a
// collection from its first film on
bool IsUsuallyDescending(std::string_view kind, std::string_view sort)
{
  const auto usual{std::ranges::find(USUAL, kind, &Usual::kind)};
  if (usual != USUAL.end() && usual->sort == sort)
    return usual->descending;
  return sort != "name";
}

// Nothing is kept of where the user only passes through
bool IsRemembered(const Wall& wall)
{
  return wall.kind != "person" && wall.kind != "search";
}
} // namespace

bool Wall::HasLetters() const
{
  return sort == "name" && kind != "folder" && kind != "search";
}

bool Wall::IsReversed() const
{
  return descending != IsUsuallyDescending(kind, sort);
}

std::string Wall::GetOptions() const
{
  std::string options{"sort=" + sort + "&order=" + (descending ? "descending" : "ascending") + "&"};
  if (!filter.empty())
    options += "filter=" + filter + "&";
  if (!genreId.empty())
    options += "genre=" + genreId + "&";
  if (HasLetters())
    options += "letters=true&";
  return options;
}

CEmbyWalls::CEmbyWalls(std::string file) : m_file(std::move(file))
{
}

void CEmbyWalls::Open(const std::string& serverId, Wall wall, bool within)
{
  Load();
  if (!within || serverId != m_serverId)
    m_trail.clear();
  m_serverId = serverId;

  const auto usual{std::ranges::find(USUAL, std::string_view{wall.kind}, &Usual::kind)};
  wall.sort = usual == USUAL.end() ? "name" : usual->sort;
  wall.descending = usual != USUAL.end() && usual->descending;
  if (const auto order{m_orders.find(serverId + "/" + wall.list)}; order != m_orders.end())
  {
    wall.sort = order->second.sort;
    wall.descending = order->second.descending;
  }
  wall.filter.clear();
  wall.genreId.clear();
  wall.genreName.clear();
  m_trail.emplace_back(std::move(wall));
}

bool CEmbyWalls::Back()
{
  if (m_trail.size() < 2)
    return false;
  m_trail.pop_back();
  return true;
}

std::optional<Wall> CEmbyWalls::GetCurrent() const
{
  if (m_trail.empty())
    return std::nullopt;
  return m_trail.back();
}

std::string CEmbyWalls::GetParentTitle() const
{
  return m_trail.size() < 2 ? "" : m_trail[m_trail.size() - 2].title;
}

void CEmbyWalls::SetSort(const std::string& sort)
{
  if (m_trail.empty() || std::ranges::find(SORTS, std::string_view{sort}) == SORTS.end())
    return;

  Wall& wall{m_trail.back()};
  if (wall.sort == sort)
    wall.descending = !wall.descending;
  else
  {
    wall.sort = sort;
    wall.descending = IsUsuallyDescending(wall.kind, sort);
  }

  if (IsRemembered(wall))
  {
    m_orders[m_serverId + "/" + wall.list] =
        Order{.sort = wall.sort, .descending = wall.descending};
    Save();
  }
}

void CEmbyWalls::SetFilter(const std::string& filter)
{
  if (!m_trail.empty() && (filter.empty() || filter == "unplayed" || filter == "favourite"))
    m_trail.back().filter = filter;
}

void CEmbyWalls::SetGenre(const std::string& id, const std::string& name)
{
  if (m_trail.empty())
    return;
  m_trail.back().genreId = id;
  m_trail.back().genreName = id.empty() ? "" : name;
}

void CEmbyWalls::Load()
{
  if (m_loaded)
    return;
  m_loaded = true;

  std::vector<uint8_t> content;
  if (!XFILE::CFile::Exists(m_file) || XFILE::CFile().LoadFile(m_file, content) <= 0)
    return;

  CVariant root;
  if (!CJSONVariantParser::Parse(std::string(content.begin(), content.end()), root))
  {
    CLog::Log(LOGERROR, "Emby: {} is not readable, starting with every list in its usual order",
              m_file);
    return;
  }

  for (auto it = root["orders"].begin_map(); it != root["orders"].end_map(); ++it)
  {
    const std::string sort{it->second["sort"].asString()};
    if (std::ranges::find(SORTS, std::string_view{sort}) != SORTS.end())
      m_orders[it->first] =
          Order{.sort = sort, .descending = it->second["descending"].asBoolean()};
  }
}

void CEmbyWalls::Save() const
{
  CVariant root{CVariant::VariantTypeObject};
  root["orders"] = CVariant{CVariant::VariantTypeObject};
  for (const auto& [list, order] : m_orders)
  {
    CVariant entry{CVariant::VariantTypeObject};
    entry["sort"] = order.sort;
    entry["descending"] = order.descending;
    root["orders"][list] = std::move(entry);
  }

  std::string content;
  XFILE::CFile file;
  if (!CJSONVariantWriter::Write(root, content, false) || !file.OpenForWrite(m_file, true) ||
      file.Write(content.data(), content.size()) != static_cast<ssize_t>(content.size()))
    CLog::Log(LOGERROR, "Emby: unable to write {}", m_file);
}
