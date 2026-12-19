/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KODI::EMBY
{

/*!
 * \brief One of the lists of a server that can be long, as the user looks at it: in an order,
 * and maybe without some of what it holds.
 */
struct Wall
{
  std::string list{}; //!< where it is below its server, like movies/<library> or person/<person>
  std::string kind{}; //!< movies, tvshows, boxsets, boxset, folder, person, favourites or search
  std::string title{};
  std::string image{}; //!< a picture to head it with, which a person has
  std::string from{}; //!< the path of what the user had before them when they opened it
  std::string sort{}; //!< name, added, released or rating
  bool descending{false};
  std::string filter{}; //!< unplayed or favourite, empty for everything
  std::string genreId{};
  std::string genreName{};

  //! \brief Whether its titles stand under letters: posters by name do, folders do not.
  bool HasLetters() const;

  //! \brief Whether it runs against the direction its order usually has.
  bool IsReversed() const;

  //! \brief What follows the ? of its path, ending in an & to go on from.
  std::string GetOptions() const;
};

/*!
 * \brief The walls the user went through to the one on screen, and the order they last put each
 * list into, which is kept in a file between runs.
 */
class CEmbyWalls
{
public:
  explicit CEmbyWalls(std::string file);

  /*!
   * \brief Put a wall on screen.
   * \param within whether the user got to it from the wall on screen, to which they then come
   *        back from it; else it is where they start from
   *
   * It comes in the order the user last put that list into, without leaving anything out.
   */
  void Open(const std::string& serverId, Wall wall, bool within);

  //! \brief Go back to the wall the one on screen was opened from, false if there is none.
  bool Back();

  //! \brief Forget the walls the user went through: they have left them.
  void End() { m_trail.clear(); }

  //! \brief The wall on screen.
  std::optional<Wall> GetCurrent() const;

  //! \brief The title of the wall the one on screen was opened from, empty if there is none.
  std::string GetParentTitle() const;

  size_t GetDepth() const { return m_trail.size(); }

  //! \brief Order the wall on screen; asking for the order it is in turns that round.
  void SetSort(const std::string& sort);

  //! \brief Leave out of the wall on screen what the user has watched, or what is no favourite.
  void SetFilter(const std::string& filter);

  //! \brief Leave out of the wall on screen what is not of a genre; with an empty id, nothing.
  void SetGenre(const std::string& id, const std::string& name);

private:
  struct Order
  {
    std::string sort;
    bool descending{false};
  };

  void Load();
  void Save() const;

  const std::string m_file;
  bool m_loaded{false};
  std::string m_serverId;
  std::vector<Wall> m_trail;
  std::map<std::string, Order> m_orders; //!< by server and list
};

} // namespace KODI::EMBY
