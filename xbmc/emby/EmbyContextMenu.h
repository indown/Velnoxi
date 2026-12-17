/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "ContextMenuManager.h"

class CFileItem;

namespace KODI::EMBY
{

//! \brief Whether an item comes from a server, so that GetContextMenu() knows what it can do.
bool HasOwnContextMenu(const CFileItem& item);

/*!
 * \brief What can be done with an item of a server.
 *
 * This takes the place of the entries made for the video library, most of which only change what
 * is in there, or open windows that know nothing of a server.
 */
ContextMenuView GetContextMenu(const CFileItem& item);

} // namespace KODI::EMBY
