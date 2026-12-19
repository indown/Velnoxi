set(SOURCES TestEmbyClient.cpp
            TestEmbyContextMenu.cpp
            TestEmbyDirectory.cpp
            TestEmbyItems.cpp
            TestEmbyLiveUpdates.cpp
            TestEmbyPinyin.cpp
            TestEmbyPlayback.cpp
            TestEmbySegments.cpp
            TestEmbyServers.cpp
            TestEmbyWalls.cpp)

set(HEADERS EmbyTestUtils.h)

core_add_test_library(emby_test)
