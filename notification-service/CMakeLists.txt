cmake_minimum_required(VERSION 3.16)
project(NotificationService LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Drogon CONFIG REQUIRED)

include(FetchContent)
FetchContent_Declare(
        tgbot
        GIT_REPOSITORY https://github.com/reo7sp/tgbot-cpp.git
        GIT_TAG        v1.11
)
FetchContent_MakeAvailable(tgbot)

add_executable(notification_service src/main.cpp)
target_link_libraries(notification_service PRIVATE Drogon::Drogon TgBot)