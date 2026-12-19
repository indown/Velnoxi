/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "emby/EmbyPinyin.h"

#include <gtest/gtest.h>

using namespace KODI::EMBY;

TEST(TestEmbyPinyin, AChineseTitleIsFoundUnderItsReading)
{
  EXPECT_EQ(GetInitial("流浪地球"), 'L');
  EXPECT_EQ(GetInitial("奥本海默"), 'A');
  EXPECT_EQ(GetInitial("蜘蛛侠：平行宇宙"), 'Z');
}

TEST(TestEmbyPinyin, ACharacterWithSeveralReadingsGoesByTheUsualOne)
{
  EXPECT_EQ(GetInitial("长津湖"), 'C');
  EXPECT_EQ(GetInitial("乐高大电影"), 'L');
  EXPECT_EQ(GetInitial("重庆森林"), 'C');
  EXPECT_EQ(GetInitial("行尸走肉"), 'X');
  EXPECT_EQ(GetInitial("校园怪谈"), 'X');
}

TEST(TestEmbyPinyin, ALatinTitleIsFoundUnderItsFirstLetter)
{
  EXPECT_EQ(GetInitial("Coffee Run"), 'C');
  EXPECT_EQ(GetInitial("wing it"), 'W');
}

TEST(TestEmbyPinyin, AnythingElseIsFoundUnderTheSign)
{
  EXPECT_EQ(GetInitial("2001太空漫游"), '#');
  EXPECT_EQ(GetInitial("あの花"), '#');
  EXPECT_EQ(GetInitial("龍貓"), '#');
  EXPECT_EQ(GetInitial(""), '#');
}

TEST(TestEmbyPinyin, FirstLettersOfReadingsMatchATitle)
{
  bool atStart{false};
  EXPECT_TRUE(MatchesInitials("流浪地球", "lldq", atStart));
  EXPECT_TRUE(atStart);
  EXPECT_TRUE(MatchesInitials("星际穿越", "XJ", atStart));
  EXPECT_TRUE(atStart);
  EXPECT_FALSE(MatchesInitials("流浪地球", "lldx", atStart));
  EXPECT_FALSE(MatchesInitials("流浪地球", "lldqx", atStart));
}

TEST(TestEmbyPinyin, FirstLettersMatchInsideATitle)
{
  bool atStart{true};
  EXPECT_TRUE(MatchesInitials("蝙蝠侠：黑暗骑士", "haqs", atStart));
  EXPECT_FALSE(atStart);
  // what is neither a character with a reading, a letter nor a digit is passed over
  EXPECT_TRUE(MatchesInitials("蝙蝠侠：黑暗骑士", "xh", atStart));
}

TEST(TestEmbyPinyin, EveryReadingOfACharacterMatches)
{
  bool atStart{false};
  EXPECT_TRUE(MatchesInitials("重庆森林", "cqsl", atStart));
  EXPECT_TRUE(MatchesInitials("重庆森林", "zqsl", atStart));
}

TEST(TestEmbyPinyin, LettersAndDigitsOfATitleStandForThemselves)
{
  bool atStart{false};
  EXPECT_TRUE(MatchesInitials("沙丘2", "sq2", atStart));
  EXPECT_TRUE(MatchesInitials("特工327：理发店行动", "tg3", atStart));
  EXPECT_TRUE(MatchesInitials("X战警", "xzj", atStart));
  EXPECT_FALSE(MatchesInitials("沙丘", "sq2", atStart));
}

TEST(TestEmbyPinyin, LettersOfTheTitleAloneAreNoMatch)
{
  bool atStart{false};
  EXPECT_FALSE(MatchesInitials("Charge", "cha", atStart));
  EXPECT_FALSE(MatchesInitials("Coffee Run", "er", atStart));
  EXPECT_FALSE(MatchesInitials("特工327：理发店行动", "327", atStart));
}

TEST(TestEmbyPinyin, OnlyLettersAndDigitsCanBeAskedFor)
{
  bool atStart{false};
  EXPECT_FALSE(MatchesInitials("流浪地球", "", atStart));
  EXPECT_FALSE(MatchesInitials("流浪地球", "流浪", atStart));
  EXPECT_FALSE(MatchesInitials("流浪地球", "l l", atStart));
}
