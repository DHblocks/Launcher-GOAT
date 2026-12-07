cmake_minimum_required(VERSION 3.16)
if(WIN32 AND EXISTS "C:/Qt/Tools/mingw1510_64/bin/windres.exe")
    set(CMAKE_RC_COMPILER "C:/Qt/Tools/mingw1510_64/bin/windres.exe" CACHE FILEPATH "Resource compiler" FORCE)
endif()
project(GoatLauncher VERSION 2.1.0)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network OpenGL OpenGLWidgets)
find_package(OpenGL REQUIRED)

configure_file(app_icon.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc" @ONLY)
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/app_icon.obj"
    COMMAND "${CMAKE_RC_COMPILER}" -i "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc"
            -o "${CMAKE_CURRENT_BINARY_DIR}/app_icon.obj" -O coff
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc" "${CMAKE_CURRENT_SOURCE_DIR}/recurses/photo/goat_launcher_icon.ico"
    VERBATIM
)

add_executable(GoatLauncher WIN32
    cpp/main.cpp
    cpp/LoginWindow.cpp
    h/LoginWindow.h
    cpp/MinecraftLauncher.cpp
    cpp/LauncherUpdater.cpp
    h/LauncherUpdater.h
    h/MinecraftLauncher.h
    cpp/HospitalPage.cpp
    h/HospitalPage.h
    cpp/Modpack.cpp
    h/Modpack.h
    cpp/ModpackCard.cpp
    h/ModpackCard.h
    cpp/ModrinthModsPage.cpp
    h/ModrinthModsPage.h
    cpp/ModrinthPackImporter.cpp
    h/ModrinthPackImporter.h
    cpp/CreateModpackDialog.cpp
    CreateModpackDialog.h
    cpp/Skin.cpp
    h/Skin.h
    cpp/SkinCard.cpp
    h/SkinCard.h
    cpp/CreateSkinDialog.cpp
    h/CreateSkinDialog.h
    cpp/SkinViewer3D.cpp
    h/SkinViewer3D.h
    resources.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/app_icon.obj"
)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/app_icon.obj" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)

set_target_properties(GoatLauncher PROPERTIES OUTPUT_NAME "Goat Launcher")
target_include_directories(GoatLauncher PRIVATE "${CMAKE_SOURCE_DIR}/h" "${CMAKE_SOURCE_DIR}/cpp" "${CMAKE_SOURCE_DIR}")
target_compile_definitions(GoatLauncher PRIVATE GOAT_VERSION="${PROJECT_VERSION}")
target_link_libraries(GoatLauncher Qt6::Widgets Qt6::Network Qt6::OpenGL Qt6::OpenGLWidgets OpenGL::GL)

if(WIN32)
    target_link_libraries(GoatLauncher dwmapi)
    # Deploy Qt plugins (including qwindows.dll) and the MinGW runtime beside the executable.
    find_program(QT_DEPLOY_TOOL windeployqt
        HINTS "${CMAKE_PREFIX_PATH}/bin" "${Qt6_DIR}/../../../bin"
        REQUIRED
    )
    set(CMAKE_RC_COMPILER_INIT windres)
    add_custom_command(TARGET GoatLauncher POST_BUILD
        COMMAND "${QT_DEPLOY_TOOL}" --compiler-runtime --add-plugin-types imageformats
            --dir "$<TARGET_FILE_DIR:GoatLauncher>"
            "$<TARGET_FILE:GoatLauncher>"
        VERBATIM
    )
    add_custom_command(TARGET GoatLauncher POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/update-config.json"
            "$<TARGET_FILE_DIR:GoatLauncher>/update-config.json"
        VERBATIM
    )
endif()




