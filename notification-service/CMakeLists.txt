cmake_minimum_required(VERSION 3.16)
project(NotificationService CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew")
endif()

find_package(Drogon REQUIRED)
find_package(CURL REQUIRED)
find_package(GTest REQUIRED)

include(FetchContent)
find_path(TGBOT_LOCAL_DIR CMakeLists.txt
    PATHS
    ${CMAKE_BINARY_DIR}/_deps/tgbot-src
    ${CMAKE_CURRENT_BINARY_DIR}/_deps/tgbot-src
    ${CMAKE_CURRENT_SOURCE_DIR}/../cmake-build-debug/_deps/tgbot-src
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake-build-debug/_deps/tgbot-src
    NO_DEFAULT_PATH
)

if(TGBOT_LOCAL_DIR)
    FetchContent_Declare(
        tgbot
        SOURCE_DIR ${TGBOT_LOCAL_DIR}
    )
else()
    FetchContent_Declare(
        tgbot
        GIT_REPOSITORY https://github.com/reo7sp/tgbot-cpp.git
        GIT_TAG        v1.11
    )
endif()

FetchContent_MakeAvailable(tgbot)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CURL_INCLUDE_DIRS}
)

file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/templates DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/config.json DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

set(CORE_SOURCES
    src/repository/notification_repository.cpp
    src/service/notification_service.cpp
    src/controller/notification_controller.cpp
)

add_executable(notification_service
    src/main.cpp
    ${CORE_SOURCES}
)
target_link_libraries(notification_service PRIVATE
    Drogon::Drogon
    TgBot
    ${CURL_LIBRARIES}
)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    enable_testing()
    add_executable(unit_tests
        tests/test_notification.cpp
        ${CORE_SOURCES}
    )
    target_link_libraries(unit_tests PRIVATE
        Drogon::Drogon
        TgBot
        ${CURL_LIBRARIES}
        GTest::gtest
        GTest::gtest_main
    )
    add_test(NAME NotificationTests COMMAND unit_tests)
endif()
