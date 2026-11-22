# 单元测试
#
# 独立目标 sm_tests，不复用主目标 smart_monitor（后者含 main.cpp 与全部 UI）。
# 测试直接编译被测的生产 .cpp，因此被测文件必须尽量少牵连依赖 ——
# 这也是后续把 WHERE 条件构建抽成纯函数 queryconditions.{h,cpp} 的原因。

include(FetchContent)

# 版本钉死，避免每次拉到最新导致结果漂移
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
    GIT_SHALLOW    TRUE
)
# 不安装 GTest 自身，只需库与头文件
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# 被测源文件。只收不依赖数据库/OpenCV/UI 的纯逻辑模块，
# 避免测试目标被迫链接 Qt6::Sql 与 OpenCV。
set(SM_TEST_SOURCES
    ${CMAKE_SOURCE_DIR}/model/queryconditions.cpp
    ${CMAKE_SOURCE_DIR}/model/abnormaleventrecord.cpp
    ${CMAKE_SOURCE_DIR}/model/imagequeryconditions.cpp
    ${CMAKE_SOURCE_DIR}/model/logpaging.cpp
    ${CMAKE_SOURCE_DIR}/model/photopaging.cpp
    ${CMAKE_SOURCE_DIR}/util/logcore.cpp
    ${CMAKE_SOURCE_DIR}/util/usbdetector.cpp
    ${CMAKE_SOURCE_DIR}/util/exporthelper.cpp
)

# logcore 的 worker 线程需要 pthread；显式声明，避免链接行为随平台变化
find_package(Threads REQUIRED)

add_executable(sm_tests
    test_videoquery.cpp
    test_queryconditions.cpp
    test_queryvalidate.cpp
    test_abnormalnaming.cpp
    test_imagequery.cpp
    test_photopaging.cpp
    test_eventaction.cpp
    test_usbdetector.cpp
    test_exporthelper.cpp
    test_logpaging.cpp
    test_logrecords.cpp
    test_logfmt.cpp
    test_logcore.cpp
    ${SM_TEST_SOURCES}
)

target_include_directories(sm_tests PRIVATE ${CMAKE_SOURCE_DIR})

target_link_libraries(sm_tests PRIVATE
    GTest::gtest_main
    Qt6::Core
    Threads::Threads
)

include(GoogleTest)
gtest_discover_tests(sm_tests)

# 性能基准：直接编译生产代码的检测器与录制器，用文件视频复现「四路采集 + 四路推理
# + 四路录制」负载。与 sm_tests 分开，因为它必须链接 OpenCV 与 Qt Core，
# 而 sm_tests 刻意只收不依赖数据库/多媒体的纯逻辑模块。
add_executable(sm_bench
    bench_detection.cpp
    ${CMAKE_SOURCE_DIR}/model/objectdetector.cpp
    ${CMAKE_SOURCE_DIR}/model/recordingwriter.cpp
)

target_include_directories(sm_bench PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(sm_bench PRIVATE
    Qt6::Core
    Threads::Threads
    ${OpenCV_LIBRARIES}
)
