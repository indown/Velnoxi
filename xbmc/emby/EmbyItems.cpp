/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyItems.h"

#include "EmbyClient.h"
#include "FileItem.h"
#include "FileItemList.h"
#include "ServiceBroker.h"
#include "URL.h"
#include "XBDateTime.h"
#include "imagefiles/ImageFileURL.h"
#include "media/MediaType.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "utils/StreamDetails.h"
#include "utils/StringUtils.h"
#include "utils/UrlOptions.h"
#include "utils/Variant.h"
#include "video/Bookmark.h"
#include "video/VideoInfoTag.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <functional>
#include <map>
#include <string_view>
#include <vector>

using namespace KODI::EMBY;

namespace
{
// Libraries of these kinds hold nothing that can be shown or played here
constexpr std::array<std::string_view, 5> UNSUPPORTED_COLLECTIONS{"music", "audiobooks", "books",
                                                                  "livetv", "games"};

// Widths the server scales images down to; nothing on screen is drawn larger than this
constexpr int PRIMARY_WIDTH{600};
constexpr int BACKDROP_WIDTH{1920};
constexpr int SMALL_BACKDROP_WIDTH{960};
constexpr int LANDSCAPE_WIDTH{960};
constexpr int LOGO_WIDTH{800};
constexpr int BANNER_WIDTH{1000};
constexpr int PERSON_WIDTH{300};

// The backdrop as it shows through glass: a small copy is all a blur of this strength needs
constexpr int BLURRED_BACKDROP_WIDTH{480};
constexpr const char* BACKDROP_BLUR{"34"};

constexpr int LABEL_NONE{231};
constexpr int LABEL_UNKNOWN{13205};
constexpr int LABEL_EXTERNAL{21602};

std::string Localize(int label)
{
  return CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(label);
}

std::string GetImageUrl(const CEmbyClient& client,
                        const std::string& itemId,
                        std::string_view type,
                        const std::string& tag,
                        int maxWidth)
{
  return client.GetUrl(StringUtils::Format("/Items/{}/Images/{}", itemId, type),
                       {{"tag", tag}, {"maxWidth", std::to_string(maxWidth)}, {"quality", "90"}});
}

void SetArt(const CVariant& dto,
            const CEmbyClient& client,
            const std::string& primaryArt,
            CFileItem& item)
{
  const std::string id{dto["Id"].asString()};
  const CVariant& tags{dto["ImageTags"]};

  const auto setOwn = [&](const std::string& art, const char* type, int width)
  {
    if (tags.isMember(type))
      item.SetArt(art, GetImageUrl(client, id, type, tags[type].asString(), width));
  };
  setOwn(primaryArt, "Primary", PRIMARY_WIDTH);
  setOwn("landscape", "Thumb", LANDSCAPE_WIDTH);
  setOwn("clearlogo", "Logo", LOGO_WIDTH);
  setOwn("banner", "Banner", BANNER_WIDTH);
  if (primaryArt != "thumb")
    item.SetArtFallback("thumb", primaryArt);

  // seasons and episodes borrow what they lack from their series
  const bool ownBackdrop{dto["BackdropImageTags"].size() > 0};
  const CVariant& backdropTags{ownBackdrop ? dto["BackdropImageTags"]
                                           : dto["ParentBackdropImageTags"]};
  if (backdropTags.size() > 0)
  {
    const std::string backdropId{ownBackdrop ? id : dto["ParentBackdropItemId"].asString()};
    const std::string tag{backdropTags[0].asString()};
    item.SetArt("fanart", GetImageUrl(client, backdropId, "Backdrop", tag, BACKDROP_WIDTH));
    item.SetArt("fanartsmall",
                GetImageUrl(client, backdropId, "Backdrop", tag, SMALL_BACKDROP_WIDTH));

    IMAGE_FILES::CImageFileURL blurred{IMAGE_FILES::CImageFileURL::FromFile(
        GetImageUrl(client, backdropId, "Backdrop", tag, BLURRED_BACKDROP_WIDTH))};
    blurred.AddOption("blur", BACKDROP_BLUR);
    item.SetArt("fanartblur", blurred.ToString());
  }

  const auto setSeries = [&](const std::string& art, const char* idKey, const char* tagKey,
                             const char* type, int width)
  {
    if (dto.isMember(tagKey))
      item.SetArt(art,
                  GetImageUrl(client, dto[idKey].asString(), type, dto[tagKey].asString(), width));
  };
  setSeries("tvshow.poster", "SeriesId", "SeriesPrimaryImageTag", "Primary", PRIMARY_WIDTH);
  setSeries("tvshow.clearlogo", "ParentLogoItemId", "ParentLogoImageTag", "Logo", LOGO_WIDTH);
  setSeries("tvshow.landscape", "ParentThumbItemId", "ParentThumbImageTag", "Thumb",
            LANDSCAPE_WIDTH);
}

std::string GetHdrType(const std::string& extendedVideoType)
{
  if (extendedVideoType == "DolbyVision")
    return "dolbyvision";
  if (extendedVideoType == "Hdr10Plus")
    return "hdr10plus";
  if (extendedVideoType == "Hdr10")
    return "hdr10";
  if (extendedVideoType == "HyperLogGamma")
    return "hlg";
  return "";
}

void SetStreamDetails(const CVariant& streams, int duration, CVideoInfoTag& tag)
{
  for (auto it = streams.begin_array(); it != streams.end_array(); ++it)
  {
    const CVariant& stream{*it};
    const std::string type{stream["Type"].asString()};
    if (type == "Video")
    {
      auto* video{new CStreamDetailVideo()};
      video->m_strCodec = stream["Codec"].asString();
      video->m_iWidth = stream["Width"].asInteger32();
      video->m_iHeight = stream["Height"].asInteger32();
      if (video->m_iHeight > 0)
        video->m_fAspect = static_cast<float>(video->m_iWidth) / video->m_iHeight;
      video->m_iDuration = duration;
      video->m_strHdrType = GetHdrType(stream["ExtendedVideoType"].asString());
      tag.m_streamDetails.AddStream(video);
    }
    else if (type == "Audio")
    {
      auto* audio{new CStreamDetailAudio()};
      audio->m_strCodec = stream["Codec"].asString();
      audio->m_iChannels = stream["Channels"].asInteger32(-1);
      audio->m_strLanguage = stream["Language"].asString();
      tag.m_streamDetails.AddStream(audio);
    }
    else if (type == "Subtitle")
    {
      auto* subtitle{new CStreamDetailSubtitle()};
      subtitle->m_strLanguage = stream["Language"].asString();
      tag.m_streamDetails.AddStream(subtitle);
    }
  }
  tag.m_streamDetails.DetermineBestStreams();
}

std::string GetResolutionLabel(int width, int height)
{
  if (width >= 7600)
    return "8K";
  if (width >= 3800 || height >= 2100)
    return "4K";
  if (width >= 1900 || height >= 1060)
    return "1080p";
  if (width >= 1260 || height >= 700)
    return "720p";
  return height > 0 ? StringUtils::Format("{}p", height) : "";
}

std::string GetHdrLabel(const std::string& extendedVideoType)
{
  if (extendedVideoType == "DolbyVision")
    return "Dolby Vision";
  if (extendedVideoType == "Hdr10Plus")
    return "HDR10+";
  if (extendedVideoType == "Hdr10")
    return "HDR10";
  if (extendedVideoType == "HyperLogGamma")
    return "HLG";
  return "";
}

std::string GetAudioLabel(const CVariant& stream)
{
  static const std::map<std::string, std::string, std::less<>> NAMES{
      {"aac", "AAC"},       {"ac3", "Dolby Digital"}, {"eac3", "Dolby Digital+"},
      {"truehd", "TrueHD"}, {"dts", "DTS"},           {"flac", "FLAC"},
      {"mp3", "MP3"},       {"opus", "Opus"},         {"vorbis", "Vorbis"}};

  const std::string codec{stream["Codec"].asString()};
  const std::string profile{stream["Profile"].asString()};
  const auto name{NAMES.find(codec)};
  std::string label{name == NAMES.end() ? StringUtils::ToUpper(codec) : name->second};
  if (codec == "dts" && profile.find("MA") != std::string::npos)
    label = "DTS-HD MA";
  if (profile.find("Atmos") != std::string::npos)
    label += " Atmos";

  std::string layout{stream["ChannelLayout"].asString()};
  if (layout == "stereo")
    layout = "2.0";
  else if (layout == "mono")
    layout = "1.0";
  return layout.empty() ? label : label + " " + layout;
}

bool IsOfKind(const CVariant& stream, StreamKind kind)
{
  // sound in a file of its own is not something the player is given
  return kind == StreamKind::AUDIO
             ? stream["Type"].asString() == "Audio" && !stream["IsExternal"].asBoolean()
             : stream["Type"].asString() == "Subtitle";
}

// The stream of a kind that the server has play unless another is asked for, null if none
const CVariant* FindDefaultStream(const CVariant& source, StreamKind kind)
{
  const CVariant& index{source[kind == StreamKind::AUDIO ? "DefaultAudioStreamIndex"
                                                         : "DefaultSubtitleStreamIndex"]};
  if (!index.isInteger())
    return nullptr;

  const CVariant& streams{source["MediaStreams"]};
  for (auto it = streams.begin_array(); it != streams.end_array(); ++it)
  {
    if (IsOfKind(*it, kind) && (*it)["Index"].asInteger() == index.asInteger())
      return &*it;
  }
  return nullptr;
}

// Short technical labels of the picture, of the sound that plays by default and of the subtitles
void SetStreamLabels(const CVariant& streams, CFileItem& item, const CVariant* audio = nullptr)
{
  const CVariant* video{nullptr};
  const bool audioKnown{audio != nullptr};
  std::vector<std::string> subtitles;
  for (auto it = streams.begin_array(); it != streams.end_array(); ++it)
  {
    const CVariant& stream{*it};
    const std::string type{stream["Type"].asString()};
    if (type == "Video" && !video)
      video = &stream;
    else if (type == "Audio" && !audioKnown &&
             (!audio || (!(*audio)["IsDefault"].asBoolean() && stream["IsDefault"].asBoolean())))
      audio = &stream;
    else if (type == "Subtitle")
    {
      const std::string language{stream["DisplayLanguage"].asString()};
      if (!language.empty() && std::ranges::find(subtitles, language) == subtitles.end())
        subtitles.emplace_back(language);
    }
  }

  if (video)
  {
    item.SetProperty("emby.video", GetResolutionLabel((*video)["Width"].asInteger32(),
                                                      (*video)["Height"].asInteger32()));
    item.SetProperty("emby.hdr", GetHdrLabel((*video)["ExtendedVideoType"].asString()));
  }
  if (audio)
  {
    item.SetProperty("emby.audio", GetAudioLabel(*audio));
    item.SetProperty("emby.audiolanguage", (*audio)["DisplayLanguage"].asString());
  }
  if (!subtitles.empty())
    item.SetProperty("emby.subtitles", StringUtils::Join(subtitles, " / "));
}

std::string GetSubtitleFormat(const CVariant& stream)
{
  static const std::map<std::string, std::string, std::less<>> NAMES{
      {"subrip", "SRT"},    {"pgssub", "PGS"},   {"hdmv_pgs_subtitle", "PGS"},
      {"dvdsub", "VobSub"}, {"dvbsub", "DVB"},   {"dvd_subtitle", "VobSub"},
      {"webvtt", "VTT"},    {"mov_text", "TX3G"}};

  const std::string codec{stream["Codec"].asString()};
  const auto name{NAMES.find(codec)};
  std::string format{name == NAMES.end() ? StringUtils::ToUpper(codec) : name->second};
  if (stream["IsExternal"].asBoolean())
    format += " " + Localize(LABEL_EXTERNAL);
  return format;
}

// What tells a stream from the others of its kind: the title it was given, else its language
std::string GetStreamName(const CVariant& stream)
{
  for (const char* key : {"Title", "DisplayLanguage"})
  {
    if (std::string name{stream[key].asString()}; !name.empty())
      return name;
  }
  return Localize(LABEL_UNKNOWN);
}

std::string GetStreamFormat(const CVariant& stream, StreamKind kind)
{
  return kind == StreamKind::AUDIO ? GetAudioLabel(stream) : GetSubtitleFormat(stream);
}

std::vector<std::string> GetStrings(const CVariant& array)
{
  std::vector<std::string> strings;
  for (auto it = array.begin_array(); it != array.end_array(); ++it)
    strings.emplace_back(it->isObject() ? (*it)["Name"].asString() : it->asString());
  return strings;
}

void SetUserData(const CVariant& dto, int duration, CFileItem& item, CVideoInfoTag& tag)
{
  const CVariant& userData{dto["UserData"]};

  // lists carry the played flag, but how often something was played only when asked for it
  tag.SetPlayCount(userData["Played"].asBoolean() ? std::max(1, userData["PlayCount"].asInteger32())
                                                  : 0);

  if (const int64_t position{userData["PlaybackPositionTicks"].asInteger()}; position > 0)
  {
    CBookmark resumePoint;
    resumePoint.timeInSeconds = static_cast<double>(position) / TICKS_PER_SECOND;
    resumePoint.totalTimeInSeconds = duration;
    tag.SetResumePoint(resumePoint);

    // minutes left to watch, rounded up
    const int64_t left{duration - position / TICKS_PER_SECOND};
    if (left > 0)
      item.SetProperty("emby.remaining", (left + 59) / 60);
  }

  if (userData["IsFavorite"].asBoolean())
    item.SetProperty("emby.favourite", true);

  if (userData.isMember("UnplayedItemCount"))
  {
    const int total{dto["RecursiveItemCount"].asInteger32()};
    const int unwatched{userData["UnplayedItemCount"].asInteger32()};
    item.SetProperty("totalepisodes", total);
    item.SetProperty("watchedepisodes", std::max(0, total - unwatched));
    item.SetProperty("unwatchedepisodes", unwatched);
  }
}

void SetVideoInfo(const CVariant& dto, const MediaType& mediaType, CFileItem& item)
{
  CVideoInfoTag& tag{*item.GetVideoInfoTag()};
  tag.m_type = mediaType;
  if (item.IsFolder())
    tag.SetPath(item.GetPath());
  else
    tag.SetFileNameAndPath(item.GetPath());

  tag.SetTitle(dto["Name"].asString());
  tag.SetOriginalTitle(dto["OriginalTitle"].asString());
  tag.SetPlot(dto["Overview"].asString());
  if (dto["Taglines"].size() > 0)
    tag.SetTagLine(dto["Taglines"][0].asString());
  tag.SetMPAARating(dto["OfficialRating"].asString());
  tag.SetGenre(GetStrings(dto["Genres"]));
  tag.SetStudio(GetStrings(dto["Studios"]));
  tag.SetYear(dto["ProductionYear"].asInteger32());
  if (const float rating{dto["CommunityRating"].asFloat()}; rating > 0.0f)
    tag.SetRating(rating);

  // a premiere is a calendar day, not a moment that shifts with the time zone
  if (CDateTime premiered; premiered.SetFromW3CDateTime(dto["PremiereDate"].asString(), true))
  {
    tag.SetPremiered(premiered);
    if (mediaType == MediaTypeEpisode)
      tag.m_firstAired = premiered;
    item.SetDateTime(premiered);
  }
  if (CDateTime added; added.SetFromW3CDateTime(dto["DateCreated"].asString()))
    tag.m_dateAdded = added;

  const int duration{static_cast<int>(dto["RunTimeTicks"].asInteger() / TICKS_PER_SECOND)};
  tag.SetDuration(duration);

  if (mediaType == MediaTypeEpisode)
  {
    tag.m_iEpisode = dto["IndexNumber"].asInteger32(-1);
    tag.m_iSeason = dto["ParentIndexNumber"].asInteger32(-1);
    tag.SetShowTitle(dto["SeriesName"].asString());
  }
  else if (mediaType == MediaTypeSeason)
  {
    tag.m_iSeason = dto["IndexNumber"].asInteger32(-1);
    tag.SetShowTitle(dto["SeriesName"].asString());
  }
  else if (mediaType == MediaTypeTvShow)
  {
    tag.m_iEpisode = dto["RecursiveItemCount"].asInteger32();
    tag.SetShowTitle(dto["Name"].asString());
  }

  SetUserData(dto, duration, item, tag);
  SetStreamDetails(dto["MediaStreams"], duration, tag);
  SetStreamLabels(dto["MediaStreams"], item);
}

bool SetUserFlag(const CEmbyClient& client,
                 std::string_view flag,
                 const std::string& itemId,
                 bool set)
{
  // taking a flag away is a DELETE, for which the API has this other spelling
  return client.Post(StringUtils::Format("/Users/{}/{}/{}{}", client.GetServer().userId, flag,
                                         itemId, set ? "" : "/Delete"),
                     {}, CVariant{}) == HTTP_OK;
}
} // namespace

std::string KODI::EMBY::GetItemPath(const std::string& serverId,
                                    const std::string& itemId,
                                    const PlaybackChoices& choices /* = {} */)
{
  CUrlOptions options;
  if (!choices.sourceId.empty())
    options.AddOption("source", choices.sourceId);
  if (choices.audioIndex)
    options.AddOption("audio", *choices.audioIndex);
  if (choices.subtitleIndex)
    options.AddOption("subtitle", *choices.subtitleIndex);

  const std::string path{"emby://" + serverId + "/item/" + itemId};
  return options.GetOptions().empty() ? path : path + "?" + options.GetOptionsString();
}

bool KODI::EMBY::ParseItemPath(const std::string& path, std::string& serverId, std::string& itemId)
{
  const CURL url{path};
  std::string fileName{url.GetFileName()};
  fileName.erase(std::min(fileName.find('?'), fileName.size()));
  const std::vector<std::string> parts{StringUtils::Split(fileName, '/')};
  if (!url.IsProtocol("emby") || parts.size() != 2 || parts[0] != "item" || parts[1].empty())
    return false;

  serverId = url.GetHostName();
  itemId = parts[1];
  return true;
}

PlaybackChoices KODI::EMBY::GetPlaybackChoices(const std::string& path)
{
  PlaybackChoices choices;
  const size_t start{path.find('?')};
  if (start == std::string::npos)
    return choices;

  const CUrlOptions options{path.substr(start)};
  const auto getIndex = [&options](const std::string& key) -> std::optional<int>
  {
    CVariant value;
    if (!options.GetOption(key, value))
      return std::nullopt;
    const std::string text{value.asString()};
    int index{0};
    const auto [end, error]{std::from_chars(text.data(), text.data() + text.size(), index)};
    if (error != std::errc{} || end != text.data() + text.size())
      return std::nullopt;
    return index;
  };

  if (CVariant source; options.GetOption("source", source))
    choices.sourceId = source.asString();
  choices.audioIndex = getIndex("audio");
  choices.subtitleIndex = getIndex("subtitle");
  return choices;
}

std::string KODI::EMBY::GetSubtitlePath(const std::string& serverId,
                                        const std::string& itemId,
                                        const std::string& sourceId,
                                        const CVariant& stream,
                                        const std::string& videoName)
{
  std::string name{videoName};
  const auto add = [&name](const std::string& part)
  {
    if (!part.empty())
      name += "." + part;
  };

  // The language comes first: a player reads the name back to front and takes the last thing
  // that is a language for it, and it does not look further than a title in another script.
  add(stream["Language"].asString());
  if (std::string title{stream["Title"].asString()};
      !StringUtils::EqualsNoCase(title, stream["DisplayLanguage"].asString()))
  {
    // what would end the name of the file or begin something else in a path
    std::ranges::replace_if(
        title, [](char c) { return std::string_view{"/\\?#|;"}.find(c) != std::string_view::npos; },
        ' ');
    add(title);
  }
  if (stream["IsForced"].asBoolean())
    add("forced");
  if (stream["IsHearingImpaired"].asBoolean())
    add("impaired");

  return StringUtils::Format("emby://{}/subtitle/{}/{}/{}/{}.{}", serverId, itemId, sourceId,
                             stream["Index"].asInteger(), name, stream["Codec"].asString());
}

bool KODI::EMBY::ParseSubtitlePath(const std::string& path,
                                   std::string& serverId,
                                   std::string& apiPath)
{
  const CURL url{path};
  const std::vector<std::string> parts{StringUtils::Split(url.GetFileName(), '/')};
  if (!url.IsProtocol("emby") || parts.size() != 5 || parts[0] != "subtitle")
    return false;

  const size_t dot{parts[4].rfind('.')};
  if (dot == std::string::npos)
    return false;

  serverId = url.GetHostName();
  apiPath = StringUtils::Format("/Videos/{}/{}/Subtitles/{}/Stream.{}", parts[1], parts[2],
                                parts[3], parts[4].substr(dot + 1));
  return true;
}

std::shared_ptr<CFileItem> KODI::EMBY::CreateFileItem(const CVariant& dto,
                                                      const CEmbyClient& client)
{
  const std::string type{dto["Type"].asString()};
  const std::string id{dto["Id"].asString()};
  const std::string serverId{client.GetServer().id};
  const std::string root{"emby://" + serverId + "/"};

  std::string path;
  std::string kind;
  MediaType mediaType;
  if (type == "Movie")
    mediaType = MediaTypeMovie;
  else if (type == "Episode")
    mediaType = MediaTypeEpisode;
  else if (type == "MusicVideo")
    mediaType = MediaTypeMusicVideo;
  else if (type == "Series")
  {
    mediaType = MediaTypeTvShow;
    path = root + "series/" + id + "/";
  }
  else if (type == "Season")
  {
    mediaType = MediaTypeSeason;
    path = root + "series/" + dto["SeriesId"].asString() + "/" + id + "/";
  }
  else if (type == "BoxSet")
  {
    mediaType = MediaTypeVideoCollection;
    path = root + "folder/" + id + "/";
    kind = "boxset";
  }
  else if (dto["IsFolder"].asBoolean())
  {
    const std::string collection{dto["CollectionType"].asString()};
    if (std::ranges::find(UNSUPPORTED_COLLECTIONS, std::string_view{collection}) !=
        UNSUPPORTED_COLLECTIONS.end())
      return nullptr;
    const bool typed{collection == "movies" || collection == "tvshows"};
    path = root + (typed ? collection : "folder") + "/" + id + "/";
    kind = typed || collection == "boxsets" ? collection : "folder";
  }
  else if (dto["MediaType"].asString() == "Video")
    mediaType = MediaTypeVideo;
  else
    return nullptr;

  const bool folder{!path.empty()};
  auto item{std::make_shared<CFileItem>(folder ? path : GetItemPath(serverId, id), folder)};
  item->SetLabel(dto["Name"].asString());

  // what a skin needs to build the paths of the lists that belong to an item
  item->SetProperty("emby.id", id);
  if (dto.isMember("SeriesId"))
    item->SetProperty("emby.seriesid", dto["SeriesId"].asString());
  if (dto.isMember("SeasonId"))
    item->SetProperty("emby.seasonid", dto["SeasonId"].asString());
  if (!kind.empty())
  {
    item->SetProperty("emby.kind", kind);
    item->SetProperty("emby.list", path.substr(root.size(), path.size() - root.size() - 1));
  }
  if (const int64_t trailers{dto["LocalTrailerCount"].asInteger()}; trailers > 0)
    item->SetProperty("emby.trailers", trailers);

  const bool hasPoster{mediaType == MediaTypeMovie || mediaType == MediaTypeTvShow ||
                       mediaType == MediaTypeSeason || mediaType == MediaTypeVideoCollection};
  SetArt(dto, client, hasPoster ? "poster" : "thumb", *item);

  if (!mediaType.empty())
    SetVideoInfo(dto, mediaType, *item);
  return item;
}

std::shared_ptr<CFileItem> KODI::EMBY::CreatePersonItem(const CVariant& person,
                                                        const CEmbyClient& client)
{
  auto item{std::make_shared<CFileItem>(person["Name"].asString())};
  item->SetLabel2(person["Role"].asString());
  item->SetProperty("emby.id", person["Id"].asString());
  item->SetProperty("emby.type", person["Type"].asString());
  if (person.isMember("PrimaryImageTag"))
    item->SetArt("thumb", GetImageUrl(client, person["Id"].asString(), "Primary",
                                      person["PrimaryImageTag"].asString(), PERSON_WIDTH));
  return item;
}

const CVariant* KODI::EMBY::FindVersion(const CVariant& sources, const std::string& sourceId)
{
  if (sources.size() == 0)
    return nullptr;

  for (auto it = sources.begin_array(); it != sources.end_array(); ++it)
  {
    if ((*it)["Id"].asString() == sourceId)
      return &*it;
  }
  return &sources[0];
}

std::shared_ptr<CFileItem> KODI::EMBY::CreateVersionItem(const CVariant& source,
                                                         const std::string& itemId,
                                                         const CEmbyClient& client)
{
  const std::string sourceId{source["Id"].asString()};
  auto item{std::make_shared<CFileItem>(
      GetItemPath(client.GetServer().id, itemId, {.sourceId = sourceId}), false)};
  item->SetLabel(source["Name"].asString());
  item->SetProperty("emby.id", itemId);
  item->SetProperty("emby.source", sourceId);
  if (const int64_t size{source["Size"].asInteger()}; size > 0)
    item->SetProperty("emby.size", StringUtils::SizeToString(size));

  const CVariant& streams{source["MediaStreams"]};
  CVideoInfoTag& tag{*item->GetVideoInfoTag()};
  tag.SetFileNameAndPath(item->GetPath());
  tag.SetTitle(item->GetLabel());
  const int duration{static_cast<int>(source["RunTimeTicks"].asInteger() / TICKS_PER_SECOND)};
  tag.SetDuration(duration);
  SetStreamDetails(streams, duration, tag);

  const CVariant* audio{FindDefaultStream(source, StreamKind::AUDIO)};
  SetStreamLabels(streams, *item, audio);
  if (audio)
    item->SetProperty("emby.audioname", GetStreamName(*audio));
  if (const CVariant * subtitle{FindDefaultStream(source, StreamKind::SUBTITLE)})
  {
    item->SetProperty("emby.subtitlename", GetStreamName(*subtitle));
    item->SetProperty("emby.subtitleformat", GetSubtitleFormat(*subtitle));
  }
  return item;
}

void KODI::EMBY::AddStreamItems(const CVariant& source,
                                const std::string& itemId,
                                StreamKind kind,
                                const CEmbyClient& client,
                                CFileItemList& items)
{
  const std::string sourceId{source["Id"].asString()};
  const CVariant* byDefault{FindDefaultStream(source, kind)};

  const auto add = [&](int index, const std::string& name)
  {
    PlaybackChoices choices{.sourceId = sourceId};
    (kind == StreamKind::AUDIO ? choices.audioIndex : choices.subtitleIndex) = index;
    auto item{
        std::make_shared<CFileItem>(GetItemPath(client.GetServer().id, itemId, choices), false)};
    item->SetLabel(name);
    item->SetProperty("emby.source", sourceId);
    item->SetProperty("emby.index", index);
    items.Add(item);
    return item;
  };

  if (kind == StreamKind::SUBTITLE)
  {
    const std::shared_ptr<CFileItem> none{add(-1, Localize(LABEL_NONE))};
    if (!byDefault)
      none->SetProperty("emby.default", true);
  }

  const CVariant& streams{source["MediaStreams"]};
  for (auto it = streams.begin_array(); it != streams.end_array(); ++it)
  {
    const CVariant& stream{*it};
    if (!IsOfKind(stream, kind))
      continue;
    const std::shared_ptr<CFileItem> item{
        add(stream["Index"].asInteger32(), GetStreamName(stream))};
    item->SetLabel2(GetStreamFormat(stream, kind));

    // a title does not say which language it is in
    const std::string language{stream["DisplayLanguage"].asString()};
    if (!language.empty() && !StringUtils::EqualsNoCase(language, item->GetLabel()))
      item->SetProperty("emby.language", language);
    if (&stream == byDefault)
      item->SetProperty("emby.default", true);
  }
}

bool KODI::EMBY::SetFavourite(const CEmbyClient& client, const std::string& itemId, bool favourite)
{
  return SetUserFlag(client, "FavoriteItems", itemId, favourite);
}

bool KODI::EMBY::HideFromResume(const CEmbyClient& client, const std::string& itemId)
{
  return client.Post(StringUtils::Format("/Users/{}/Items/{}/HideFromResume",
                                         client.GetServer().userId, itemId),
                     {{"Hide", "true"}}, CVariant{}) == HTTP_OK;
}

bool KODI::EMBY::SetPlayed(const CEmbyClient& client, const std::string& itemId, bool played)
{
  return SetUserFlag(client, "PlayedItems", itemId, played);
}
