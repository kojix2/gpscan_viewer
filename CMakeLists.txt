cmake_minimum_required(VERSION 3.20)

project(gpscan_viewer VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Core)
find_package(ZLIB REQUIRED)

include(GNUInstallDirs)

enable_testing()

add_executable(gpscan_viewer
  src/main.cpp
  src/ViewerWindow.cpp
  src/CanvasWidget.cpp
  src/Palette.cpp
  src/TreeModel.cpp
  src/TreeReader.cpp
  src/TreeLayout.cpp
  src/Utils.cpp
)

target_compile_definitions(gpscan_viewer PRIVATE
  GPSCAN_VIEWER_VERSION="${PROJECT_VERSION}"
  GPSCAN_VIEWER_REPO_URL="https://github.com/kojix2/gpscan_viewer"
)

target_link_libraries(gpscan_viewer PRIVATE Qt6::Widgets ZLIB::ZLIB)

if(WIN32)
  set_target_properties(gpscan_viewer PROPERTIES WIN32_EXECUTABLE TRUE)
  target_sources(gpscan_viewer PRIVATE
    resources/gpscan_viewer.rc
    resources/gpscan_viewer.qrc
  )
endif()

if(APPLE)
  set_target_properties(gpscan_viewer PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.github.kojix2.gpscan-viewer"
    MACOSX_BUNDLE_BUNDLE_NAME "GPScan Viewer"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  )
endif()

install(TARGETS gpscan_viewer
  BUNDLE DESTINATION .
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

set(GPSCAN_BUNDLE_DIR "" CACHE PATH "Directory containing gpscan and its LICENSE")
if(GPSCAN_BUNDLE_DIR)
  set(gpscan_binary "${GPSCAN_BUNDLE_DIR}/gpscan${CMAKE_EXECUTABLE_SUFFIX}")
  set(gpscan_license "${GPSCAN_BUNDLE_DIR}/LICENSE")
  if(NOT EXISTS "${gpscan_binary}" OR NOT EXISTS "${gpscan_license}")
    message(FATAL_ERROR "GPSCAN_BUNDLE_DIR must contain gpscan${CMAKE_EXECUTABLE_SUFFIX} and LICENSE")
  endif()
  set(gpscan_install_dir "${CMAKE_INSTALL_BINDIR}")
  if(APPLE)
    set(gpscan_install_dir "gpscan_viewer.app/Contents/MacOS")
  endif()
  install(PROGRAMS "${gpscan_binary}" DESTINATION "${gpscan_install_dir}")
  install(FILES "${gpscan_license}" DESTINATION "${CMAKE_INSTALL_DOCDIR}"
    RENAME gpscan-LICENSE.txt)
endif()

if((APPLE OR WIN32) AND COMMAND qt_generate_deploy_app_script)
  if(WIN32 AND MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
    set(deploy_options NO_COMPILER_RUNTIME)
  endif()
  qt_generate_deploy_app_script(TARGET gpscan_viewer OUTPUT_SCRIPT deploy_script ${deploy_options})
  install(SCRIPT "${deploy_script}")
endif()

install(FILES resources/sample.xml
  DESTINATION ${CMAKE_INSTALL_DATADIR}/gpscan_viewer
)

install(FILES resources/gpscan_viewer.desktop
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES resources/gpscan_viewer.svg
  DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

install(FILES COPYING.txt README.md BUILD.md
  DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

add_executable(gpscan_viewer_tests
  tests/TestMain.cpp
  src/TreeLayout.cpp
  src/TreeModel.cpp
  src/TreeReader.cpp
  src/Utils.cpp
)

target_include_directories(gpscan_viewer_tests PRIVATE src)
target_link_libraries(gpscan_viewer_tests PRIVATE Qt6::Core ZLIB::ZLIB)

add_test(NAME gpscan_viewer_tests COMMAND gpscan_viewer_tests)

add_executable(gpscan_viewer_gui_tests
  tests/TestGui.cpp
  src/ViewerWindow.cpp
  src/CanvasWidget.cpp
  src/Palette.cpp
  src/TreeLayout.cpp
  src/TreeModel.cpp
  src/TreeReader.cpp
  src/Utils.cpp
)
target_include_directories(gpscan_viewer_gui_tests PRIVATE src)
target_link_libraries(gpscan_viewer_gui_tests PRIVATE Qt6::Widgets ZLIB::ZLIB)
add_test(NAME gpscan_viewer_gui_tests
  COMMAND gpscan_viewer_gui_tests "${GPSCAN_BUNDLE_DIR}")
set_tests_properties(gpscan_viewer_gui_tests PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)

add_test(NAME gpscan_viewer_cli_tests
  COMMAND ${CMAKE_COMMAND} -DVIEWER=$<TARGET_FILE:gpscan_viewer>
          -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/TestCli.cmake)

set(CPACK_PACKAGE_NAME "gpscan_viewer")
set(CPACK_PACKAGE_VENDOR "gpscan_viewer")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "maintainer@example.com")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/COPYING.txt")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Scan folders and view GrandPerspective-compatible scans")
if(WIN32)
  set(CPACK_GENERATOR "NSIS")
  set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WindowsInstaller.cmake")
  string(TOLOWER "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}" _windows_arch)
  if(_windows_arch STREQUAL "arm64")
    set(CPACK_PACKAGE_FILE_NAME "gpscan_viewer-windows-arm64-setup")
  else()
    set(CPACK_PACKAGE_FILE_NAME "gpscan_viewer-windows-setup")
  endif()
  set(CPACK_PACKAGE_INSTALL_DIRECTORY "GPScan Viewer")
  set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "GPScan Viewer")
  set(CPACK_PACKAGE_EXECUTABLES "gpscan_viewer" "GPScan Viewer")
  set(CPACK_NSIS_DISPLAY_NAME "GPScan Viewer")
  set(CPACK_NSIS_PACKAGE_NAME "GPScan Viewer")
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY "${CMAKE_INSTALL_BINDIR}")
  set(CPACK_NSIS_MUI_FINISHPAGE_RUN "gpscan_viewer${CMAKE_EXECUTABLE_SUFFIX}")
  set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/gpscan_viewer.ico")
  set(CPACK_NSIS_MUI_UNIICON "${CPACK_NSIS_MUI_ICON}")
else()
  set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
  set(CPACK_GENERATOR "DEB;RPM")
  set(CPACK_DEBIAN_PACKAGE_NAME "gpscan-viewer")
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "maintainer@example.com")
  set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins")

  # CPack may not have access to dpkg on non-Debian systems.
  # Provide a reasonable default architecture mapping.
  set(_DEB_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
  if(_DEB_ARCH STREQUAL "x86_64")
    set(_DEB_ARCH "amd64")
  elseif(_DEB_ARCH STREQUAL "aarch64")
    set(_DEB_ARCH "arm64")
  endif()
  set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${_DEB_ARCH}")
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_RPM_PACKAGE_LICENSE "GPL-2.0-or-later")
  set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
endif()
include(CPack)
