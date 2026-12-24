add_executable(KoboSyncTest
  KoboSyncTokenTest.cpp
  KoboFeedParserTest.cpp
  KoboDownloadPlanTest.cpp
  KoboPreSleepSyncTest.cpp
  KoboProgressStatusTest.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboSyncToken.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboSyncTime.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboFeedParser.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/src/StreamingJsonParser.cpp
)

target_include_directories(KoboSyncTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/KoboSync
  ${REPO_ROOT}/lib/JsonParser
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/include
)

target_compile_definitions(KoboSyncTest PRIVATE
  CROSSPOINT_KOBO_SYNC=1
  KOBO_FIXTURE_PATH="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/calibre_web_sync.json"
)

target_link_libraries(KoboSyncTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(KoboSyncTest)

add_executable(KoboCatalogTest
  KoboCatalogTest.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboCatalog.cpp
)

target_include_directories(KoboCatalogTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/KoboSync
)

target_compile_definitions(KoboCatalogTest PRIVATE
  CROSSPOINT_KOBO_SYNC=1
)

target_link_libraries(KoboCatalogTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(KoboCatalogTest)

add_executable(KoboSyncClientTest
  KoboSyncClientTest.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboSyncClient.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboFeedParser.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboCatalog.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboCredentialStore.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboSyncToken.cpp
  ${REPO_ROOT}/lib/KoboSync/KoboSyncTime.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/src/StreamingJsonParser.cpp
)

target_include_directories(KoboSyncClientTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/client_stubs
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/lib/KoboSync
  ${REPO_ROOT}/lib/JsonParser
  ${REPO_ROOT}/lib/Logging
  ${REPO_ROOT}/.pio/libdeps/default/ArduinoJson/src
  ${REPO_ROOT}/freeink-sdk/libs/network/JsonSax/include
)

target_compile_definitions(KoboSyncClientTest PRIVATE
  CROSSPOINT_KOBO_SYNC=1
)

target_link_libraries(KoboSyncClientTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(KoboSyncClientTest)
