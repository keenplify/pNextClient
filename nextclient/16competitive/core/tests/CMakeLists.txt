set(TARGET_NAME "competitive16-core-tests")

find_package(GTest CONFIG REQUIRED)

include(GoogleTest)

add_executable(${TARGET_NAME}
        AuthTests.cpp
        CatalogTests.cpp
        MessagesTests.cpp
        QueueSessionTests.cpp
        SocialTests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
        GTest::gtest
        GTest::gtest_main
        competitive16::core
)

gtest_discover_tests(${TARGET_NAME})
