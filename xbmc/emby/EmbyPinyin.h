/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <string>

namespace KODI::EMBY
{

/*!
 * \brief The letter a title is found under: its first letter in upper case, for a Chinese
 * character the first letter of its usual reading, '#' for anything else.
 */
char GetInitial(const std::string& title);

/*!
 * \brief Whether a title has characters in a row that begin with the given letters, as "lldq"
 * are the first letters of the readings of 流浪地球.
 *
 * A character with several readings answers to the first letter of each of them. Letters and
 * digits of the title stand for themselves, but they alone are no match: that is what a server
 * searches for. Everything else in the title is passed over.
 * \param[out] atStart whether the title begins with them
 */
bool MatchesInitials(const std::string& title, const std::string& letters, bool& atStart);

} // namespace KODI::EMBY
