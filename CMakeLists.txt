cmake_minimum_required(VERSION 3.20)

project(rpm-install-gui VERSION 0.4.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

set(RPM_INSTALL_HELPER_INSTALL_PATH
    "${CMAKE_INSTALL_FULL_LIBEXECDIR}/rpm-install-gui/rpm-install-gui-helper"
)

add_compile_options(-Wall -Wextra -Wpedantic)

# Pure C++20 stdlib privileged helper library (zero Qt dependency)
add_library(rpm_install_helper_lib STATIC
    src/helper/helper_lib.cpp
)
target_include_directories(rpm_install_helper_lib PUBLIC src)

add_executable(rpm-install-gui-helper
    src/helper/main.cpp
)
target_link_libraries(rpm-install-gui-helper PRIVATE rpm_install_helper_lib)

# Qt6Core business engine
add_library(rpm_install_core STATIC
    src/core/desktop_integration.cpp
    src/core/inspector.cpp
    src/core/launcher.cpp
    src/core/privilege.cpp
    src/core/signature.cpp
    src/core/zypper_parser.cpp
)
target_include_directories(rpm_install_core PUBLIC src)
target_link_libraries(rpm_install_core PUBLIC Qt6::Core)
target_compile_definitions(rpm_install_core PUBLIC
    RPM_INSTALL_GUI_VERSION="${PROJECT_VERSION}"
    RPM_INSTALL_HELPER_INSTALL_PATH="${RPM_INSTALL_HELPER_INSTALL_PATH}"
)

# Qt6Widgets UI library
add_library(rpm_install_ui STATIC
    src/ui/dialogs.cpp
    src/ui/main_window.cpp
    src/ui/widgets.cpp
)
target_include_directories(rpm_install_ui PUBLIC src)
target_link_libraries(rpm_install_ui PUBLIC rpm_install_core Qt6::Gui Qt6::Widgets)

# Main GUI binary
add_executable(rpm-install-gui
    src/main.cpp
    assets/resources.qrc
)
target_link_libraries(rpm-install-gui PRIVATE rpm_install_ui)

# Install rules
install(TARGETS rpm-install-gui RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(TARGETS rpm-install-gui-helper RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/rpm-install-gui")
install(FILES assets/rpm-install-gui.svg
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)

    add_executable(test_helper_security tests/test_helper_security.cpp)
    target_link_libraries(test_helper_security PRIVATE rpm_install_helper_lib Qt6::Test)
    add_test(NAME test_helper_security COMMAND test_helper_security)

    add_executable(test_signature tests/test_signature.cpp)
    target_link_libraries(test_signature PRIVATE rpm_install_core Qt6::Test)
    add_test(NAME test_signature COMMAND test_signature)

    add_executable(test_inspector tests/test_inspector.cpp)
    target_link_libraries(test_inspector PRIVATE rpm_install_core Qt6::Test)
    add_test(NAME test_inspector COMMAND test_inspector)

    add_executable(test_zypper tests/test_zypper.cpp)
    target_link_libraries(test_zypper PRIVATE rpm_install_core Qt6::Test)
    add_test(NAME test_zypper COMMAND test_zypper)

    add_executable(test_launcher tests/test_launcher.cpp)
    target_link_libraries(test_launcher PRIVATE rpm_install_core Qt6::Test)
    add_test(NAME test_launcher COMMAND test_launcher)

    add_executable(test_ui_smoke tests/test_ui_smoke.cpp assets/resources.qrc)
    target_link_libraries(test_ui_smoke PRIVATE rpm_install_ui Qt6::Test)
    add_test(NAME test_ui_smoke COMMAND test_ui_smoke)
    set_tests_properties(test_ui_smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
