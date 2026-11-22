cmake_minimum_required(VERSION 3.19)
project(smart_monitor LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Multimedia Sql)
# flann 是必须显式声明的：OpenCV 4.13 的 dnn 头文件内部用了 cv::flann 的模板，
# Release（-O3）会实例化它们的析构函数，而 dnn 的 CMake 声明没把 flann 传递出来。
# Debug（-O0）不实例化这些模板，所以只有 Release 会缺符号。
find_package(OpenCV REQUIRED COMPONENTS core imgproc videoio dnn flann)

qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

qt_add_executable(smart_monitor
    WIN32 MACOSX_BUNDLE
    main.cpp

    resources.qrc
    view/mainwidget.cpp view/mainwidget.h
    util/stylehelper.cpp util/stylehelper.h
    view/monitorwidget.h view/monitorwidget.cpp
    util/datepicker.cpp util/datepicker.h
    util/filterpanel.cpp util/filterpanel.h
    util/videopanel.cpp util/videopanel.h

    view/loginwidget.cpp view/loginwidget.h
    util/captchabox.cpp util/captchabox.h util/datepicker.cpp util/datepicker.h
    view/videoreplaywidget.h view/videoreplaywidget.cpp
    view/playbackwidget.h view/playbackwidget.cpp
    view/capturedialog.h view/capturedialog.cpp
    view/motionwidget.cpp view/motionwidget.h
    view/logwidget.h view/logwidget.cpp
    view/logdetaildialog.h view/logdetaildialog.cpp
    view/settingswidget.h view/settingswidget.cpp

    model/camerainfo.h model/camerainfo.cpp
    controller/settingscontroller.h controller/settingscontroller.cpp
    model/settingsdata.h
    model/storagepaths.h model/storagepaths.cpp
    model/settingsstore.h model/settingsstore.cpp
    model/settingsvalidator.h model/settingsvalidator.cpp
    util/dbconn.h util/dbconn.cpp
    util/filehelper.h
    util/startupcheck.h
    util/filehelper.cpp
    util/startupcheck.cpp
    model/user.h
    model/userstore.cpp model/userstore.h
    controller/usercontroller.h controller/usercontroller.cpp
    model/camerasource.h model/camerasource.cpp
    controller/monitorcontroller.h controller/monitorcontroller.cpp
    model/recordingwriter.h model/recordingwriter.cpp
    model/recordingtypes.h
    controller/recordingcontroller.h controller/recordingcontroller.cpp
    model/videorepository.cpp model/videorepository.h
    model/queryconditions.cpp model/queryconditions.h
    model/imagerepository.cpp model/imagerepository.h
    controller/diskalertcontroller.h controller/diskalertcontroller.cpp
    model/exceptionlogrepository.h model/exceptionlogrepository.cpp
    controller/playbackcontroller.h controller/playbackcontroller.cpp
    model/playbackengine.h model/playbackengine.cpp
    model/objectdetector.cpp model/objectdetector.h
    model/detectthread.h model/detectthread.cpp
    model/abnormaleventrecord.cpp model/abnormaleventrecord.h
    model/abnormaleventrepository.cpp model/abnormaleventrepository.h
    model/imagedto.h
    model/imagequeryconditions.cpp model/imagequeryconditions.h
    model/operationlogrepository.cpp model/operationlogrepository.h
    model/logrecords.h
    model/logpaging.cpp model/logpaging.h
    model/applogger.cpp model/applogger.h
    controller/logcontroller.cpp controller/logcontroller.h
    util/logcore.cpp util/logcore.h
    util/logfmt.h
    util/usbdetector.cpp util/usbdetector.h
    util/exporthelper.cpp util/exporthelper.h

    model/photopaging.cpp model/photopaging.h
    model/eventaction.h
    controller/imagecontroller.cpp controller/imagecontroller.h
    view/photogallerywidget.cpp view/photogallerywidget.h
    view/photoviewerwidget.cpp view/photoviewerwidget.h

)

target_link_libraries(smart_monitor
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Multimedia
        Qt::Sql
        ${OpenCV_LIBRARIES}
)

# Linux 下头文件位于 /usr/include/opencv4，Windows 下位于 <root>/include，
# 统一由 OpenCVConfig 给出的目录提供，源码中只写 <opencv2/...>
target_include_directories(smart_monitor PRIVATE ${OpenCV_INCLUDE_DIRS})

install(TARGETS smart_monitor
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET smart_monitor
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

# ---- 单元测试 ----
# 用 CTest 官方变量 BUILD_TESTING（CLion / VS Code CMake Tools 都识别）。
# 默认保持 OFF：日常 configure 不联网拉取 GoogleTest；preset 或 -DBUILD_TESTING=ON 时打开。
set(BUILD_TESTING OFF CACHE BOOL "Build the testing tree.")
include(CTest)  # 定义 BUILD_TESTING 并调用 enable_testing()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
