set(SOURCES TestEmbyClient.cpp
            TestEmbyDirectory.cpp
            TestEmbyItems.cpp
            TestEmbyLiveUpdates.cpp
            TestEmbyPlayback.cpp
            TestEmbySegments.cpp
            TestEmbyServers.cpp)

set(HEADERS EmbyTestUtils.h)

core_add_test_library(emby_test)
