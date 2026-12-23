/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyPlayback.h"

#include "EmbyClient.h"
#include "EmbyItems.h"
#include "EmbyService.h"
#include "FileItem.h"
#include "FileItemList.h"
#include "PlayListPlayer.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "application/Application.h"
#include "application/ApplicationComponents.h"
#include "application/ApplicationPlayer.h"
#include "cores/VideoSettings.h"
#include "input/actions/ActionIDs.h"
#include "interfaces/AnnouncementManager.h"
#include "media/MediaType.h"
#include "messaging/ApplicationMessenger.h"
#include "playlists/PlayList.h"
#include "utils/StringUtils.h"
#include "utils/URIUtils.h"
#include "utils/log.h"
#include "video/Bookmark.h"
#include "video/VideoInfoTag.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>
#include <utility>

using namespace KODI::EMBY;
using namespace std::chrono_literals;

namespace
{
constexpr std::chrono::milliseconds PROGRESS_INTERVAL{10s};
constexpr std::chrono::milliseconds FOREVER{-1};

// How often the position is compared with the marked parts of what plays
constexpr std::chrono::milliseconds WATCH_INTERVAL{500ms};

// How long skipping an intro is on offer: after that the key it takes is free again
constexpr std::chrono::seconds INTRO_OFFER{10};

constexpr const char* STOPPED_PATH{"/Sessions/Playing/Stopped"};

// Tie a playing item to its playback session on the server
constexpr const char* PROPERTY_PLAY_SESSION{"emby.playsessionid"};
constexpr const char* PROPERTY_MEDIA_SOURCE{"emby.mediasourceid"};

// How the video gets here, in the words of the API: from the server, or past it
constexpr const char* PROPERTY_PLAY_METHOD{"emby.playmethod"};
constexpr const char* FROM_SERVER{"DirectStream"};
constexpr const char* FROM_ELSEWHERE{"DirectPlay"};

// The indexes the server gives the streams of a kind, in the order the player numbers them
constexpr const char* PROPERTY_AUDIO_STREAMS{"emby.audiostreams"};
constexpr const char* PROPERTY_SUBTITLE_STREAMS{"emby.subtitlestreams"};

// What to start with, as the player numbers it; no subtitles is -1
constexpr const char* PROPERTY_FIRST_AUDIO{"emby.firstaudio"};
constexpr const char* PROPERTY_FIRST_SUBTITLE{"emby.firstsubtitle"};

// The marked parts, in seconds
constexpr const char* PROPERTY_INTRO_START{"emby.introstart"};
constexpr const char* PROPERTY_INTRO_END{"emby.introend"};
constexpr const char* PROPERTY_CREDITS_START{"emby.creditsstart"};

// Where a stream the server knows by an index is in the order the player numbers them
std::optional<int> FindStream(const CVariant& indexes, int64_t index)
{
  for (unsigned int i = 0; i < indexes.size(); ++i)
  {
    if (indexes[i].asInteger() == index)
      return static_cast<int>(i);
  }
  return std::nullopt;
}

PlaybackState GetPlaybackState(std::optional<bool> subtitlesOn = std::nullopt)
{
  const auto appPlayer{CServiceBroker::GetAppComponents().GetComponent<CApplicationPlayer>()};
  return {.seconds = g_application.GetTime(),
          .paused = appPlayer->IsPausedPlayback(),
          .audioStream = appPlayer->GetAudioStream(),
          .subtitleStream =
              subtitlesOn.value_or(appPlayer->GetSubtitleVisible()) ? appPlayer->GetSubtitle() : -1};
}
} // namespace

bool KODI::EMBY::LoadDetails(const CEmbyClient& client, CFileItem& item)
{
  std::string serverId;
  std::string itemId;
  if (!ParseItemPath(item.GetPath(), serverId, itemId))
    return false;

  CVariant dto;
  if (client.Get("/Users/" + client.GetServer().userId + "/Items/" + itemId,
                 {{"Fields", ITEM_FIELDS}}, dto) != HTTP_OK)
    return false;
  const std::shared_ptr<CFileItem> described{CreateFileItem(dto, client)};
  if (!described || !described->HasVideoInfoTag() || described->IsFolder())
    return false;
  item.SetLabel(described->GetLabel());
  item.SetArt(described->GetArt());
  item.AppendProperties(*described);
  *item.GetVideoInfoTag() = *described->GetVideoInfoTag();
  return true;
}

bool KODI::EMBY::LoadDetails(CFileItem& item)
{
  const std::string serverId{CURL{item.GetPath()}.GetHostName()};
  const std::optional<CEmbyClient> client{CServiceBroker::GetEmbyService().GetClient(serverId)};
  return client && LoadDetails(*client, item);
}

bool KODI::EMBY::PrepareForPlayback(const CEmbyClient& client, CFileItem& item)
{
  std::string serverId;
  std::string itemId;
  if (!ParseItemPath(item.GetPath(), serverId, itemId))
    return false;
  const std::string& userId{client.GetServer().userId};

  // What a list of the server made is described. Anything else is not, not even when the video
  // library has seen the file before and says the little it knows about it.
  if (!item.HasProperty("emby.id") && !LoadDetails(client, item))
    return false;

  CVariant info;
  if (client.Post("/Items/" + itemId + "/PlaybackInfo", {{"UserId", userId}}, CVariant{}, info) !=
      HTTP_OK)
    return false;

  // An item the video library has seen before can come with the path that was asked for as the
  // one to play from, and with its own cut down to what the library knows it by.
  std::string askedFor{item.GetDynPath()};
  if (std::string server, id; !ParseItemPath(askedFor, server, id))
    askedFor = item.GetPath();
  const PlaybackChoices choices{GetPlaybackChoices(askedFor)};
  const CVariant* version{FindVersion(info["MediaSources"], choices.sourceId)};
  if (!version)
  {
    CLog::Log(LOGERROR, "Emby: item {} has nothing to play", itemId);
    return false;
  }
  const CVariant& source{*version};
  const std::string sourceId{source["Id"].asString()};

  // The static stream is the file as the server has it: nothing is converted on the way
  std::string container{source["Container"].asString()};
  container.erase(std::min(container.find(','), container.size()));
  CURL stream{client.GetUrlWithToken(
      StringUtils::Format("/Videos/{}/stream{}{}", itemId, container.empty() ? "" : ".", container),
      {{"static", "true"}, {"MediaSourceId", sourceId}})};
  item.SetProperty(PROPERTY_PLAY_METHOD, FROM_SERVER);

  // A version that is an address elsewhere is read from there: the server would only pass it on
  if (source["Protocol"].asString() == "Http" && source["IsRemote"].asBoolean())
  {
    stream = CURL{source["Path"].asString()};
    const CVariant& headers{source["RequiredHttpHeaders"]};
    for (auto it = headers.begin_map(); it != headers.end_map(); ++it)
      stream.SetProtocolOption(it->first, it->second.asString());
    item.SetProperty(PROPERTY_PLAY_METHOD, FROM_ELSEWHERE);
  }

  // What stands in front of a server may answer with a redirect to where the file really is,
  // which is often an address that stops working while the video is still being watched
  stream.SetProtocolOption("reuse-redirect", "false");
  item.SetDynPath(stream.Get());

  item.SetProperty(PROPERTY_PLAY_SESSION, info["PlaySessionId"].asString());
  item.SetProperty(PROPERTY_MEDIA_SOURCE, sourceId);

  // The server knows the subtitle files next to the video; there is no folder to look in
  item.SetProperty("no-ext-subs-scan", true);
  std::string videoName{URIUtils::GetFileName(item.GetDynPath())};
  URIUtils::RemoveExtension(videoName);

  // The player numbers the streams of a kind in the order it learns of them: the subtitle files
  // it is handed come before what it then finds inside the video.
  CVariant audio{CVariant::VariantTypeArray};
  CVariant subtitles{CVariant::VariantTypeArray};
  CVariant insideVideo{CVariant::VariantTypeArray};
  const CVariant& streams{source["MediaStreams"]};
  for (auto it = streams.begin_array(); it != streams.end_array(); ++it)
  {
    const CVariant& stream{*it};
    const std::string type{stream["Type"].asString()};
    const bool external{stream["IsExternal"].asBoolean()};
    const int64_t index{stream["Index"].asInteger()};
    if (type == "Audio" && !external)
      audio.push_back(index);
    else if (type == "Subtitle" && !external)
      insideVideo.push_back(index);
    else if (type == "Subtitle")
    {
      subtitles.push_back(index);
      item.SetProperty(StringUtils::Format("subtitle:{}", subtitles.size()),
                       GetSubtitlePath(serverId, itemId, sourceId, stream, videoName));
    }
  }
  for (auto it = insideVideo.begin_array(); it != insideVideo.end_array(); ++it)
    subtitles.push_back(*it);

  const int64_t firstAudio{choices.audioIndex ? *choices.audioIndex
                                              : source["DefaultAudioStreamIndex"].asInteger(-1)};
  if (const std::optional<int> stream{FindStream(audio, firstAudio)})
    item.SetProperty(PROPERTY_FIRST_AUDIO, *stream);
  const int64_t firstSubtitle{choices.subtitleIndex
                                  ? *choices.subtitleIndex
                                  : source["DefaultSubtitleStreamIndex"].asInteger(-1)};
  item.SetProperty(PROPERTY_FIRST_SUBTITLE, FindStream(subtitles, firstSubtitle).value_or(-1));

  item.SetProperty(PROPERTY_AUDIO_STREAMS, audio);
  item.SetProperty(PROPERTY_SUBTITLE_STREAMS, subtitles);

  const Segments segments{GetSegments(source["Chapters"])};
  item.SetProperty(PROPERTY_INTRO_START, segments.introStart);
  item.SetProperty(PROPERTY_INTRO_END, segments.introEnd);
  item.SetProperty(PROPERTY_CREDITS_START, segments.creditsStart);
  return true;
}

Segments KODI::EMBY::GetPlaybackSegments(const CFileItem& item)
{
  return {.introStart = item.GetProperty(PROPERTY_INTRO_START).asDouble(-1.0),
          .introEnd = item.GetProperty(PROPERTY_INTRO_END).asDouble(-1.0),
          .creditsStart = item.GetProperty(PROPERTY_CREDITS_START).asDouble(-1.0)};
}

PlaybackPreferences KODI::EMBY::GetPlaybackPreferences(const CEmbyClient& client)
{
  PlaybackPreferences preferences;
  CVariant user;
  if (client.Get("/Users/" + client.GetServer().userId, {}, user) != HTTP_OK)
    return preferences;

  const CVariant& configuration{user["Configuration"]};
  const std::string introSkip{configuration["IntroSkipMode"].asString()};
  if (introSkip == "AutoSkip")
    preferences.introSkip = PlaybackPreferences::IntroSkip::AUTOMATIC;
  else if (introSkip == "None")
    preferences.introSkip = PlaybackPreferences::IntroSkip::NEVER;
  preferences.playNextEpisode = configuration["EnableNextEpisodeAutoPlay"].asBoolean(true);
  return preferences;
}

std::shared_ptr<CFileItem> KODI::EMBY::GetNextEpisode(const CEmbyClient& client,
                                                      const CFileItem& episode)
{
  std::string serverId;
  std::string itemId;
  const std::string seriesId{episode.GetProperty("emby.seriesid").asString()};
  if (seriesId.empty() || !ParseItemPath(episode.GetPath(), serverId, itemId))
    return nullptr;

  CVariant result;
  if (client.Get("/Shows/" + seriesId + "/Episodes",
                 {{"UserId", client.GetServer().userId},
                  {"StartItemId", itemId},
                  {"Limit", "2"},
                  {"Fields", ITEM_FIELDS},
                  {"EnableImageTypes", "Primary,Backdrop,Thumb,Logo,Banner"},
                  {"ImageTypeLimit", "1"}},
                 result) != HTTP_OK)
    return nullptr;

  // the episodes of the series from this one on
  const CVariant& episodes{result["Items"]};
  if (episodes.size() < 2 || episodes[0]["Id"].asString() != itemId)
    return nullptr;
  return CreateFileItem(episodes[1], client);
}

bool KODI::EMBY::OnFullScreenVideoAction(int actionId)
{
  CEmbyPlaybackReporter& reporter{CServiceBroker::GetEmbyService().GetPlaybackReporter()};
  switch (actionId)
  {
    case ACTION_SHOW_OSD:
    case ACTION_SELECT_ITEM:
      return reporter.TakeOffer();
    case ACTION_SHOW_GUI:
    case ACTION_NAV_BACK:
    case ACTION_PREVIOUS_MENU:
      if (reporter.DismissOffer())
        return true;
      // Kodi would show the page again and let the video play on behind it, and the pages for
      // what a server has show nothing of a video that plays.
      if (!g_application.CurrentFileItem().HasProperty(PROPERTY_PLAY_SESSION))
        return false;
      CServiceBroker::GetAppMessenger()->PostMsg(TMSG_MEDIA_STOP);
      return true;
    default:
      return false;
  }
}

void KODI::EMBY::SelectStreams(const CFileItem& item, CVideoSettings& settings)
{
  if (!item.HasProperty(PROPERTY_FIRST_SUBTITLE))
    return;

  if (item.HasProperty(PROPERTY_FIRST_AUDIO))
    settings.m_AudioStream = item.GetProperty(PROPERTY_FIRST_AUDIO).asInteger32();

  const int subtitle{item.GetProperty(PROPERTY_FIRST_SUBTITLE).asInteger32()};
  settings.m_SubtitleOn = subtitle >= 0;
  if (subtitle >= 0)
    settings.m_SubtitleStream = subtitle;

  // this is what was chosen for this video, which the player then does not second-guess
  settings.m_isDefaultVideoSettings = false;
}

CVariant KODI::EMBY::MakePlaybackReport(const CFileItem& item,
                                        const PlaybackState& state,
                                        std::string_view event)
{
  std::string serverId;
  std::string itemId;
  ParseItemPath(item.GetPath(), serverId, itemId);

  CVariant report{CVariant::VariantTypeObject};
  report["ItemId"] = itemId;
  report["MediaSourceId"] = item.GetProperty(PROPERTY_MEDIA_SOURCE).asString();
  report["PlaySessionId"] = item.GetProperty(PROPERTY_PLAY_SESSION).asString();
  report["PositionTicks"] = static_cast<int64_t>(state.seconds * TICKS_PER_SECOND);
  report["IsPaused"] = state.paused;
  report["CanSeek"] = true;
  report["PlayMethod"] = item.GetProperty(PROPERTY_PLAY_METHOD).asString(FROM_SERVER);
  if (!event.empty())
    report["EventName"] = std::string{event};

  // The server keeps these for the next time the item is played, on any device
  const auto getIndex = [&item](const char* property, int stream) -> CVariant
  {
    const CVariant& indexes{item.GetProperty(property)};
    return stream >= 0 && static_cast<unsigned int>(stream) < indexes.size() ? indexes[stream]
                                                                              : CVariant{};
  };
  if (state.audioStream)
  {
    if (const CVariant index{getIndex(PROPERTY_AUDIO_STREAMS, *state.audioStream)};
        !index.isNull())
      report["AudioStreamIndex"] = index;
  }
  if (state.subtitleStream == -1)
    report["SubtitleStreamIndex"] = -1;
  else if (state.subtitleStream)
  {
    if (const CVariant index{getIndex(PROPERTY_SUBTITLE_STREAMS, *state.subtitleStream)};
        !index.isNull())
      report["SubtitleStreamIndex"] = index;
  }
  return report;
}

bool KODI::EMBY::OnPlayerCloseFile(const CFileItem& file, const CBookmark& bookmark)
{
  if (!file.HasProperty(PROPERTY_PLAY_SESSION))
    return false;

  CServiceBroker::GetEmbyService().GetPlaybackReporter().OnPlaybackEnded(file,
                                                                         bookmark.timeInSeconds);
  return true;
}

CEmbyPlaybackReporter::CEmbyPlaybackReporter(CEmbyService& service)
  : CThread("EmbyPlayback"),
    m_service(service)
{
  CServiceBroker::GetAnnouncementManager()->AddAnnouncer(this, ANNOUNCEMENT::Player);
  Create();
}

CEmbyPlaybackReporter::~CEmbyPlaybackReporter()
{
  CServiceBroker::GetAnnouncementManager()->RemoveAnnouncer(this);
  StopThread();
}

void CEmbyPlaybackReporter::Announce(ANNOUNCEMENT::AnnouncementFlag flag,
                                     const std::string& sender,
                                     const std::string& message,
                                     const CVariant& data)
{
  if (message == "OnAVStart")
  {
    const std::shared_ptr<const CFileItem> item{g_application.CurrentFileItemPtr()};
    const auto appPlayer{CServiceBroker::GetAppComponents().GetComponent<CApplicationPlayer>()};
    // the announcement can arrive after playback has already been closed again
    if (!item || !item->HasProperty(PROPERTY_PLAY_SESSION) || !appPlayer->IsPlaying())
      return;
    {
      std::unique_lock lock(m_lock);
      m_playing = item;
      m_lookAhead = true;
      m_segments = GetPlaybackSegments(*item);
      m_preferences = {};
      m_introSkipped = false;
      m_segment = Segment::NONE;
      m_offer = Offer::NONE;
    }
    Queue(*item, "/Sessions/Playing", MakePlaybackReport(*item, GetPlaybackState(), ""));
  }
  else if (message == "OnPause")
    QueueProgress("Pause");
  else if (message == "OnResume")
    QueueProgress("Unpause");
  else if (message == "OnSeek")
    QueueProgress("TimeUpdate");
  else if (message == "OnPropertyChanged")
  {
    // The player says so the moment it is asked to, before it has done it
    const CVariant& property{data["property"]};
    if (property.isMember("subtitleenabled"))
      QueueProgress("SubtitleTrackChange", property["subtitleenabled"].asBoolean());
    else if (property.isMember("currentsubtitle"))
      QueueProgress("SubtitleTrackChange");
    else if (property.isMember("currentaudiostream"))
      QueueProgress("AudioTrackChange");
  }
}

void CEmbyPlaybackReporter::OnPlaybackEnded(const CFileItem& file, double seconds)
{
  bool started;
  {
    std::unique_lock lock(m_lock);
    // the server was only told of playback that got as far as showing a picture
    started = m_playing && m_playing->GetProperty(PROPERTY_PLAY_SESSION).asString() ==
                               file.GetProperty(PROPERTY_PLAY_SESSION).asString();
    if (started)
    {
      m_playing.reset();
      m_segment = Segment::NONE;
      m_offer = Offer::NONE;
    }
  }
  if (started)
  {
    PublishOffer();
    Queue(file, STOPPED_PATH, MakePlaybackReport(file, {.seconds = seconds}, ""));
  }
}

bool CEmbyPlaybackReporter::TakeOffer()
{
  Segment segment;
  {
    std::unique_lock lock(m_lock);
    if (m_offer == Offer::NONE)
      return false;
    segment = m_segment;
  }
  return Leave(segment);
}

bool CEmbyPlaybackReporter::DismissOffer()
{
  {
    std::unique_lock lock(m_lock);
    if (m_offer == Offer::NONE)
      return false;
    m_offer = Offer::NONE;
  }
  PublishOffer();
  return true;
}

bool CEmbyPlaybackReporter::SkipSegment()
{
  Segment segment;
  {
    std::unique_lock lock(m_lock);
    segment = m_segment;
  }
  return Leave(segment);
}

bool CEmbyPlaybackReporter::Leave(Segment segment)
{
  double introEnd;
  {
    std::unique_lock lock(m_lock);
    m_offer = Offer::NONE;
    introEnd = m_segments.introEnd;
  }
  PublishOffer();

  if (segment == Segment::INTRO)
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_MEDIA_SEEK_TIME,
                                               static_cast<int64_t>(introEnd * 1000.0));
  else if (segment == Segment::CREDITS)
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_PLAYLISTPLAYER_NEXT);
  return segment != Segment::NONE;
}

void CEmbyPlaybackReporter::Process()
{
  auto lastProgress{std::chrono::steady_clock::now()};
  while (!m_bStop)
  {
    std::shared_ptr<const CFileItem> playing;
    {
      std::unique_lock lock(m_lock);
      playing = m_playing;
    }
    AbortableWait(m_wake, playing ? WATCH_INTERVAL : FOREVER);
    SendQueued();

    bool lookAhead;
    {
      std::unique_lock lock(m_lock);
      playing = m_playing;
      lookAhead = std::exchange(m_lookAhead, false);
    }
    if (!playing)
      continue;

    const auto now{std::chrono::steady_clock::now()};
    if (lookAhead)
    {
      LookAhead(playing);
      lastProgress = now;
    }
    UpdateOffer();
    if (now - lastProgress >= PROGRESS_INTERVAL)
    {
      lastProgress = now;
      QueueProgress("TimeUpdate");
      SendQueued();
    }
  }

  // where playback ended must reach the server even when the application is closing
  SendQueued();
}

void CEmbyPlaybackReporter::LookAhead(const std::shared_ptr<const CFileItem>& playing)
{
  const std::string serverId{CURL{playing->GetPath()}.GetHostName()};
  const std::optional<CEmbyClient> client{m_service.GetClient(serverId)};
  if (!client)
    return;

  const PlaybackPreferences preferences{GetPlaybackPreferences(*client)};
  {
    std::unique_lock lock(m_lock);
    if (m_playing != playing)
      return;
    m_preferences = preferences;
  }

  // Only what plays as the last of the queue is followed by something that was not asked for
  const PLAYLIST::CPlayListPlayer& queue{CServiceBroker::GetPlaylistPlayer()};
  if (!preferences.playNextEpisode || queue.GetCurrentPlaylist() != PLAYLIST::Id::TYPE_VIDEO ||
      queue.GetCurrentItemIdx() + 1 != queue.GetPlaylist(PLAYLIST::Id::TYPE_VIDEO).size())
    return;

  const std::shared_ptr<CFileItem> next{GetNextEpisode(*client, *playing)};
  {
    std::unique_lock lock(m_lock);
    if (!next || m_playing != playing)
      return;
  }
  auto* items{new CFileItemList};
  items->Add(next);
  CServiceBroker::GetAppMessenger()->PostMsg(TMSG_PLAYLISTPLAYER_ADD,
                                             static_cast<int>(PLAYLIST::Id::TYPE_VIDEO), -1, items);
}

void CEmbyPlaybackReporter::UpdateOffer()
{
  const double position{g_application.GetTime()};
  const double duration{g_application.GetTotalTime()};

  // Credits are of interest for what comes after them: the next episode, once it is queued
  const PLAYLIST::CPlayListPlayer& queue{CServiceBroker::GetPlaylistPlayer()};
  const bool hasNext{queue.GetCurrentPlaylist() == PLAYLIST::Id::TYPE_VIDEO &&
                     queue.GetCurrentItemIdx() + 1 <
                         queue.GetPlaylist(PLAYLIST::Id::TYPE_VIDEO).size()};

  std::optional<double> skipTo;
  bool changed;
  {
    std::unique_lock lock(m_lock);
    if (!m_playing)
      return;
    const Segment segmentBefore{m_segment};
    const Offer offerBefore{m_offer};

    Segment segment{FindSegment(m_segments, position, duration)};
    if (segment == Segment::INTRO &&
        m_preferences.introSkip == PlaybackPreferences::IntroSkip::NEVER)
      segment = Segment::NONE;
    if (segment == Segment::CREDITS &&
        (!hasNext || !m_playing->HasVideoInfoTag() ||
         m_playing->GetVideoInfoTag()->m_type != MediaTypeEpisode))
      segment = Segment::NONE;

    const auto now{std::chrono::steady_clock::now()};
    if (segment != m_segment)
    {
      m_segment = segment;
      m_offer = Offer::NONE;
      if (segment == Segment::CREDITS)
        m_offer = Offer::NEXT;
      else if (segment == Segment::INTRO)
      {
        // an intro is skipped unasked once; who then goes back into it wants to see it
        if (m_preferences.introSkip == PlaybackPreferences::IntroSkip::AUTOMATIC &&
            !m_introSkipped)
          skipTo = m_segments.introEnd;
        else
        {
          m_offer = Offer::INTRO;
          m_offerEnd = now + INTRO_OFFER;
        }
        m_introSkipped = true;
      }
    }
    else if (m_offer == Offer::INTRO && now >= m_offerEnd)
      m_offer = Offer::NONE;
    changed = m_segment != segmentBefore || m_offer != offerBefore;
  }

  if (changed)
    PublishOffer();
  if (skipTo)
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_MEDIA_SEEK_TIME,
                                               static_cast<int64_t>(*skipTo * 1000.0));
}

void CEmbyPlaybackReporter::PublishOffer()
{
  Segment segment;
  Offer offer;
  {
    std::unique_lock lock(m_lock);
    segment = m_segment;
    offer = m_offer;
  }
  m_service.Publish("emby.segment", segment == Segment::INTRO     ? "intro"
                                    : segment == Segment::CREDITS ? "credits"
                                                                  : "");
  m_service.Publish("emby.offer", offer == Offer::INTRO  ? "intro"
                                  : offer == Offer::NEXT ? "next"
                                                         : "");
}

void CEmbyPlaybackReporter::Queue(const CFileItem& item, const std::string& path, CVariant body)
{
  std::string serverId;
  std::string itemId;
  if (!ParseItemPath(item.GetPath(), serverId, itemId))
    return;
  {
    std::unique_lock lock(m_lock);
    m_queue.emplace_back(Report{std::move(serverId), path, std::move(body)});
  }
  m_wake.Set();
}

void CEmbyPlaybackReporter::QueueProgress(std::string_view event,
                                          std::optional<bool> subtitlesOn /* = std::nullopt */)
{
  std::shared_ptr<const CFileItem> playing;
  {
    std::unique_lock lock(m_lock);
    playing = m_playing;
  }
  if (!playing)
    return;

  Queue(*playing, "/Sessions/Playing/Progress",
        MakePlaybackReport(*playing, GetPlaybackState(subtitlesOn), event));
}

void CEmbyPlaybackReporter::SendQueued()
{
  while (true)
  {
    Report report;
    {
      std::unique_lock lock(m_lock);
      if (m_queue.empty())
        return;
      report = std::move(m_queue.front());
      m_queue.pop_front();
    }
    if (const auto client{m_service.GetClient(report.serverId)})
      client->Post(report.path, {}, report.body);

    // only now does the server know the new resume point
    if (report.path == STOPPED_PATH)
      m_service.NotifyChanged(report.body["ItemId"].asString());
  }
}
