/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "EmbySegments.h"
#include "interfaces/IAnnouncer.h"
#include "threads/CriticalSection.h"
#include "threads/Event.h"
#include "threads/Thread.h"
#include "utils/Variant.h"

#include <chrono>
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

//! \brief The marked parts of an item that PrepareForPlayback() got ready.
Segments GetPlaybackSegments(const CFileItem& item);

//! \brief How the user has the server remember that playback should go on by itself.
struct PlaybackPreferences
{
  enum class IntroSkip
  {
    BUTTON, //!< offer to skip an intro
    AUTOMATIC, //!< skip it without asking
    NEVER,
  };

  IntroSkip introSkip{IntroSkip::BUTTON};
  bool playNextEpisode{true};
};

//! \brief Ask the server for them; what it does not say is as it has it for a new user.
PlaybackPreferences GetPlaybackPreferences(const CEmbyClient& client);

/*!
 * \brief The episode that follows an episode in its series.
 * \return null after the last one, and for what is no episode of a series
 */
std::shared_ptr<CFileItem> GetNextEpisode(const CEmbyClient& client, const CFileItem& episode);

/*!
 * \brief Let what is on offer while an item plays have a key pressed in the full-screen video,
 * and have going back from an item of a server end its playback.
 * \return true if that used the key up: it took the offer, put it away or ended playback
 */
bool OnFullScreenVideoAction(int actionId);

/*!
 * \brief Tell the server where playback of one of its items ended.
 * \return true if the item is a server's: where it stopped is kept there and nowhere else, so
 * that every device resumes from the same place
 */
bool OnPlayerCloseFile(const CFileItem& file, const CBookmark& bookmark);

/*!
 * \brief Keeps servers up to date on what is played and how far it got, and watches for what
 * the server knows about the item being played.
 *
 * An episode that plays last in the queue is followed by the next one of its series, if the
 * user has the server play on. When playback gets into a marked intro, skipping it is on offer
 * for a while, and during the credits of an episode going on to the next one is. Skins learn
 * of this from two properties of the home window: emby.segment is "intro" or "credits" while
 * playback is in such a part and else empty, emby.offer is "intro" or "next" while something is
 * on offer.
 */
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

  /*!
   * \brief Do what is on offer: skip the intro, or go on to the next episode.
   * \return false if nothing is on offer
   */
  bool TakeOffer();

  //! \brief Put what is on offer away until playback gets into such a part again.
  bool DismissOffer();

  //! \brief Leave the marked part that playback is in, whether that is on offer or not.
  bool SkipSegment();

private:
  struct Report
  {
    std::string serverId;
    std::string path;
    CVariant body;
  };

  enum class Offer
  {
    NONE,
    INTRO,
    NEXT,
  };

  void Process() override;
  void Queue(const CFileItem& item, const std::string& path, CVariant body);
  void QueueProgress(std::string_view event, std::optional<bool> subtitlesOn = std::nullopt);
  void SendQueued();
  void LookAhead(const std::shared_ptr<const CFileItem>& playing);
  void UpdateOffer();
  void PublishOffer();
  bool Leave(Segment segment);

  CEmbyService& m_service;
  CCriticalSection m_lock;
  CEvent m_wake;
  std::deque<Report> m_queue;
  std::shared_ptr<const CFileItem> m_playing;

  // What there is to the item being played, and what of it shows right now
  bool m_lookAhead{false};
  Segments m_segments;
  PlaybackPreferences m_preferences;
  bool m_introSkipped{false};
  Segment m_segment{Segment::NONE};
  Offer m_offer{Offer::NONE};
  std::chrono::steady_clock::time_point m_offerEnd;
};

} // namespace KODI::EMBY
