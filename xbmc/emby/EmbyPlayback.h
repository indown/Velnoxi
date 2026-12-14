/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "interfaces/IAnnouncer.h"
#include "threads/CriticalSection.h"
#include "threads/Event.h"
#include "threads/Thread.h"
#include "utils/Variant.h"

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class CBookmark;
class CFileItem;
class CVideoSettings;

namespace KODI::EMBY
{

class CEmbyClient;
class CEmbyService;

/*!
 * \brief Describe an item of which only the path is known.
 *
 * The description holds where the user stopped watching, which is asked for before an item is
 * played from its path alone.
 */
bool LoadDetails(const CEmbyClient& client, CFileItem& item);

//! \brief The same, on the server that the path names.
bool LoadDetails(CFileItem& item);

/*!
 * \brief Get an item ready to be played.
 *
 * Fills in where the player reads the video from, the external subtitles, the sound and the
 * subtitles to start with, and the playback session that progress is reported under. The
 * version, the sound and the subtitles are those its path asks for, else those the server
 * prefers for the user. An item that is only a path is described as well.
 */
bool PrepareForPlayback(const CEmbyClient& client, CFileItem& item);

/*!
 * \brief Have the player start an item that PrepareForPlayback() got ready with the sound and
 * the subtitles chosen for it. Settings of other items are left as they are.
 */
void SelectStreams(const CFileItem& item, CVideoSettings& settings);

//! \brief How far playback has got, and with which streams as the player numbers them.
struct PlaybackState
{
  double seconds{0.0};
  bool paused{false};
  std::optional<int> audioStream{std::nullopt};
  std::optional<int> subtitleStream{std::nullopt}; //!< -1 while no subtitles show
};

/*!
 * \brief What a server is told about an item that PrepareForPlayback() got ready.
 * \param event why it is told now, empty at the start and at the end of playback
 */
CVariant MakePlaybackReport(const CFileItem& item,
                            const PlaybackState& state,
                            std::string_view event);

/*!
 * \brief Tell the server where playback of one of its items ended.
 * \return true if the item is a server's: where it stopped is kept there and nowhere else, so
 * that every device resumes from the same place
 */
bool OnPlayerCloseFile(const CFileItem& file, const CBookmark& bookmark);

//! \brief Keeps servers up to date on what is played and how far it got.
class CEmbyPlaybackReporter : public ANNOUNCEMENT::IAnnouncer, private CThread
{
public:
  explicit CEmbyPlaybackReporter(CEmbyService& service);
  ~CEmbyPlaybackReporter() override;

  void Announce(ANNOUNCEMENT::AnnouncementFlag flag,
                const std::string& sender,
                const std::string& message,
                const CVariant& data) override;

  void OnPlaybackEnded(const CFileItem& file, double seconds);

private:
  struct Report
  {
    std::string serverId;
    std::string path;
    CVariant body;
  };

  void Process() override;
  void Queue(const CFileItem& item, const std::string& path, CVariant body);
  void QueueProgress(std::string_view event, std::optional<bool> subtitlesOn = std::nullopt);
  void SendQueued();

  CEmbyService& m_service;
  CCriticalSection m_lock;
  CEvent m_wake;
  std::deque<Report> m_queue;
  std::shared_ptr<const CFileItem> m_playing;
};

} // namespace KODI::EMBY
