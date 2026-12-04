cmake_minimum_required(VERSION 3.16)

project(deepcool VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Find Qt6 Core/Gui (Concurrent is used by the GUI to run uploads off the UI thread)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Concurrent)

# Find udev and libusb without requiring pkg-config (more portable).
find_library(UDEV_LIBRARY udev)
if(NOT UDEV_LIBRARY)
    message(FATAL_ERROR "libudev not found. Install libudev-dev.")
endif()

find_path(LIBUSB_INCLUDE_DIRS libusb-1.0/libusb.h)
if(NOT LIBUSB_INCLUDE_DIRS)
    message(FATAL_ERROR "libusb headers not found. Install libusb-1.0-0-dev.")
endif()
find_library(LIBUSB_LIBRARIES usb-1.0)
if(NOT LIBUSB_LIBRARIES)
    message(FATAL_ERROR "libusb library not found. Install libusb-1.0-0-dev.")
endif()

# Common sources shared by CLI and GUI
set(SHARED_SOURCES
    device.h
    device.cpp
    deepcooldevice.h
    deepcooldevice.cpp
    systeminfo.h
    systeminfo.cpp
)

# ---- CLI executable ----
add_executable(deepcool-cli main_cli.cpp ${SHARED_SOURCES})
target_link_libraries(deepcool-cli PRIVATE
    Qt6::Core
    Qt6::Gui
    ${UDEV_LIBRARY}
    ${LIBUSB_LIBRARIES}
)
target_include_directories(deepcool-cli PRIVATE ${LIBUSB_INCLUDE_DIRS})

# ---- GUI executable ----
add_executable(deepcool-gui main_gui.cpp mainwindow.h mainwindow.cpp ${SHARED_SOURCES})
target_link_libraries(deepcool-gui PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Concurrent
    ${UDEV_LIBRARY}
    ${LIBUSB_LIBRARIES}
)
target_include_directories(deepcool-gui PRIVATE ${LIBUSB_INCLUDE_DIRS})

set_target_properties(deepcool-cli deepcool-gui PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# ---- Install rules ----
install(TARGETS deepcool-cli deepcool-gui RUNTIME DESTINATION bin)
install(FILES 99-deepcool.rules DESTINATION etc/udev/rules.d)
install(FILES deepcool-cli.service DESTINATION lib/systemd/system)
