cmake_minimum_required(VERSION 3.21)
project(competitive16_net)

# The connection to the 1.6 Competitive backend and the saved session. Windows only for now: it uses
# WinHTTP and the Windows credential store, so it adds no dependency.
add_library(${PROJECT_NAME} STATIC
        src/BackendConnection.cpp
        src/image.cpp
        src/session_store.cpp
)
add_library(competitive16::net ALIAS ${PROJECT_NAME})

target_include_directories(${PROJECT_NAME} PUBLIC include)

target_link_libraries(${PROJECT_NAME} PRIVATE
        winhttp
        advapi32
        ole32
        windowscodecs
)
