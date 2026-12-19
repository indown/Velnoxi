/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "filesystem/IDirectory.h"

namespace KODI::EMBY
{

class CEmbyClient;

/*!
 * \brief Browses Emby servers live, as emby://<server id>/...
 *
 *     emby://                               the servers the user is signed in on
 *     emby://<server>/                      continue watching, next up, latest and the libraries
 *     emby://<server>/views/                the libraries
 *     emby://<server>/resume/               continue watching
 *     emby://<server>/nextup/               the next episode of each series being watched
 *     emby://<server>/latest/[<library>/]   recently added, to a library or anywhere
 *     emby://<server>/movies/[<library>/]   movies, of one library or of all
 *     emby://<server>/tvshows/[<library>/]  series, of one library or of all
 *     emby://<server>/series/<series>/      the seasons of a series
 *     emby://<server>/series/<series>/<season>/  the episodes of a season
 *     emby://<server>/folder/<item>/        what a folder or collection holds
 *     emby://<server>/person/<person>/      the movies and series someone had a part in
 *     emby://<server>/genres/movies/[<library>/]   the genres of movies, of a library or of all
 *     emby://<server>/genres/tvshows/[<library>/]  the same of series
 *     emby://<server>/search/<text>/        movies, series and episodes matching a text, and
 *                                           for letters and digits also the movies and
 *                                           series they are the first letters of, as lldq
 *                                           are of the reading of 流浪地球
 *     emby://<server>/favourites/           the movies and series the user marked as favourites
 *     emby://<server>/details/<item>/       one item, as the only entry
 *     emby://<server>/people/<item>/        the cast and crew of an item
 *     emby://<server>/similar/<item>/       items like an item
 *     emby://<server>/trailers/<item>/      the trailers the server has of an item
 *     emby://<server>/nextup/<series>/      the episode of a series to watch next, if any
 *     emby://<server>/versions/<item>/      the versions an item can be played in
 *     emby://<server>/audio/<item>/[<version>/]      the sound tracks of a version
 *     emby://<server>/subtitles/<item>/[<version>/]  its subtitles, after an entry for none;
 *                                                    with ?default=first both lists begin with
 *                                                    what plays unless the user says otherwise
 *     emby://<server>/item/<item>           something playable
 *     emby://<server>/subtitle/<item>/<version>/<index>/<name>.<format>  a subtitle file
 *
 * The path of something playable may go on with ?source=<version>&audio=<n>&subtitle=<n> to
 * say what to play it with, as the items of the three lists above do. Without that it is the
 * version listed first, with what the server prefers for the user.
 *
 * movies, tvshows, folder, favourites and person can be tens of thousands of items long. Their
 * items carry no more than a wall of posters shows: a name, a poster and how far the user
 * watched. The rest of an item comes with details/<item>/. What follows the ? of their paths
 * says how to order them and what to leave out:
 *
 *     sort=name|added|released|rating       by name unless said, a person's by release
 *     order=ascending|descending            the names upwards unless said, the others downwards
 *     filter=unplayed|favourite             only what the user has not watched, or likes
 *     genre=<genre>                         only that genre, by the id genres/ lists it with
 *     letters=true                          by name, the titles go under their first letters:
 *                                           the first character of an item's sort label is
 *                                           its letter
 *
 * Whatever else follows a ? is ignored: a skin appends a value that changes to have a list read
 * again.
 */
class CEmbyDirectory : public XFILE::IDirectory
{
public:
  bool GetDirectory(const CURL& url, CFileItemList& items) override;
  bool AllowAll() const override { return true; }
  XFILE::CacheType GetCacheType(const CURL& url) const override { return XFILE::CacheType::NEVER; }
  bool Resolve(CFileItem& item) const override;

  //! \brief List a path below a server from what that server answers.
  static bool GetDirectory(const CEmbyClient& client, const CURL& url, CFileItemList& items);
};

} // namespace KODI::EMBY
