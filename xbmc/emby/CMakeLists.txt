set(SOURCES EmbyBuiltins.cpp
            EmbyClient.cpp
            EmbyContextMenu.cpp
            EmbyDirectory.cpp
            EmbyFile.cpp
            EmbyItems.cpp
            EmbyLiveUpdates.cpp
            EmbyPinyin.cpp
            EmbyPlayback.cpp
            EmbySegments.cpp
            EmbyServers.cpp
            EmbyService.cpp
            EmbySocket.cpp
            EmbyTransport.cpp
            EmbyVoiceSearch.cpp
            EmbyWalls.cpp
            GUIDialogEmbyLogin.cpp)

set(HEADERS EmbyBuiltins.h
            EmbyClient.h
            EmbyContextMenu.h
            EmbyDirectory.h
            EmbyFile.h
            EmbyItems.h
            EmbyLiveUpdates.h
            EmbyPinyin.h
            EmbyPlayback.h
            EmbySegments.h
            EmbyServers.h
            EmbyService.h
            EmbySocket.h
            EmbyTransport.h
            EmbyVoiceSearch.h
            EmbyWalls.h
            GUIDialogEmbyLogin.h)

core_add_library(emby)
