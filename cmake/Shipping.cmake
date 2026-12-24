# Yalnızca dağıtılacak oyuncu. Editörün --cook çıktısı ayrı bir derleme
# girdisidir. release.json ve proje kaynakları kurulum klasörüne girmez.
set(CROWENGINE_GAME_PROJECT "" CACHE PATH "project.json içeren güvenilir proje")
set(CROWENGINE_GAME_CONTENT "" CACHE PATH "CrowEngine --cook ile üretilen klasör")
if(NOT EXISTS "${CROWENGINE_GAME_PROJECT}/project.json" OR
   NOT EXISTS "${CROWENGINE_GAME_CONTENT}/game.pak" OR NOT EXISTS "${CROWENGINE_GAME_CONTENT}/release.json")
    message(FATAL_ERROR "CROWENGINE_GAME_PROJECT ve CROWENGINE_GAME_CONTENT gerekli.")
endif()
set(_meta "${CROWENGINE_GAME_CONTENT}/release.json")
set(_pak "${CROWENGINE_GAME_CONTENT}/game.pak")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_meta}")
file(READ "${_meta}" _json)
foreach(key IN ITEMS root version bundleId format name)
    string(JSON _${key} GET "${_json}" "${key}")
endforeach()
string(LENGTH "${_root}" _length)
if(NOT _format STREQUAL "2" OR NOT _length EQUAL 64 OR NOT _root MATCHES "^[0-9a-fA-F]+$")
    message(FATAL_ERROR "MEPAK002 özeti geçersiz.")
endif()
set(CROWENGINE_GAME_NAME "${_name}" CACHE STRING "Oyun dosyasının adı")
set(_game "${CROWENGINE_GAME_NAME}")
if(_game STREQUAL "" OR _game MATCHES "[/\\\\:*\"?<>|;&$#\r\n]" OR _game MATCHES "(^[ .]|[ .]$)" OR
   NOT _bundleId MATCHES "^[A-Za-z0-9-]+([.][A-Za-z0-9-]+)+$" OR NOT _version MATCHES "^[0-9]+[.][0-9]+[.][0-9]+$")
    message(FATAL_ERROR "Oyun dosya adı, paket kimliği veya sürümü (x.y.z) geçersiz.")
endif()
if(NOT CROWENGINE_IPO_SUPPORTED)
    message(FATAL_ERROR "Statik yayın sürümü için LTO/LTCG gerekli: ${CROWENGINE_IPO_ERROR}")
endif()

set(_scripts "${CROWENGINE_GAME_PROJECT}/Scripts")
include("${CMAKE_CURRENT_LIST_DIR}/ShippingScripts.cmake")
crowengine_shipping_sources("${_scripts}" _sources)

add_executable(CrowEngineShipping Apps/Shipping/main.cpp ${_sources})
target_include_directories(CrowEngineShipping PRIVATE "${_scripts}" "${CROWENGINE_GAME_PROJECT}")
target_link_libraries(CrowEngineShipping PRIVATE CrowEngineRuntime)
target_compile_definitions(CrowEngineShipping PRIVATE CROWENGINE_CONTENT_SHA256="${_root}")
set_target_properties(CrowEngineShipping PROPERTIES
    OUTPUT_NAME "${_game}" INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
    LINK_DEPENDS "${_meta};${_pak}")
file(GLOB _licenses "${CMAKE_SOURCE_DIR}/cmake/licenses/*-LICENSE.txt")
list(APPEND _licenses "${CMAKE_SOURCE_DIR}/cmake/THIRD_PARTY.txt")
set(_icon_dir "${CMAKE_SOURCE_DIR}/cmake")
if(EXISTS "${CROWENGINE_GAME_CONTENT}/AppIcon.icns" AND EXISTS "${CROWENGINE_GAME_CONTENT}/AppIcon.ico")
    set(_icon_dir "${CROWENGINE_GAME_CONTENT}")
endif()

# SteamPipe kullanımı SDK'ya bağlı değildir. İstemci API'si yalnız geliştiricinin
# sağladığı resmi SDK ve kendi AppID'siyle eklenir.
set(CROWENGINE_STEAM_SDK "" CACHE PATH "Steamworks SDK içindeki sdk klasörü")
set(CROWENGINE_STEAM_APP_ID "" CACHE STRING "Steam AppID")
if(NOT CROWENGINE_STEAM_SDK STREQUAL "" OR NOT CROWENGINE_STEAM_APP_ID STREQUAL "")
    if(NOT CROWENGINE_STEAM_APP_ID MATCHES "^[1-9][0-9]*$" OR CROWENGINE_STEAM_APP_ID GREATER 4294967295 OR
       NOT EXISTS "${CROWENGINE_STEAM_SDK}/public/steam/steam_api.h")
        message(FATAL_ERROR "Steamworks SDK ve geçerli bir Steam AppID birlikte gerekli.")
    endif()
    target_include_directories(CrowEngineShipping SYSTEM PRIVATE "${CROWENGINE_STEAM_SDK}/public")
    target_compile_definitions(CrowEngineShipping PRIVATE
        CROWENGINE_STEAM_APP_ID=${CROWENGINE_STEAM_APP_ID}u CROWENGINE_STEAM_ID_TEXT="${CROWENGINE_STEAM_APP_ID}")
    set(_redist "${CROWENGINE_STEAM_SDK}/redistributable_bin")
    if(APPLE)
        set(_steam "${_redist}/osx/libsteam_api.dylib")
        target_link_libraries(CrowEngineShipping PRIVATE "${_steam}")
        target_link_options(CrowEngineShipping PRIVATE "LINKER:-rpath,@executable_path" "LINKER:-headerpad_max_install_names")
        add_custom_command(TARGET CrowEngineShipping POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_steam}" "$<TARGET_FILE_DIR:CrowEngineShipping>"
            COMMAND /usr/bin/install_name_tool -change libsteam_api.dylib @executable_path/libsteam_api.dylib
                    "$<TARGET_FILE:CrowEngineShipping>"
            VERBATIM)
    else()
        target_link_libraries(CrowEngineShipping PRIVATE "${_redist}/win64/steam_api64.lib")
        install(FILES "${_redist}/win64/steam_api64.dll" DESTINATION . COMPONENT Game)
    endif()
endif()

if(APPLE)
    target_compile_options(CrowEngineShipping PRIVATE "-ffile-prefix-map=${CROWENGINE_GAME_PROJECT}=game")
    target_link_options(CrowEngineShipping PRIVATE "LINKER:-dead_strip" "LINKER:-exported_symbol,_main")
    set(_icon "${_icon_dir}/AppIcon.icns")
    set_target_properties(CrowEngineShipping PROPERTIES
        MACOSX_BUNDLE TRUE MACOSX_BUNDLE_BUNDLE_NAME "${_game}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${_bundleId}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${_version}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${_version}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
        SKIP_BUILD_RPATH TRUE)
    target_sources(CrowEngineShipping PRIVATE "${_icon}" "${_pak}" ${_licenses})
    set_source_files_properties("${_icon}" "${_pak}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_source_files_properties(${_licenses} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/LICENSES)
    add_custom_command(TARGET CrowEngineShipping POST_BUILD
        COMMAND "${CMAKE_STRIP}" -x "$<TARGET_FILE:CrowEngineShipping>"
        COMMAND /usr/bin/codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:CrowEngineShipping>"
        COMMAND /usr/bin/codesign --verify --strict "$<TARGET_BUNDLE_DIR:CrowEngineShipping>"
        VERBATIM)
    install(TARGETS CrowEngineShipping BUNDLE DESTINATION . COMPONENT Game)
else()
    enable_language(RC)
    string(REPLACE "." "," _version_numbers "${_version}")
    configure_file(cmake/game.rc.in "${CMAKE_CURRENT_BINARY_DIR}/game.rc" @ONLY)
    target_sources(CrowEngineShipping PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/game.rc" cmake/windows.manifest)
    target_link_options(CrowEngineShipping PRIVATE /ENTRY:mainCRTStartup /SUBSYSTEM:WINDOWS /DYNAMICBASE
        /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /OPT:REF /OPT:ICF /INCREMENTAL:NO)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT Game)
    include(InstallRequiredSystemLibraries)
    install(TARGETS CrowEngineShipping RUNTIME DESTINATION . COMPONENT Game)
    install(FILES "${_pak}" DESTINATION . COMPONENT Game)
    install(FILES ${_licenses} DESTINATION LICENSES COMPONENT Game)
    install(DIRECTORY "$<TARGET_FILE_DIR:CrowEngineShipping>/" DESTINATION .
        COMPONENT Game FILES_MATCHING PATTERN "*.dll" PATTERN "CrowEngineCore.dll" EXCLUDE PATTERN "GameScripts.dll" EXCLUDE)
endif()
