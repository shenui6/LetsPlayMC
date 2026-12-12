cmake_minimum_required(VERSION 3.21)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(LETSPLAYMC_VERSION "0.1.0" CACHE STRING "Application version, including optional prerelease suffix")
if(NOT LETSPLAYMC_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-[0-9A-Za-z.-]+)?$")
    message(FATAL_ERROR "LETSPLAYMC_VERSION must be MAJOR.MINOR.PATCH with an optional prerelease suffix")
endif()
set(LETSPLAYMC_BASE_VERSION "${CMAKE_MATCH_1}")
project(LetsPlayMC VERSION ${LETSPLAYMC_BASE_VERSION} LANGUAGES CXX)

# A fork PR runs in the upstream repository's Actions context; exclude PR events.
set(LETSPLAYMC_OFFICIAL_BUILD 0)
string(TOLOWER "$ENV{GITHUB_REPOSITORY}" _letsplay_ci_repository)
if("$ENV{GITHUB_ACTIONS}" STREQUAL "true"
    AND "$ENV{GITHUB_SERVER_URL}" STREQUAL "https://github.com"
    AND _letsplay_ci_repository STREQUAL "shenui6/letsplaymc"
    AND "$ENV{GITHUB_EVENT_NAME}" MATCHES "^(push|workflow_dispatch)$")
    set(LETSPLAYMC_OFFICIAL_BUILD 1)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent)
find_package(LibArchive REQUIRED)
find_package(tomlplusplus CONFIG QUIET)
if(NOT TARGET tomlplusplus::tomlplusplus)
    include(FetchContent)
    FetchContent_Declare(tomlplusplus
        URL https://codeload.github.com/marzer/tomlplusplus/tar.gz/30172438cee64926dc41fdd9c11fb3ba5b2ba9de
        URL_HASH SHA256=291254ffe7f2433f90deef878d0d9335534a350a958ea23ecf511b7b2277bf7f)
    FetchContent_MakeAvailable(tomlplusplus)
    configure_file("${tomlplusplus_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_BINARY_DIR}/third-party-licenses/tomlplusplus/LICENSE" COPYONLY)
endif()
find_package(yaml-cpp CONFIG REQUIRED)
if(TARGET yaml-cpp::yaml-cpp)
    set(LETSPLAY_YAML_TARGET yaml-cpp::yaml-cpp)
else()
    set(LETSPLAY_YAML_TARGET yaml-cpp)
endif()

add_library(letsplay_core STATIC
    src/corecatalog.cpp src/corecatalog.h
    src/servermanager.cpp src/servermanager.h
    src/modscanner.cpp src/modscanner.h
    src/portinspector.cpp src/portinspector.h
    src/javadiscovery.cpp src/javadiscovery.h
    src/jarinspection.cpp src/jarinspection.h
    src/autoconfig.cpp src/autoconfig.h
    src/serverquery.cpp src/serverquery.h
    src/extensioncheck.cpp src/extensioncheck.h
    src/updater.cpp src/updater.h
    src/marketplace.cpp src/marketplace.h
    src/frptunnel.cpp src/frptunnel.h
    src/desktopsettings.cpp src/desktopsettings.h
    src/systemusage.cpp src/systemusage.h)
target_include_directories(letsplay_core PUBLIC src)
target_compile_definitions(letsplay_core PUBLIC LETSPLAYMC_VERSION="${LETSPLAYMC_VERSION}")
target_link_libraries(letsplay_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent
    LibArchive::LibArchive tomlplusplus::tomlplusplus ${LETSPLAY_YAML_TARGET})
if(WIN32)
    target_link_libraries(letsplay_core PUBLIC iphlpapi ws2_32 pdh)
elseif(APPLE)
    target_link_libraries(letsplay_core PUBLIC "-framework IOKit" "-framework CoreFoundation")
endif()

qt_add_executable(LetsPlayMC WIN32 MACOSX_BUNDLE
    src/main.cpp src/mainwindow.cpp src/mainwindow.h
    src/widgets.cpp src/widgets.h src/brandlogo.cpp src/brandlogo.h src/startupanimation.cpp src/startupanimation.h assets/resources.qrc)
target_compile_definitions(LetsPlayMC PRIVATE LETSPLAYMC_OFFICIAL_BUILD=${LETSPLAYMC_OFFICIAL_BUILD})
target_link_libraries(LetsPlayMC PRIVATE letsplay_core Qt6::Widgets)
if(WIN32)
    enable_language(RC)
    configure_file(packaging/windows.rc.in windows.rc @ONLY)
    target_sources(LetsPlayMC PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/windows.rc")
endif()
if(APPLE)
    target_sources(LetsPlayMC PRIVATE assets/app.icns)
    set_source_files_properties(assets/app.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(LetsPlayMC PROPERTIES MACOSX_BUNDLE_ICON_FILE app.icns)
endif()
set_target_properties(LetsPlayMC PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.shenshui6.letsplaymc"
    MACOSX_BUNDLE_BUNDLE_NAME "LetsPlayMC"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_LONG_VERSION_STRING "${LETSPLAYMC_VERSION}")
if(MSVC)
    target_compile_options(letsplay_core PUBLIC /utf-8 /W4)
    target_compile_options(LetsPlayMC PRIVATE /utf-8 /W4)
else()
    target_compile_options(letsplay_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(LetsPlayMC PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GNUInstallDirs)
install(TARGETS LetsPlayMC BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/LetsPlayMC)
install(FILES assets/FRP-LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/LetsPlayMC/third-party-licenses RENAME FRP-LICENSE.txt)
install(FILES assets/fonts/OFL-NotoSans.txt assets/fonts/OFL-NotoSansSC.txt assets/fonts/OFL-SourceHanSans.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/LetsPlayMC/third-party-licenses)
if(UNIX AND NOT APPLE)
    install(FILES packaging/io.shenshui6.LetsPlayMC.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES assets/icon.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME io.shenshui6.LetsPlayMC.svg)
endif()
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(feature_tests tests/feature_tests.cpp)
    target_link_libraries(feature_tests PRIVATE letsplay_core Qt6::Test)
    add_test(NAME features COMMAND feature_tests -o -,txt -o features-test.txt,txt)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/modscanner_tests.cpp")
        qt_add_executable(modscanner_tests tests/modscanner_tests.cpp)
        target_link_libraries(modscanner_tests PRIVATE letsplay_core Qt6::Test)
        add_test(NAME modscanner COMMAND modscanner_tests)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/backend_tests.cpp")
        qt_add_executable(backend_tests tests/backend_tests.cpp)
        target_link_libraries(backend_tests PRIVATE letsplay_core Qt6::Test)
        add_test(NAME backend COMMAND backend_tests)
    endif()
    qt_add_executable(ui_tests tests/ui_tests.cpp src/mainwindow.cpp src/mainwindow.h
        src/widgets.cpp src/widgets.h src/brandlogo.cpp src/brandlogo.h
        src/startupanimation.cpp src/startupanimation.h assets/resources.qrc)
    target_compile_definitions(ui_tests PRIVATE LETSPLAYMC_OFFICIAL_BUILD=${LETSPLAYMC_OFFICIAL_BUILD})
    target_link_libraries(ui_tests PRIVATE letsplay_core Qt6::Widgets Qt6::Test)
    add_test(NAME ui COMMAND ui_tests -o -,txt -o ui-test.txt,txt)
    set_tests_properties(ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/versions_probe.cpp")
        qt_add_executable(versions_probe tests/versions_probe.cpp)
        target_link_libraries(versions_probe PRIVATE letsplay_core)
    endif()
endif()
set(CPACK_PACKAGE_VENDOR "shenshui6")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A native Minecraft server assistant")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_CONTACT "shenshui6")
if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "shenshui6")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
endif()
include(CPack)
