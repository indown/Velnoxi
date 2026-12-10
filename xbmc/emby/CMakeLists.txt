set(SOURCES EmbyBuiltins.cpp
            EmbyClient.cpp
            EmbyDirectory.cpp
            EmbyItems.cpp
            EmbyPlayback.cpp
            EmbyServers.cpp
            EmbyService.cpp
            EmbyTransport.cpp)

set(HEADERS EmbyBuiltins.h
            EmbyClient.h
            EmbyDirectory.h
            EmbyItems.h
            EmbyPlayback.h
            EmbyServers.h
            EmbyService.h
            EmbyTransport.h)

core_add_library(emby)
