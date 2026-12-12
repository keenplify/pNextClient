cmake_minimum_required(VERSION 3.21)
project(competitive16_core)

find_package(taocpp-json CONFIG REQUIRED)

# The matchmaking protocol and the queue's state. Nothing here depends on the engine, VGUI or a
# network library, so it all tests without them.
add_library(${PROJECT_NAME} STATIC
        src/auth.cpp
        src/catalog.cpp
        src/messages.cpp
        src/QueueSession.cpp
        src/social.cpp
)
add_library(competitive16::core ALIAS ${PROJECT_NAME})

target_include_directories(${PROJECT_NAME} PUBLIC include)

target_link_libraries(${PROJECT_NAME} PRIVATE
        taocpp::json
)

if (NEXTCLIENT_BUILD_TESTS)
    add_subdirectory(tests)
endif ()
