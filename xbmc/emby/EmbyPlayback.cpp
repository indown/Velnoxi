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
#include "ServiceBroker.h"
#include "URL.h"
#include "application/Application.h"
#include "application/ApplicationComponents.h"
#include "application/ApplicationPlayer.h"
#include "cores/VideoSettings.h"
#include "interfaces/AnnouncementManager.h"
#include "utils/StringUtils.h"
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

constexpr const char* STOPPED_PATH{"/Sessions/Playing/Stopped"};

// Tie a playing item to its playback session on the server
constexpr const char* PROPERTY_PLAY_SESSION{"emby.playsessionid"};
constexpr const char* PROPERTY_MEDIA_SOURCE{"emby.mediasourceid"};

// The indexes the server gives the streams of a kind, in the order the player numbers them
constexpr const char* PROPERTY_AUDIO_STREAMS{"emby.audiostreams"};
constexpr const char* PROPERTY_SUBTITLE_STREAMS{"emby.subtitlestreams"};

// What to start with, as the player numbers it; no subtitles is -1
constexpr const char* PROPERTY_FIRST_AUDIO{"emby.firstaudio"};
constexpr const char* PROPERTY_FIRST_SUBTITLE{"emby.firstsubtitle"};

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
  item.SetDynPath(client.GetUrlWithToken(
      StringUtils::Format("/Videos/{}/stream{}{}", itemId, container.empty() ? "" : ".", container),
      {{"static", "true"}, {"MediaSourceId", sourceId}}));

  item.SetProperty(PROPERTY_PLAY_SESSION, info["PlaySessionId"].asString());
  item.SetProperty(PROPERTY_MEDIA_SOURCE, sourceId);

  // The server knows the subtitle files next to the video; there is no folder to look in
  item.SetProperty("no-ext-subs-scan", true);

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
                       client.GetUrlWithToken(
                           StringUtils::Format("/Videos/{}/{}/Subtitles/{}/Stream.{}", itemId,
                                               sourceId, index, stream["Codec"].asString()),
                           {}));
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
  return true;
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
  report["PlayMethod"] = "DirectStream";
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
      m_playing.reset();
  }
  if (started)
    Queue(file, STOPPED_PATH, MakePlaybackReport(file, {.seconds = seconds}, ""));
}

void CEmbyPlaybackReporter::Process()
{
  while (!m_bStop)
  {
    bool playing;
    {
      std::unique_lock lock(m_lock);
      playing = m_playing != nullptr;
    }
    if (AbortableWait(m_wake, playing ? PROGRESS_INTERVAL : FOREVER) == WAIT_TIMEDOUT)
      QueueProgress("TimeUpdate");
    SendQueued();
  }

  // where playback ended must reach the server even when the application is closing
  SendQueued();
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
      m_service.NotifyChanged();
  }
}
