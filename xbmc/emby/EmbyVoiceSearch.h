/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

namespace KODI::EMBY
{

//! \brief Whether this device can make text of what the user says.
bool IsVoiceSearchAvailable();

/*!
 * \brief Listen to the user, then show what is found on the server in use for what was said.
 *
 * The property emby.listening of the home window is "true" while the user may speak.
 */
void StartVoiceSearch();

} // namespace KODI::EMBY
