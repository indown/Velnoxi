/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

class CFileItem;
class CFileItemList;
class CVariant;

namespace KODI::EMBY
{

class CEmbyClient;

//! \brief The API counts time in units of 100 nanoseconds.
inline constexpr int64_t TICKS_PER_SECOND{10'000'000};

/*!
 * \brief What the API asks to be told so that a list holds everything CreateFileItem() reads.
 */
inline constexpr const char* ITEM_FIELDS{
    "Overview,Genres,Studios,Taglines,OfficialRating,CommunityRating,PremiereDate,ProductionYear,"
    "DateCreated,OriginalTitle,MediaStreams,RecursiveItemCount"};

/*!
 * \brief What the path of something playable may ask for besides the item.
 *
 * Streams are named by the index the server gives them within a version.
 */
struct PlaybackChoices
{
  std::string sourceId{}; //!< the version to play, empty for the one the server lists first
  std::optional<int> audioIndex{std::nullopt};
  std::optional<int> subtitleIndex{std::nullopt}; //!< -1 for no subtitles
};

//! \brief The path of something playable.
std::string GetItemPath(const std::string& serverId,
                        const std::string& itemId,
                        const PlaybackChoices& choices = {});

//! \brief Take the path of something playable apart, false for any other path.
bool ParseItemPath(const std::string& path, std::string& serverId, std::string& itemId);

//! \brief What the path of something playable asks for besides the item.
PlaybackChoices GetPlaybackChoices(const std::string& path);

/*!
 * \brief The path a subtitle file that the server keeps beside a video is read from.
 * \param stream the subtitles as the API describes them among the streams of a version
 * \param videoName the name of the video file as its player knows it, without extension
 *
 * The file is named as players expect subtitle files to be: after the video, then the language,
 * the title and what else there is to say about it.
 */
std::string GetSubtitlePath(const std::string& serverId,
                            const std::string& itemId,
                            const std::string& sourceId,
                            const CVariant& stream,
                            const std::string& videoName);

/*!
 * \brief Take the path of a subtitle file apart, false for any other path.
 * \param[out] apiPath where the API has the file
 */
bool ParseSubtitlePath(const std::string& path, std::string& serverId, std::string& apiPath);

/*!
 * \brief Turn an item as the API describes it into a list item.
 * \return the item, null for kinds there is no use for here (music, photos, books)
 *
 * What can be gone into as a wall says so in two properties: emby.kind is movies, tvshows or
 * boxsets for a library of these, boxset for a collection and folder for anything else, and
 * emby.list is where it is below its server, like movies/<library>.
 *
 * emby.trailers is how many trailers the server has of it, where the API says so, which it does
 * when asked for one item, and there are any.
 */
std::shared_ptr<CFileItem> CreateFileItem(const CVariant& dto, const CEmbyClient& client);

/*!
 * \brief Turn someone from the cast or crew of an item into a list item: name, role and picture.
 *
 * The property emby.id is the id person/ lists their work by, emby.type what they did, as the
 * API names it: Actor, Director, Writer.
 */
std::shared_ptr<CFileItem> CreatePersonItem(const CVariant& person, const CEmbyClient& client);

/*!
 * \brief The version of that id among the MediaSources of an item, else the one listed first.
 * \return null if there are no versions at all
 */
const CVariant* FindVersion(const CVariant& sources, const std::string& sourceId);

enum class StreamKind
{
  AUDIO,
  SUBTITLE,
};

/*!
 * \brief Turn a version of an item into a list item that plays that version.
 * \param source the version as the API describes it among the MediaSources of an item
 *
 * Besides what any item says of its streams, the properties emby.audioname, emby.subtitlename
 * and emby.subtitleformat describe what plays unless something else is asked for; without
 * subtitles the latter two are missing. emby.source is the id of the version, emby.size how
 * large its file is.
 */
std::shared_ptr<CFileItem> CreateVersionItem(const CVariant& source,
                                             const std::string& itemId,
                                             const CEmbyClient& client);

/*!
 * \brief List the sound tracks or the subtitles of a version, each as an item that plays the
 * version with it. Subtitles start with an entry for none.
 *
 * An item is labelled with the title of the stream, else its language, and with its format. The
 * property emby.source is the id of the version, emby.index the index the server gives the
 * stream, -1 for no subtitles, emby.language its language where the label does not say it, and
 * emby.default marks what plays unless something else is asked for.
 */
void AddStreamItems(const CVariant& source,
                    const std::string& itemId,
                    StreamKind kind,
                    const CEmbyClient& client,
                    CFileItemList& items);

//! \brief Tell the server whether the user counts an item among their favourites.
bool SetFavourite(const CEmbyClient& client, const std::string& itemId, bool favourite);

//! \brief Have the server leave an item out of what to go on watching, until it is played again.
bool HideFromResume(const CEmbyClient& client, const std::string& itemId);

/*!
 * \brief Tell the server whether the user has watched an item.
 *
 * A series or a season stands for all of its episodes. Where the user stopped watching is
 * forgotten either way.
 */
bool SetPlayed(const CEmbyClient& client, const std::string& itemId, bool played);

} // namespace KODI::EMBY
