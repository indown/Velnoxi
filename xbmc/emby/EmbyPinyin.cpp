/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "EmbyPinyin.h"

#include "input/InputCodingTableBasePY.h"
#include "utils/CharsetConverter.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace KODI::EMBY;

namespace
{
constexpr int LETTERS{26};

struct Reading
{
  char usual{'a'};
  size_t rank{0}; //!< how far from the front of its syllable the usual reading has the character
  uint64_t any{0}; //!< a bit for the first letter of each reading
};

// Characters that a title rarely begins with in the reading the table ranks highest: 行 as in
// 行尸走肉, 校 as in 校园
constexpr std::pair<wchar_t, char> USUAL_AT_START[]{{0x884c, 'x'}, {0x6821, 'x'}};

const std::unordered_map<wchar_t, Reading>& GetReadings()
{
  static const std::unordered_map<wchar_t, Reading> readings{
      []
      {
        std::unordered_map<wchar_t, Reading> result;
        for (const auto& [syllable, characters] : CInputCodingTableBasePY::GetTable())
        {
          const char letter{syllable[0]};
          for (size_t rank = 0; rank < characters.size(); ++rank)
          {
            const auto [it, added]{result.try_emplace(characters[rank])};
            Reading& reading{it->second};
            if (added || rank < reading.rank)
            {
              reading.usual = letter;
              reading.rank = rank;
            }
            reading.any |= uint64_t{1} << (letter - 'a');
          }
        }
        for (const auto& [character, letter] : USUAL_AT_START)
        {
          if (const auto it{result.find(character)}; it != result.end())
            it->second.usual = letter;
        }
        return result;
      }()};
  return readings;
}

std::wstring ToWide(const std::string& text)
{
  std::wstring wide;
  g_charsetConverter.utf8ToW(text, wide, false);
  return wide;
}

// The bit of a letter or a digit, 0 for anything else
uint64_t GetBit(wchar_t character)
{
  if (character >= L'a' && character <= L'z')
    return uint64_t{1} << (character - L'a');
  if (character >= L'A' && character <= L'Z')
    return uint64_t{1} << (character - L'A');
  if (character >= L'0' && character <= L'9')
    return uint64_t{1} << (LETTERS + character - L'0');
  return 0;
}
} // namespace

char KODI::EMBY::GetInitial(const std::string& title)
{
  const std::wstring wide{ToWide(title)};
  if (wide.empty())
    return '#';

  const wchar_t first{wide[0]};
  if (first >= L'a' && first <= L'z')
    return static_cast<char>('A' + (first - L'a'));
  if (first >= L'A' && first <= L'Z')
    return static_cast<char>('A' + (first - L'A'));

  const auto& readings{GetReadings()};
  const auto it{readings.find(first)};
  return it == readings.end() ? '#' : static_cast<char>('A' + (it->second.usual - 'a'));
}

bool KODI::EMBY::MatchesInitials(const std::string& title,
                                 const std::string& letters,
                                 bool& atStart)
{
  atStart = false;

  std::vector<uint64_t> wanted;
  for (const wchar_t character : ToWide(letters))
  {
    const uint64_t bit{GetBit(character)};
    if (bit == 0)
      return false;
    wanted.push_back(bit);
  }
  if (wanted.empty())
    return false;

  // what each character of the title answers to, and whether by a reading
  const auto& readings{GetReadings()};
  std::vector<std::pair<uint64_t, bool>> offered;
  for (const wchar_t character : ToWide(title))
  {
    if (const uint64_t bit{GetBit(character)})
      offered.emplace_back(bit, false);
    else if (const auto it{readings.find(character)}; it != readings.end())
      offered.emplace_back(it->second.any, true);
  }

  for (size_t start = 0; start + wanted.size() <= offered.size(); ++start)
  {
    size_t i{0};
    bool read{false};
    while (i < wanted.size() && (offered[start + i].first & wanted[i]) != 0)
    {
      read = read || offered[start + i].second;
      ++i;
    }
    if (i == wanted.size() && read)
    {
      atStart = start == 0;
      return true;
    }
  }
  return false;
}
