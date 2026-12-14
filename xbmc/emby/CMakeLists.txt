set(SOURCES EmbyBuiltins.cpp
            EmbyClient.cpp
            EmbyDirectory.cpp
            EmbyFile.cpp
            EmbyItems.cpp
            EmbyPlayback.cpp
            EmbySegments.cpp
            EmbyServers.cpp
            EmbyService.cpp
            EmbyTransport.cpp)

set(HEADERS EmbyBuiltins.h
            EmbyClient.h
            EmbyDirectory.h
            EmbyFile.h
            EmbyItems.h
            EmbyPlayback.h
            EmbySegments.h
            EmbyServers.h
            EmbyService.h
            EmbyTransport.h)

core_add_library(emby)
