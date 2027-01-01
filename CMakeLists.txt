cmake_minimum_required(VERSION 3.20)
project(Keyglow VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(keyglow
    src/main.cpp
    src/KdeTheme.h
    src/KdeTheme.cpp
    src/KeyboardProfile.h
    src/KeyboardProfile.cpp
    src/HidDevice.h
    src/HidDevice.cpp
    src/ViaProtocol.h
    src/ViaProtocol.cpp
    src/ScreenProtocol.h
    src/ScreenProtocol.cpp
    src/KeyboardWorker.h
    src/KeyboardWorker.cpp
    src/ColorSwatchButton.h
    src/ColorSwatchButton.cpp
    src/AboutDialog.h
    src/AboutDialog.cpp
    src/ScreenTab.h
    src/ScreenTab.cpp
    src/MainWindow.h
    src/MainWindow.cpp
)

target_link_libraries(keyglow PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

target_compile_options(keyglow PRIVATE -Wall -Wextra)

install(TARGETS keyglow RUNTIME DESTINATION bin)
install(FILES packaging/keyglow.desktop DESTINATION share/applications)
install(FILES packaging/keyglow.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES udev/70-keyglow.rules DESTINATION lib/udev/rules.d)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION share/licenses/keyglow)
