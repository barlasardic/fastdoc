cmake_minimum_required(VERSION 3.13)
project(fastdoc VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Derleme türü" FORCE)
endif()

option(FASTDOC_BENCH "Ölçüm aracını (fastdoc-bench) da derle" OFF)
option(FASTDOC_TESTS "Etkileşim testini (fastdoc-test) de derle" OFF)

# Qt 6.4: Pardus 23'teki sürüm (6.4.2). poppler-qt6: Pardus 23'te 22.12.
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-qt6)
message(STATUS "FastDoc: Qt ${Qt6_VERSION}, poppler-qt6 ${POPPLER_VERSION}")

add_library(fastdoc_core STATIC
  src/renderer.cpp src/pageview.cpp src/thumbview.cpp src/mainwindow.cpp src/update.cpp
  src/renderer.h src/pageview.h src/thumbview.h src/mainwindow.h src/update.h src/common.h)
target_include_directories(fastdoc_core PUBLIC src)
target_link_libraries(fastdoc_core PUBLIC Qt6::Widgets PkgConfig::POPPLER)
target_compile_definitions(fastdoc_core PUBLIC
  FASTDOC_VERSION="${PROJECT_VERSION}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(fastdoc_core PRIVATE -Wall -Wextra)
endif()

find_package(Threads REQUIRED)
add_executable(fastdoc src/main.cpp)
target_link_libraries(fastdoc PRIVATE fastdoc_core Threads::Threads)

if(FASTDOC_BENCH)
  add_executable(fastdoc-bench tools/bench.cpp)
  target_link_libraries(fastdoc-bench PRIVATE fastdoc_core Threads::Threads)
endif()

if(FASTDOC_TESTS)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
  add_executable(fastdoc-test tests/interaction.cpp)
  target_link_libraries(fastdoc-test PRIVATE fastdoc_core Qt6::Test Threads::Threads)
  target_compile_definitions(fastdoc-test PRIVATE TEST_DIR="${CMAKE_SOURCE_DIR}/tests")
endif()

# --- kurulum ve .deb paketi ---
include(GNUInstallDirs)
install(TARGETS fastdoc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/fastdoc.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/logo.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME fastdoc.svg)

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME fastdoc)
set(CPACK_PACKAGE_VENDOR "FastDoc")
set(CPACK_PACKAGE_CONTACT "FastDoc <https://github.com/barlasardic/fastdoc>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Akıllı tahtalar için hafif PDF görüntüleyici")
set(CPACK_DEBIAN_PACKAGE_SECTION graphics)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS curl)  # yeni sürüm kontrolü
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_STRIP_FILES ON)
include(CPack)
