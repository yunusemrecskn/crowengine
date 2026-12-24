cmake_minimum_required(VERSION 3.20)

# Windows: bağımlılıklar (SDL2, GLEW, GLM, Box2D) vcpkg.json'dan kurulur. Araç
# zinciri verilmediyse bilinen yerlerde aranır; CrowEngine.bat ilk çalıştırmada
# sabit sürümlü vcpkg'yi %LOCALAPPDATA%\CrowEngine\vcpkg altına kurar.
# (project() çağrısından ÖNCE olmalı.)
if(CMAKE_HOST_WIN32 AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    foreach(_crowengine_vcpkg_root IN ITEMS
            "$ENV{CROWENGINE_VCPKG_ROOT}" "$ENV{LOCALAPPDATA}/CrowEngine/vcpkg" "$ENV{VCPKG_ROOT}")
        if(_crowengine_vcpkg_root AND
           EXISTS "${_crowengine_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")
            file(TO_CMAKE_PATH "${_crowengine_vcpkg_root}/scripts/buildsystems/vcpkg.cmake"
                 _crowengine_vcpkg_toolchain)
            set(CMAKE_TOOLCHAIN_FILE "${_crowengine_vcpkg_toolchain}" CACHE FILEPATH
                "vcpkg araç zinciri")
            break()
        endif()
    endforeach()
endif()

project(CrowEngine VERSION 5.2.0 LANGUAGES CXX C)

# Desteklenen platformlar: macOS ve Windows (editör de oyun da). Oyunlar iki
# platform için de her ikisinden dışa aktarılabilir (dışa aktarma şablonları).
if(NOT APPLE AND NOT WIN32)
    message(FATAL_ERROR
        "CrowEngine yalnız macOS ve Windows'ta derlenir; Linux desteklenmiyor. "
        "Oyunu Windows ya da macOS için bu iki sistemden birinde dışa aktarın.")
endif()

if(MSVC)
    # Kaynaklar UTF-8'dir: /utf-8 olmadan Türkçe arayüz metinleri (ş, ğ, İ...)
    # sistemin kod sayfasıyla okunur ve bozulur.
    add_compile_options(/utf-8)
    # Büyük test ve editör dosyaları (çok şablon örneği) COFF'un 65 bin bölüm
    # sınırını aşar (C1128).
    add_compile_options(/bigobj)
    # /MP: Visual Studio üretecinde proje içinde paralel derleme. Ninja zaten
    # dosya başına paralel derler; derleme önbelleği (sccache, CI) /MP'yi kaldırmaz.
    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        add_compile_options(/MP)
    endif()
    # getenv/sprintf "güvensiz" uyarıları (C4996): standart C işlevleri bilerek
    # kullanılır; _s sürümleri taşınabilir değildir.
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    # Sistem/Homebrew bağımlılıkları genellikle makinenin güncel macOS
    # sürümü için derlenir. Eski bir hedefi zorlamak yanıltıcı bir bundle ve
    # linker uyarıları üretir. Dağıtım CI'ı isterse bunu açıkça override eder.
    execute_process(
        COMMAND /usr/bin/sw_vers -productVersion
        OUTPUT_VARIABLE CROWENGINE_HOST_MACOS_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    string(REGEX MATCH "^[0-9]+\\.[0-9]+"
           CROWENGINE_HOST_MACOS_TARGET "${CROWENGINE_HOST_MACOS_VERSION}")
    if(CROWENGINE_HOST_MACOS_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "${CROWENGINE_HOST_MACOS_TARGET}"
            CACHE STRING "Minimum supported macOS version")
    endif()
endif()

option(CROWENGINE_BUILD_EDITOR "Build the editor-enabled executable" ON)
option(CROWENGINE_ENABLE_OPENGL "Build the OpenGL render backend" ON)
option(CROWENGINE_ENABLE_METAL  "Build the Metal render backend (macOS only)" ${APPLE})
option(CROWENGINE_ENABLE_VULKAN "Build the Vulkan render backend" ON)

if(CROWENGINE_ENABLE_METAL AND NOT APPLE)
    message(WARNING "Metal backend yalnizca macOS'ta derlenebilir; kapatiliyor.")
    set(CROWENGINE_ENABLE_METAL OFF CACHE BOOL "" FORCE)
endif()
if(APPLE)
    enable_language(OBJCXX)
endif()
option(CROWENGINE_ENABLE_WARNINGS "Enable useful compiler warnings" ON)
option(CROWENGINE_ENABLE_SANITIZERS "Enable Address/UndefinedBehavior sanitizers" OFF)
option(CROWENGINE_BUILD_BENCH "Build the CrowEngineRenderBench measurement tool" ON)
# Release'te bağlama zamanı iyileştirmesi (LTO / MSVC LTCG). CI'ın test derlemesi
# kapatır: editör kütüphanesini bağlayan her test programı, bağlanırken onun
# kodunu yeniden üretiyordu (Windows CI'da son derlemeden sonra ~3,5 dk yalnız
# bağlama; Debug'da 17 sn). Dağıtım (paket) derlemeleri açık kalır.
option(CROWENGINE_IPO "Release'te LTO/LTCG (bağlama zamanı iyileştirmesi)" ON)

option(CROWENGINE_SHIPPING "Statik, doğrulamalı oyun dağıtımı (tools/ship_game.py)" OFF)
option(CROWENGINE_PUBLISHER_KIT "Kurulu editör için statik yayın kitaplıklarını hazırla" OFF)
if(CROWENGINE_PUBLISHER_KIT)
    set(CROWENGINE_SHIPPING ON)
endif()
if(CROWENGINE_SHIPPING)
    if(NOT (APPLE OR MSVC) OR CROWENGINE_ENABLE_SANITIZERS)
        message(FATAL_ERROR "Yayın sürümü macOS veya Windows/MSVC Release gerektirir.")
    endif()
    set(CROWENGINE_DIST ON)
    set(CROWENGINE_BUILD_EDITOR OFF)
    # Özel shader'lar ve GPU parçacıkları editörde paketlenir.
    set(CROWENGINE_ENABLE_SHADER_COMPILER OFF)
    set(BUILD_TESTING OFF)
    if(CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_CONFIGURATION_TYPES "Release" CACHE STRING "Shipping" FORCE)
    elseif(NOT CMAKE_BUILD_TYPE STREQUAL "Release")
        message(FATAL_ERROR "Yayın sürümü için -DCMAKE_BUILD_TYPE=Release gerekli.")
    endif()
    # Üçüncü taraf kaynak kodunun __FILE__ yolları da derleme makinesini göstermesin.
    if(MSVC)
        add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/GS>" "$<$<COMPILE_LANGUAGE:C,CXX>:/guard:cf>")
    else()
        add_compile_options(-fstack-protector-strong -fvisibility=hidden
            "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=." "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")
    endif()
endif()

include(CTest)
include(CheckIPOSupported)

# ---- Dependencies -----------------------------------------------------------
find_package(SDL2 CONFIG QUIET)
if(NOT SDL2_FOUND)
    find_package(SDL2 REQUIRED)
endif()

# Render API dependencies are discovered only when their backend is requested.
# Vulkan is an optional enhancement in the default configuration: machines
# without an SDK can still build with OpenGL/Metal instead of failing configure.
if(CROWENGINE_ENABLE_OPENGL)
    find_package(GLEW REQUIRED)
    find_package(OpenGL REQUIRED)
endif()

if(CROWENGINE_ENABLE_VULKAN)
    find_package(Vulkan QUIET)
    if(NOT Vulkan_FOUND OR NOT TARGET Vulkan::Vulkan)
        message(WARNING
            "Vulkan SDK bulunamadi; Vulkan backend kapatiliyor. "
            "OpenGL veya Metal ile devam edilecek.")
        set(CROWENGINE_ENABLE_VULKAN OFF CACHE BOOL
            "Build the Vulkan render backend" FORCE)
    endif()
endif()

if(NOT CROWENGINE_ENABLE_OPENGL AND
   NOT CROWENGINE_ENABLE_METAL AND
   NOT CROWENGINE_ENABLE_VULKAN)
    message(FATAL_ERROR
        "En az bir render backend etkin olmali: OpenGL, Metal veya Vulkan.")
endif()

# Box2D 3.1: motorun fizik kodu ve script API'si bu sürüme bağlıdır. macOS'ta
# depodaki kaynak (ThirdParty/box2d) derlenir; Homebrew'un daha yeni
# Box2D'si (3.2+, API'si farklı) derlemeyi bozamaz. Windows'ta vcpkg aynı
# sürümü kurar. Sistem kütüphanesi seçilirse sürüm burada denetlenir.
if(WIN32)
    set(_crowengine_system_box2d_default ON)
else()
    set(_crowengine_system_box2d_default OFF)
endif()
option(CROWENGINE_SYSTEM_BOX2D "Box2D'yi sistemden/vcpkg'den al (kapalı: ThirdParty/box2d)"
       ${_crowengine_system_box2d_default})
if(CROWENGINE_SYSTEM_BOX2D)
    set(BOX2D_ROOT "" CACHE PATH "Box2D v3 installation prefix")
    if(BOX2D_ROOT)
        list(PREPEND CMAKE_PREFIX_PATH "${BOX2D_ROOT}")
    endif()
    find_package(box2d CONFIG REQUIRED)
    if(box2d_VERSION AND (box2d_VERSION VERSION_LESS 3.1 OR box2d_VERSION VERSION_GREATER_EQUAL 3.2))
        message(FATAL_ERROR
            "Box2D ${box2d_VERSION} bulundu; motor Box2D 3.1 ister. "
            "-DCROWENGINE_SYSTEM_BOX2D=OFF ile depodaki 3.1.1 kullanılır.")
    endif()
else()
    add_subdirectory(ThirdParty/box2d)
endif()
# Box2D başlıkları sistem öneklerinden (ör. /opt/homebrew/include) önce gelir:
# orada başka bir Box2D sürümünün başlıkları bulunabilir. Dizin düzeyindeki
# ayar bütün hedeflere, CrowEngineRuntime'ınki script SDK'sına uygulanır.
# Jolt Physics 5.7 (3D fizik): her zaman depodaki kaynak (ThirdParty/JoltPhysics).
add_subdirectory(ThirdParty/JoltPhysics)

get_target_property(_crowengine_box2d_inc box2d::box2d INTERFACE_INCLUDE_DIRECTORIES)
if(_crowengine_box2d_inc)
    include_directories(BEFORE SYSTEM ${_crowengine_box2d_inc})
endif()
# GLM yalnız başlık dosyalarıdır; hedefi varsa (vcpkg, Homebrew) bağlanır.
find_package(glm CONFIG QUIET)

# ---- Kullanıcı shader'ları (.shader) ------------------------------------------
# Godot benzeri shader dili: kullanıcı kodu GLSL 450 şablonuna sarılır,
# glslang ile SPIR-V'ye derlenir (Vulkan), SPIRV-Cross ile GLSL 330 (OpenGL) ve
# MSL'e (Metal) çevrilir. Böylece üç backend aynı derlenmiş kodu çalıştırır.
# Derleyici bulunamazsa özellik kapanır: materyalli çizimler varsayılan
# shader'la yapılır, motor yine derlenir.
option(CROWENGINE_ENABLE_SHADER_COMPILER "Kullanıcı shader'larını (.shader) derle" ON)
set(CROWENGINE_SHADER_COMPILER_LIBS)
if(CROWENGINE_ENABLE_SHADER_COMPILER)
    find_package(glslang CONFIG QUIET)
    if(NOT TARGET glslang::glslang OR NOT TARGET glslang::SPIRV)
        message(WARNING "glslang bulunamadi; kullanici shader'lari kapatiliyor.")
        set(CROWENGINE_ENABLE_SHADER_COMPILER OFF)
    endif()
endif()
if(CROWENGINE_ENABLE_SHADER_COMPILER)
    find_package(spirv_cross_core CONFIG QUIET)
    find_package(spirv_cross_glsl CONFIG QUIET)
    if(APPLE)
        find_package(spirv_cross_msl CONFIG QUIET)
    endif()
    if(NOT TARGET spirv-cross-glsl OR (APPLE AND NOT TARGET spirv-cross-msl))
        # Sistemde yoksa sabit sürüm kaynaktan derlenir (yalnız gereken kısımlar).
        include(FetchContent)
        set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_HLSL OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_CPP OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_STATIC ON CACHE BOOL "" FORCE)
        set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
        FetchContent_Declare(spirv_cross
            GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
            GIT_TAG        vulkan-sdk-1.4.350.1
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(spirv_cross)
    endif()
    list(APPEND CROWENGINE_SHADER_COMPILER_LIBS
        glslang::glslang glslang::SPIRV spirv-cross-core spirv-cross-glsl)
    if(TARGET glslang::glslang-default-resource-limits)
        list(APPEND CROWENGINE_SHADER_COMPILER_LIBS glslang::glslang-default-resource-limits)
    endif()
    if(APPLE)
        list(APPEND CROWENGINE_SHADER_COMPILER_LIBS spirv-cross-msl)
    endif()
endif()

# SDL2main bağlanmaz: bütün programlar (editör, testler, araçlar) kendi
# main()'ini tanımlar ve SDL_MAIN_HANDLED ile SDL'nin main'i SDL_main'e
# çevirmesi kapatılır (bkz. CrowEngineRuntime tanımları). Windows'ta testlerdeki
# "int main()" aksi halde SDL_main imzasıyla çakışıp bağlanamıyordu.
set(CROWENGINE_SDL_LIBS)
if(TARGET SDL2::SDL2)
    list(APPEND CROWENGINE_SDL_LIBS SDL2::SDL2)
elseif(TARGET SDL2::SDL2-static)
    list(APPEND CROWENGINE_SDL_LIBS SDL2::SDL2-static)
else()
    list(APPEND CROWENGINE_SDL_LIBS ${SDL2_LIBRARIES})
endif()

# ---- Vendored Dear ImGui ----------------------------------------------------
add_library(crowengine_imgui STATIC EXCLUDE_FROM_ALL
    ThirdParty/imgui/imgui.cpp
    ThirdParty/imgui/imgui_draw.cpp
    ThirdParty/imgui/imgui_tables.cpp
    ThirdParty/imgui/imgui_widgets.cpp
    ThirdParty/imgui/imgui_demo.cpp
    ThirdParty/imgui/backends/imgui_impl_sdl2.cpp
)
if(CROWENGINE_ENABLE_OPENGL)
    target_sources(crowengine_imgui PRIVATE
        ThirdParty/imgui/backends/imgui_impl_opengl3.cpp)
endif()
if(CROWENGINE_ENABLE_METAL)
    target_sources(crowengine_imgui PRIVATE
        ThirdParty/imgui/backends/imgui_impl_metal.mm)
endif()
if(CROWENGINE_ENABLE_VULKAN)
    target_sources(crowengine_imgui PRIVATE
        ThirdParty/imgui/backends/imgui_impl_vulkan.cpp)
endif()
target_include_directories(crowengine_imgui
    PUBLIC
        ThirdParty/imgui
        ThirdParty/imgui/backends
        ${SDL2_INCLUDE_DIRS}
)
target_link_libraries(crowengine_imgui PUBLIC ${CROWENGINE_SDL_LIBS})
if(CROWENGINE_ENABLE_OPENGL)
    target_link_libraries(crowengine_imgui PUBLIC OpenGL::GL)
endif()
if(CROWENGINE_ENABLE_VULKAN)
    target_link_libraries(crowengine_imgui PUBLIC Vulkan::Vulkan)
endif()

# ---- Engine library ---------------------------------------------------------
# Motor = Engine/ (katmanlar: docs/MIMARI.md, tools/check_layers.py). Include
# kökü Engine/'dır: "Core/Log.h", "Scene/Scene.h", <Engine.h>.
# Editör (Editor/) ayrı bir kütüphanedir (crowengine_editor); oyuna girmez.
file(GLOB_RECURSE CROWENGINE_ALL_CPP CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Engine/*.cpp")
file(GLOB_RECURSE CROWENGINE_EDITOR_CPP CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Editor/*.cpp")
if(NOT CROWENGINE_ENABLE_OPENGL)
    list(REMOVE_ITEM CROWENGINE_ALL_CPP
        "${CMAKE_SOURCE_DIR}/Engine/RHI/GLDevice.cpp")
endif()
if(NOT CROWENGINE_ENABLE_VULKAN)
    list(REMOVE_ITEM CROWENGINE_ALL_CPP
        "${CMAKE_SOURCE_DIR}/Engine/RHI/VulkanDevice.cpp")
endif()

set(CROWENGINE_BACKEND_SOURCES)
if(CROWENGINE_ENABLE_METAL)
    list(APPEND CROWENGINE_BACKEND_SOURCES Engine/RHI/MetalDevice.mm)
endif()

# Script host: projelerin C++ script'leri ayrı bir modüle derlenip çalışırken
# yüklenir (Editor/ScriptBuilder, Gameplay/ScriptModule).
#   macOS   : motor çalıştırılabilir dosyanın içinde, sembolleri dışa açık
#   Windows : motor CrowEngineCore.dll; editör, oyun çalıştırıcısı ve script
#             DLL'leri onu kullanır (yeniden adlandırılan oyun .exe'si de)
# Diğer platformlarda örnek oyunun script'leri uygulamaya gömülür.
set(CROWENGINE_SCRIPT_HOST OFF)
set(CROWENGINE_CORE_SHARED OFF)
# macOS: 3.24 WHOLE_ARCHIVE bağlama, 3.27 editörün $<COMPILE_ONLY:...> bağı için.
if(CROWENGINE_SHIPPING)
    list(REMOVE_ITEM CROWENGINE_ALL_CPP
        "${CMAKE_SOURCE_DIR}/Engine/Runtime/DebugServer.cpp"
        "${CMAKE_SOURCE_DIR}/Engine/Runtime/DebugLink.cpp"
        "${CMAKE_SOURCE_DIR}/Engine/Platform/Socket.cpp")
elseif(APPLE AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.27)
    set(CROWENGINE_SCRIPT_HOST ON)
elseif(WIN32 AND MSVC)
    set(CROWENGINE_SCRIPT_HOST ON)
    set(CROWENGINE_CORE_SHARED ON)
endif()

if(CROWENGINE_CORE_SHARED)
    add_library(CrowEngineRuntime SHARED ${CROWENGINE_ALL_CPP} ${CROWENGINE_BACKEND_SOURCES})
    # Fonksiyonlar otomatik dışa açılır; statik verisi olan sınıflar
    # CROWENGINE_API ile işaretlidir (Core/Export.h).
    set_target_properties(CrowEngineRuntime PROPERTIES
        OUTPUT_NAME CrowEngineCore
        WINDOWS_EXPORT_ALL_SYMBOLS ON)
    target_compile_definitions(CrowEngineRuntime
        PRIVATE CROWENGINE_BUILDING_CORE
        PUBLIC  CROWENGINE_CORE_DLL)
    # Dışa açık sınıflardaki STL üyeleri için (C4251/C4275) uyarılar.
    target_compile_options(CrowEngineRuntime PUBLIC /wd4251 /wd4275)
    # Sanal tablosu olan CROWENGINE_API sınıfları (Application) hem dllexport
    # hem otomatik .def ile dışa açılır; bağlayıcı aynı sembolün ikinci
    # kaydını yok sayar (LNK4197). İki yol da gerekli: dllexport satır içi
    # üyeleri de DLL'e koyar, .def geri kalan her şeyi.
    target_link_options(CrowEngineRuntime PRIVATE /IGNORE:4197)
else()
    add_library(CrowEngineRuntime STATIC ${CROWENGINE_ALL_CPP} ${CROWENGINE_BACKEND_SOURCES})
endif()

# Güncelleme denetimi: yayın sayfasının JSON adresi (GitHub releases/latest
# biçimi). Boşsa editör güncelleme denetlemez.
set(CROWENGINE_UPDATE_URL "https://api.github.com/repos/MemoryHearth/CrowEngine/releases/latest"
    CACHE STRING "Yeni sürüm denetimi için yayın JSON adresi (boş = kapalı)")
set_property(SOURCE Editor/Tools/UpdateChecker.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    CROWENGINE_UPDATE_URL="${CROWENGINE_UPDATE_URL}")
# Dışa aktarma şablonlarının indirme adresi ({version}: 5.2.0, {platform}:
# macOS | Windows). Yayına tools/package_mac.sh ve tools/windows/CrowEngine.ps1
# çıktıları (CrowEngine-<sürüm>-templates-<platform>.zip) yüklenir. Boşsa
# editör yalnız dosyadan kurar.
set(CROWENGINE_TEMPLATES_URL
    "https://github.com/MemoryHearth/CrowEngine/releases/download/v{version}/CrowEngine-{version}-templates-{platform}.zip"
    CACHE STRING "Dışa aktarma şablonu indirme adresi (boş = yalnız dosyadan kurulum)")
set_property(SOURCE Editor/Tools/Export/ExportTemplates.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    CROWENGINE_TEMPLATES_URL="${CROWENGINE_TEMPLATES_URL}")

# Dağıtım derlemesi (paketlenmiş uygulama): motor verileri yalnız uygulamanın
# içinden okunur; geliştiricinin kaynak ağacına giden yol ikili dosyaya girmez.
option(CROWENGINE_DIST "Dağıtım derlemesi (kaynak ağacı yolu gömülmez)" OFF)
if(NOT CROWENGINE_DIST AND NOT CROWENGINE_SHIPPING)
    set_property(SOURCE Engine/Platform/PlatformPaths.cpp Editor/Tools/Export/Publisher.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS
        CROWENGINE_DEV_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endif()
target_include_directories(CrowEngineRuntime
    PUBLIC
        ${CMAKE_SOURCE_DIR}/Engine
)
target_include_directories(CrowEngineRuntime SYSTEM
    PUBLIC
        ${CMAKE_SOURCE_DIR}/ThirdParty
        ${SDL2_INCLUDE_DIRS}
)
if(_crowengine_box2d_inc)
    target_include_directories(CrowEngineRuntime SYSTEM BEFORE PUBLIC ${_crowengine_box2d_inc})
endif()
target_link_libraries(CrowEngineRuntime
    PUBLIC
        ${CROWENGINE_SDL_LIBS}
        box2d::box2d
)
# 3D fizik (Engine/Physics/PhysicsWorld3D.cpp). Jolt başlıkları yalnız orada;
# script SDK'sı ve motor başlıkları Jolt'u görmez.
target_link_libraries(CrowEngineRuntime PRIVATE Jolt::Jolt)
if(CROWENGINE_SHADER_COMPILER_LIBS)
    # Derleyici yalnız motorun içinde kullanılır (Renderer/ShaderCompiler.cpp).
    target_link_libraries(CrowEngineRuntime PRIVATE ${CROWENGINE_SHADER_COMPILER_LIBS})
endif()
if(TARGET glm::glm)
    target_link_libraries(CrowEngineRuntime PUBLIC glm::glm)
endif()
if(CROWENGINE_ENABLE_OPENGL)
    target_link_libraries(CrowEngineRuntime PUBLIC GLEW::GLEW OpenGL::GL)
endif()
if(CROWENGINE_ENABLE_VULKAN)
    target_link_libraries(CrowEngineRuntime PUBLIC Vulkan::Vulkan)
endif()
if(APPLE)
    if(CROWENGINE_ENABLE_OPENGL)
        target_compile_definitions(CrowEngineRuntime PUBLIC GL_SILENCE_DEPRECATION)
    endif()
    target_link_libraries(CrowEngineRuntime PUBLIC "-framework Cocoa")
elseif(WIN32)
    target_link_libraries(CrowEngineRuntime PUBLIC ole32 shell32 ws2_32)   # ws2_32: LocalSocket (C2.8)
endif()

if(CROWENGINE_ENABLE_METAL)
    # A single source drives both offline libraries and the runtime fallback.
    set(CROWENGINE_METAL_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated/metal")
    file(MAKE_DIRECTORY "${CROWENGINE_METAL_GENERATED}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/batch.metal"
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/cull.metal"
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/bloom.metal"
        "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/three_d.metal")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/batch.metal" CROWENGINE_METAL_SOURCE)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/cull.metal" CROWENGINE_METAL_CULL_SOURCE)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/bloom.metal" CROWENGINE_METAL_BLOOM_SOURCE)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/three_d.metal" CROWENGINE_METAL_THREE_D_SOURCE)
    configure_file(cmake/metal_shader_source.h.in
        "${CROWENGINE_METAL_GENERATED}/metal_shader_source.h" @ONLY)
    target_include_directories(CrowEngineRuntime PRIVATE "${CROWENGINE_METAL_GENERATED}")
    find_program(CROWENGINE_XCRUN xcrun)
    set(CROWENGINE_METAL_XCRUN_OPTIONS)
    if(CROWENGINE_XCRUN)
        # Recent Xcode installations can expose a launcher without the actual
        # downloadable Metal toolchain. Finding the launcher is insufficient.
        execute_process(COMMAND "${CROWENGINE_XCRUN}" --sdk macosx metal --version
            RESULT_VARIABLE CROWENGINE_METAL_COMPILER_RESULT
            OUTPUT_QUIET ERROR_QUIET)
        if(NOT CROWENGINE_METAL_COMPILER_RESULT EQUAL 0)
            # The downloadable toolchain may be installed without replacing
            # Xcode's default launcher. Resolve its registered identifier.
            execute_process(COMMAND xcodebuild -showComponent MetalToolchain -json
                OUTPUT_VARIABLE CROWENGINE_METAL_COMPONENT
                RESULT_VARIABLE CROWENGINE_METAL_COMPONENT_RESULT ERROR_QUIET)
            if(CROWENGINE_METAL_COMPONENT_RESULT EQUAL 0)
                string(JSON CROWENGINE_METAL_TOOLCHAIN ERROR_VARIABLE CROWENGINE_METAL_JSON_ERROR
                    GET "${CROWENGINE_METAL_COMPONENT}" toolchainIdentifier)
                if(NOT CROWENGINE_METAL_JSON_ERROR)
                    set(CROWENGINE_METAL_XCRUN_OPTIONS --toolchain "${CROWENGINE_METAL_TOOLCHAIN}")
                    execute_process(COMMAND "${CROWENGINE_XCRUN}" ${CROWENGINE_METAL_XCRUN_OPTIONS}
                        --sdk macosx metal --version RESULT_VARIABLE CROWENGINE_METAL_COMPILER_RESULT
                        OUTPUT_QUIET ERROR_QUIET)
                endif()
            endif()
        endif()
    endif()
    if(CROWENGINE_XCRUN AND CROWENGINE_METAL_COMPILER_RESULT EQUAL 0)
        set(CROWENGINE_METAL_LIBRARIES)
        foreach(VARIANT IN ITEMS batch ordinary indexed cull bloom three_d)
            set(CROWENGINE_METAL_DEFINES)
            if(VARIANT STREQUAL "ordinary")
                list(APPEND CROWENGINE_METAL_DEFINES -DCROWENGINE_ORDINARY_SPRITES=1)
            elseif(VARIANT STREQUAL "indexed")
                list(APPEND CROWENGINE_METAL_DEFINES -DCROWENGINE_INDEXED_TEXTURES=1)
            endif()
            set(CROWENGINE_METAL_INPUT batch)
            if(VARIANT STREQUAL "cull" OR VARIANT STREQUAL "bloom" OR VARIANT STREQUAL "three_d")
                set(CROWENGINE_METAL_INPUT "${VARIANT}")
            endif()
            add_custom_command(OUTPUT "${CROWENGINE_METAL_GENERATED}/${VARIANT}.metallib"
                COMMAND "${CROWENGINE_XCRUN}" ${CROWENGINE_METAL_XCRUN_OPTIONS} --sdk macosx metal -std=macos-metal2.3
                    ${CROWENGINE_METAL_DEFINES} -c
                    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RHI/shaders/${CROWENGINE_METAL_INPUT}.metal"
                    -o "${CROWENGINE_METAL_GENERATED}/${VARIANT}.air"
                COMMAND "${CROWENGINE_XCRUN}" ${CROWENGINE_METAL_XCRUN_OPTIONS} --sdk macosx metallib
                    "${CROWENGINE_METAL_GENERATED}/${VARIANT}.air"
                    -o "${CROWENGINE_METAL_GENERATED}/${VARIANT}.metallib"
                DEPENDS "Engine/RHI/shaders/${CROWENGINE_METAL_INPUT}.metal" VERBATIM)
            list(APPEND CROWENGINE_METAL_LIBRARIES "${CROWENGINE_METAL_GENERATED}/${VARIANT}.metallib")
        endforeach()
        add_custom_command(OUTPUT "${CROWENGINE_METAL_GENERATED}/metal_shader_library.h"
            COMMAND "${CMAKE_COMMAND}" "-DLIBRARY_DIR=${CROWENGINE_METAL_GENERATED}"
                "-DOUTPUT=${CROWENGINE_METAL_GENERATED}/metal_shader_library.h"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedMetal.cmake"
            DEPENDS ${CROWENGINE_METAL_LIBRARIES} cmake/EmbedMetal.cmake VERBATIM)
        target_sources(CrowEngineRuntime PRIVATE "${CROWENGINE_METAL_GENERATED}/metal_shader_library.h")
        target_compile_definitions(CrowEngineRuntime PRIVATE CROWENGINE_METAL_OFFLINE=1)
    else()
        message(STATUS "Metal offline toolchain unavailable: using embedded canonical MSL")
    endif()
    # imgui'nin Metal arka ucu ve MetalDevice.mm ARC ile yazilmistir.
    # Yeni SDK başlıklarının eski deployment target'ları için ürettiği
    # binlerce sistem uyarısı motorun kendi uyarılarını görünmez kılmamalı.
    set(CROWENGINE_OBJCXX_SYSTEM_WARNING_FLAGS
        -Wno-nullability-extension
        -Wno-variadic-macro-arguments-omitted
        -Wno-unguarded-availability-new
        -Wno-invalid-utf8
        -Wno-missing-method-return-type
        -Wno-unused-parameter
        -Wno-gnu-anonymous-struct
        -Wno-nested-anon-types
        -Wno-variadic-macros
        -Wno-deprecated-declarations
        -Wno-zero-length-array)
    set_source_files_properties(
        Engine/RHI/MetalDevice.mm
        Editor/ImGuiBackend/ImGuiBackendMetal.mm
        ThirdParty/imgui/backends/imgui_impl_metal.mm
        PROPERTIES COMPILE_OPTIONS
        "-fobjc-arc;${CROWENGINE_OBJCXX_SYSTEM_WARNING_FLAGS}")
    target_link_libraries(CrowEngineRuntime PUBLIC
        "-framework Metal"
        "-framework MetalKit"
        "-framework QuartzCore"
        "-framework Foundation"
        "-framework Cocoa")
    target_link_libraries(crowengine_imgui PUBLIC
        "-framework Metal"
        "-framework QuartzCore")
endif()

if(APPLE)
    set_source_files_properties(Editor/Tools/NativeFileDialogMac.mm Editor/Shell/NativeMenuMac.mm
        PROPERTIES COMPILE_OPTIONS
        "-fobjc-arc;${CROWENGINE_OBJCXX_SYSTEM_WARNING_FLAGS}")
    # miniaudio'nun CoreAudio sistem başlıkları C++ pedantic modunda yüzlerce
    # nullability uyarısı üretir; uygulama kodunun uyarıları açık kalır.
    set_source_files_properties(Audio/AudioEngine.cpp
        PROPERTIES COMPILE_OPTIONS
        "-Wno-nullability-extension;-Wno-variadic-macro-arguments-omitted")
endif()

# ---- Render backends --------------------------------------------------------
target_compile_definitions(CrowEngineRuntime PUBLIC
    SDL_MAIN_HANDLED
    CROWENGINE_HAS_OPENGL=$<IF:$<BOOL:${CROWENGINE_ENABLE_OPENGL}>,1,0>
    CROWENGINE_HAS_METAL=$<IF:$<BOOL:${CROWENGINE_ENABLE_METAL}>,1,0>
    CROWENGINE_HAS_VULKAN=$<IF:$<BOOL:${CROWENGINE_ENABLE_VULKAN}>,1,0>
    CROWENGINE_HAS_SHADER_COMPILER=$<IF:$<BOOL:${CROWENGINE_ENABLE_SHADER_COMPILER}>,1,0>
)
# Sürüm yalnız motorun kendi kaynaklarında: script SDK'sının bayraklarına
# girerse her sürümde bütün script'ler gereksiz yere yeniden derlenirdi.
target_compile_definitions(CrowEngineRuntime PRIVATE CROWENGINE_VERSION="${PROJECT_VERSION}")

if(CROWENGINE_ENABLE_WARNINGS)
    if(MSVC)
        target_compile_options(CrowEngineRuntime PRIVATE /W4 /permissive-)
    else()
        target_compile_options(CrowEngineRuntime PRIVATE
            -Wall -Wextra -Wpedantic
        )
    endif()
endif()

if(CROWENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(CrowEngineRuntime PUBLIC
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(CrowEngineRuntime PUBLIC -fsanitize=address,undefined)
endif()

if(CROWENGINE_IPO)
    check_ipo_supported(RESULT CROWENGINE_IPO_SUPPORTED OUTPUT CROWENGINE_IPO_ERROR)
else()
    set(CROWENGINE_IPO_SUPPORTED FALSE)
endif()
# Windows'ta motor DLL'i IPO'suz: /GL nesneleri LTCG ara biçimindedir ve
# WINDOWS_EXPORT_ALL_SYMBOLS'un sembol tarayıcısı onları okuyamaz
# ("unrecognized file format"). Editör ve oyun çalıştırıcısı IPO ile derlenir.
if(CROWENGINE_IPO_SUPPORTED AND NOT CROWENGINE_CORE_SHARED)
    set_property(TARGET CrowEngineRuntime PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()

if(CROWENGINE_SHIPPING)
    target_compile_definitions(CrowEngineRuntime PUBLIC CROWENGINE_SHIPPING=1)
    if(CROWENGINE_PUBLISHER_KIT)
        include(cmake/InstallPublisher.cmake)
    else()
        include(cmake/Shipping.cmake)
    endif()
    return()
endif()

# ---- Editör kütüphanesi -----------------------------------------------------
# ImGui editörü, arayüz arka uçları, script derleyici ve dışa aktarıcı. Yalnız
# editöre ve testlere bağlanır; oyun çalıştırıcısı (CrowEnginePlayer) ImGui'siz
# kalır. Windows'ta motoru CrowEngineCore.dll'den kullanır.
add_library(crowengine_editor STATIC ${CROWENGINE_EDITOR_CPP})
if(APPLE)
    target_sources(crowengine_editor PRIVATE Editor/Tools/NativeFileDialogMac.mm)
    target_sources(crowengine_editor PRIVATE Editor/Shell/NativeMenuMac.mm)
endif()
if(CROWENGINE_ENABLE_METAL)
    target_sources(crowengine_editor PRIVATE Editor/ImGuiBackend/ImGuiBackendMetal.mm)
endif()
target_link_libraries(crowengine_editor PUBLIC crowengine_imgui)
# Editör başlıkları depo kökünden: "Editor/App/EditorApp.h".
target_include_directories(crowengine_editor PUBLIC ${CMAKE_SOURCE_DIR})
if(APPLE AND CROWENGINE_SCRIPT_HOST)
    # Çalıştırıcılar runtime'ı WHOLE_ARCHIVE ile bağlar ve CMake aynı
    # kütüphanenin bir de düz bağlanmasını reddeder: editör yalnız kullanım
    # gereksinimlerini alır, runtime'ı her son hedef kendi biçimiyle bağlar.
    target_link_libraries(crowengine_editor PUBLIC "$<COMPILE_ONLY:CrowEngineRuntime>")
else()
    target_link_libraries(crowengine_editor PUBLIC CrowEngineRuntime)
endif()
target_compile_definitions(crowengine_editor PRIVATE CROWENGINE_VERSION="${PROJECT_VERSION}")
if(CROWENGINE_ENABLE_WARNINGS)
    if(MSVC)
        target_compile_options(crowengine_editor PRIVATE /W4 /permissive-)
    else()
        target_compile_options(crowengine_editor PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
if(CROWENGINE_IPO_SUPPORTED)
    set_property(TARGET crowengine_editor PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()

# ---- Editor / runtime executable -------------------------------------------
# ---- Gömülü oyun (yalnız script host'suz derleme) ------------------------------
# Motor oyun tanımaz: kullanıcı projelerinin script'lerini editör derler
# (Editor/ScriptBuilder), oyun çalışırken yükler. Script host'u olmayan
# platformlarda (macOS/Windows dışı) script'ler uygulamaya gömülmek zorundadır;
# hangi oyunun gömüleceği bir yapılandırma seçeneğidir.
# Scripts/ altındaki .cpp'ler bilerek statik kütüphaneye DEĞİL doğrudan
# çalıştırılabilir hedefe eklenir: CROWENGINE_REGISTER_SCRIPT yalnız bir global
# nesne yarattığından, statik kütüphanede kalsalardı bağlayıcı "kimse
# kullanmıyor" deyip obje dosyasını atar ve script hiç kaydolmazdı.
set(CROWENGINE_EMBEDDED_GAME_DIR "${CMAKE_SOURCE_DIR}/templates/sonfener" CACHE PATH
    "Script host'suz derlemede uygulamaya gömülen oyunun proje klasörü")
file(GLOB CROWENGINE_EMBEDDED_GAME_SCRIPTS CONFIGURE_DEPENDS "${CROWENGINE_EMBEDDED_GAME_DIR}/Scripts/*.cpp")

# ---- Script'ler: projeye özel modül (C++ hot reload) -------------------------
if(CROWENGINE_SCRIPT_HOST)
    message(STATUS "Script'ler: proje modülü (script host)")
    target_compile_definitions(CrowEngineRuntime PUBLIC CROWENGINE_SCRIPT_HOST=1)

    # Windows: Türkçe karakterli yollar için UTF-8 kod sayfası (manifest).
    set(CROWENGINE_HOST_EXTRA_SOURCES)
    if(WIN32)
        configure_file(cmake/app.rc.in "${CMAKE_BINARY_DIR}/app.rc" @ONLY)
        list(APPEND CROWENGINE_HOST_EXTRA_SOURCES
            "${CMAKE_SOURCE_DIR}/cmake/windows.manifest"
            "${CMAKE_BINARY_DIR}/app.rc")
    elseif(APPLE)
        list(APPEND CROWENGINE_HOST_EXTRA_SOURCES "${CMAKE_SOURCE_DIR}/cmake/AppIcon.icns")
    endif()

    # Giriş noktaları (B10d): editör ve oyun çalıştırıcısı; ortak oyun yolu Runtime/GameLauncher.
    if(CROWENGINE_BUILD_EDITOR)
        add_executable(CrowEngine Apps/Editor/main.cpp ${CROWENGINE_HOST_EXTRA_SOURCES})
    else()
        add_executable(CrowEngine Apps/Player/main.cpp ${CROWENGINE_HOST_EXTRA_SOURCES})
    endif()
    add_executable(CrowEnginePlayer Apps/Player/main.cpp ${CROWENGINE_HOST_EXTRA_SOURCES})

    if(APPLE)
        # Script'ler Box2D ve SDL fonksiyonlarını doğrudan çağırabilir. Bu
        # kütüphaneler statikse (dağıtım derlemesi) motorun kullanmadığı
        # fonksiyonları da uygulamada kalmalı; paylaşımlıysa (Homebrew) zaten var.
        set(CROWENGINE_SCRIPT_HOST_FORCE_LOAD)
        foreach(_lib IN ITEMS box2d::box2d SDL2::SDL2-static SDL2::SDL2)
            if(TARGET ${_lib})
                get_target_property(_type ${_lib} TYPE)
                if(_type STREQUAL "STATIC_LIBRARY")
                    list(APPEND CROWENGINE_SCRIPT_HOST_FORCE_LOAD "LINKER:-force_load,$<TARGET_FILE:${_lib}>")
                endif()
            endif()
        endforeach()
        foreach(_host IN ITEMS CrowEngine CrowEnginePlayer)
            # WHOLE_ARCHIVE: kullanılmayan motor nesneleri de girer (script'ler
            # çağırabilir). export_dynamic: IPO/LTO dışa açık sembolleri silmesin.
            target_link_libraries(${_host} PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,CrowEngineRuntime>")
            set_target_properties(${_host} PROPERTIES ENABLE_EXPORTS ON)
            target_link_options(${_host} PRIVATE "LINKER:-export_dynamic" ${CROWENGINE_SCRIPT_HOST_FORCE_LOAD})
        endforeach()
        set_target_properties(CrowEnginePlayer PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_BUNDLE_NAME "CrowEngine Player"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.crowengine.player"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
            BUILD_RPATH "/opt/homebrew/lib"
            INSTALL_RPATH "@executable_path/../Frameworks")
        set(_player_location "$<TARGET_BUNDLE_DIR:CrowEnginePlayer>")
    else()
        target_link_libraries(CrowEngine PRIVATE CrowEngineRuntime)
        target_link_libraries(CrowEnginePlayer PRIVATE CrowEngineRuntime)
        if(MSVC)
            # Oyun çalıştırıcısı her yapılandırmada penceresiz açılır (oynayan
            # kişi konsol görmez); günlük dosyaya yazılır.
            target_link_options(CrowEnginePlayer PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        endif()
        set(_player_location "$<TARGET_FILE:CrowEnginePlayer>")
    endif()
    if(CROWENGINE_IPO_SUPPORTED)
        set_property(TARGET CrowEnginePlayer PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
    if(NOT CROWENGINE_DIST)
        set_property(SOURCE Editor/Tools/Export/ExportTemplates.cpp APPEND PROPERTY COMPILE_DEFINITIONS
            CROWENGINE_DEV_PLAYER="${_player_location}")
    endif()
    add_dependencies(CrowEngine CrowEnginePlayer)

    # Script SDK tanımı (geliştirme): başlık klasörleri, tanımlar ve bayraklar
    # motorun kendi derlemesinden alınır. Paketlenmiş uygulama aynı biçimde
    # <motor verisi>/sdk/script_sdk.txt taşır (tools/make_script_sdk.py).
    # Çok yapılandırmalı üreticilerde (Visual Studio) her yapılandırmaya ayrı dosya.
    string(REGEX REPLACE "([][+.*()^$?|\\\\])" "\\\\\\1" _crowengine_src_regex "${CMAKE_SOURCE_DIR}/Engine")
    set(_sdk_inc "$<TARGET_PROPERTY:CrowEngineRuntime,INTERFACE_INCLUDE_DIRECTORIES>")
    set(_sdk_sys "$<REMOVE_DUPLICATES:$<FILTER:${_sdk_inc},EXCLUDE,^${_crowengine_src_regex}$>>")
    set(_sdk_platform)
    if(MSVC)
        # Çalışma zamanı motorla aynı olmalı (/MD ya da /MDd); script DLL'leri
        # motorun ve bağımlılıkların içe aktarım kütüphanelerine bağlanır.
        set(_sdk_platform "option $<IF:$<CONFIG:Debug>,/MDd,/MD>
lib $<TARGET_LINKER_FILE:CrowEngineRuntime>")
        foreach(_lib IN ITEMS SDL2::SDL2 box2d::box2d)
            if(TARGET ${_lib})
                string(APPEND _sdk_platform "\nlib $<TARGET_LINKER_FILE:${_lib}>")
            endif()
        endforeach()
    endif()
    set(CROWENGINE_SCRIPT_SDK_FILE "${CMAKE_BINARY_DIR}/$<CONFIG>/script_sdk.txt")
    file(GENERATE OUTPUT "${CROWENGINE_SCRIPT_SDK_FILE}" CONTENT
"# CrowEngine script SDK (geliştirme derlemesi; CMake üretir)
version ${PROJECT_VERSION}
std c++17
target ${CMAKE_OSX_DEPLOYMENT_TARGET}
arch $<JOIN:${CMAKE_OSX_ARCHITECTURES},\narch >
include ${CMAKE_SOURCE_DIR}/Engine
system $<JOIN:${_sdk_sys},\nsystem >
define $<JOIN:$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:CrowEngineRuntime,INTERFACE_COMPILE_DEFINITIONS>>,\ndefine >
option $<JOIN:$<TARGET_PROPERTY:CrowEngineRuntime,INTERFACE_COMPILE_OPTIONS>,\noption >
link $<JOIN:$<TARGET_PROPERTY:CrowEngineRuntime,INTERFACE_LINK_OPTIONS>,\nlink >
${_sdk_platform}
")
    if(NOT CROWENGINE_DIST)
        set_property(SOURCE Editor/Tools/ScriptBuilder.cpp APPEND PROPERTY COMPILE_DEFINITIONS
            CROWENGINE_DEV_SCRIPT_SDK="${CROWENGINE_SCRIPT_SDK_FILE}")
    endif()
else()
    message(STATUS "Gömülü oyun: ${CROWENGINE_EMBEDDED_GAME_DIR}")
    if(CROWENGINE_BUILD_EDITOR)
        add_executable(CrowEngine Apps/Editor/main.cpp ${CROWENGINE_EMBEDDED_GAME_SCRIPTS})
    else()
        add_executable(CrowEngine Apps/Player/main.cpp ${CROWENGINE_EMBEDDED_GAME_SCRIPTS})
    endif()
    target_include_directories(CrowEngine PRIVATE "${CROWENGINE_EMBEDDED_GAME_DIR}/Scripts")
    get_filename_component(_embedded_game "${CROWENGINE_EMBEDDED_GAME_DIR}" NAME)
    target_compile_definitions(CrowEngine PRIVATE CROWENGINE_EMBEDDED_GAME="${_embedded_game}")
    target_link_libraries(CrowEngine PRIVATE CrowEngineRuntime)
endif()
if(CROWENGINE_BUILD_EDITOR)
    target_link_libraries(CrowEngine PRIVATE crowengine_editor)
endif()
target_compile_definitions(CrowEngine PRIVATE CROWENGINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(CROWENGINE_IPO_SUPPORTED)
    set_property(TARGET CrowEngine PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()

# ---- Motor verileri (uygulamanın içine giren salt-okunur dosyalar) ------------
# Editör fontları ve proje şablonları. Paketlenmiş uygulamada
# Resources/engine/ altına aynı göreli yollarla girer (PlatformPaths::
# engineDataDirectory); geliştirmede kaynak ağacından okunur.
# Örnek oyunun varlıkları (Windows paketi örnek oyunla açılır).
file(GLOB_RECURSE CROWENGINE_CONTENT_FILES CONFIGURE_DEPENDS "${CROWENGINE_EMBEDDED_GAME_DIR}/*")
list(FILTER CROWENGINE_CONTENT_FILES EXCLUDE REGEX "/\\.[^/]+$")
list(FILTER CROWENGINE_CONTENT_FILES EXCLUDE REGEX "/\\.crowengine/")
list(FILTER CROWENGINE_CONTENT_FILES EXCLUDE REGEX "/imgui\\.ini$")
list(FILTER CROWENGINE_CONTENT_FILES EXCLUDE REGEX "/Scripts/")

if(APPLE)
    # Uygulama ikonu (tools/make_icon.cpp çizer): editör ve oyun çalıştırıcısı.
    set_source_files_properties("${CMAKE_SOURCE_DIR}/cmake/AppIcon.icns" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
    if(NOT CROWENGINE_SCRIPT_HOST)
        target_sources(CrowEngine PRIVATE "${CMAKE_SOURCE_DIR}/cmake/AppIcon.icns")
    endif()
    set_target_properties(CrowEngine PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "CrowEngine"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.crowengine.editor"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
        BUILD_RPATH "/opt/homebrew/lib"
        INSTALL_RPATH "@executable_path/../Frameworks"
    )

    # Motor verileri CrowEngine.app/Contents/Resources/engine/ altına, göreli
    # klasör yapısı korunarak. (Kaynak dosya özelliği yerine kopyalama:
    # şablondaki .cpp'ler örnek oyunun derlenen script'leriyle aynı dosyalar.)
    add_custom_command(TARGET CrowEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -rf
                "$<TARGET_BUNDLE_CONTENT_DIR:CrowEngine>/Resources/engine"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Assets/fonts"
                "$<TARGET_BUNDLE_CONTENT_DIR:CrowEngine>/Resources/engine/Assets/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/templates"
                "$<TARGET_BUNDLE_CONTENT_DIR:CrowEngine>/Resources/engine/templates"
        VERBATIM)

    install(TARGETS CrowEngine BUNDLE DESTINATION .)
    install(CODE [[
        include(BundleUtilities)
        set(bundle "${CMAKE_INSTALL_PREFIX}/CrowEngine.app")
        if(EXISTS "${bundle}")
            fixup_bundle("${bundle}" "" "/opt/homebrew/lib")
            execute_process(COMMAND /usr/bin/codesign --force --deep --sign - "${bundle}")
        endif()
    ]])
elseif(WIN32)
    # Visual Studio'da F5 editörü proje kökünde açar.
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT CrowEngine)
    set_target_properties(CrowEngine PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    if(MSVC)
        # Release'te konsol penceresi açılmaz: editörün günlükleri Konsol
        # panelindedir, dışa aktarılan oyunlar da penceresiz başlar. main()
        # SDL_MAIN_HANDLED ile tanımlıdır; giriş noktası yine main'dir.
        target_link_options(CrowEngine PRIVATE
            "$<$<CONFIG:Release,MinSizeRel>:/SUBSYSTEM:WINDOWS>"
            "$<$<CONFIG:Release,MinSizeRel>:/ENTRY:mainCRTStartup>")
    endif()

    # Taşınabilir paket (tools/windows/CrowEngine.ps1 -Mode package):
    #   CrowEngine.exe + CrowEngineCore.dll + bağımlılık DLL'leri + MSVC çalışma
    #   zamanı; engine\ altında proje şablonları, editör fontları, oyun
    #   çalıştırıcısı (dışa aktarılan oyunların temeli, DLL'leriyle) ve lisanslar.
    #   engine\sdk (script başlıkları ve .lib'ler) betik tarafından eklenir.
    # Paketi açan kişinin hiçbir şey kurması gerekmez; kendi C++ script'lerini
    # derlemek için yalnız Visual Studio Build Tools gerekir.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    include(InstallRequiredSystemLibraries)
    if(CROWENGINE_SCRIPT_HOST)
        install(TARGETS CrowEngine CrowEngineRuntime RUNTIME DESTINATION .)
        install(DIRECTORY "$<TARGET_FILE_DIR:CrowEngine>/" DESTINATION .
                FILES_MATCHING PATTERN "*.dll")
        install(TARGETS CrowEnginePlayer RUNTIME DESTINATION engine/player)
        install(DIRECTORY "$<TARGET_FILE_DIR:CrowEngine>/" DESTINATION engine/player
                FILES_MATCHING PATTERN "*.dll")
        if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
            install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION engine/player)
        endif()
        install(DIRECTORY templates/ DESTINATION engine/templates
                PATTERN ".crowengine" EXCLUDE PATTERN ".DS_Store" EXCLUDE PATTERN "imgui.ini" EXCLUDE)
        install(DIRECTORY Assets/fonts/ DESTINATION engine/Assets/fonts)
        install(FILES cmake/THIRD_PARTY.txt DESTINATION engine/LICENSES)
        install(DIRECTORY cmake/licenses/ DESTINATION engine/LICENSES
                FILES_MATCHING PATTERN "*-LICENSE.txt")
        install(FILES tools/windows/BENIOKU.txt DESTINATION .)
    else()
        install(TARGETS CrowEngine RUNTIME DESTINATION .)
        # vcpkg derlemede bağımlılık DLL'lerini exe'nin yanına kopyalar.
        install(DIRECTORY "$<TARGET_FILE_DIR:CrowEngine>/" DESTINATION .
                FILES_MATCHING PATTERN "*.dll")
        foreach(asset IN LISTS CROWENGINE_CONTENT_FILES)
            file(RELATIVE_PATH asset_rel "${CROWENGINE_EMBEDDED_GAME_DIR}" "${asset}")
            get_filename_component(asset_dir "${asset_rel}" DIRECTORY)
            if(NOT asset_dir)
                set(asset_dir ".")
            endif()
            install(FILES "${asset}" DESTINATION "${asset_dir}")
        endforeach()
        install(DIRECTORY Assets/fonts/ DESTINATION Assets/fonts)
        install(FILES tools/windows/BENIOKU.txt DESTINATION .)
    endif()
else()
    install(TARGETS CrowEngine RUNTIME DESTINATION bin)
endif()

# ---- Headless regression tests ---------------------------------------------
if(BUILD_TESTING)
    add_executable(CrowEngineImageFailureTests tests/test_image_failure.cpp)
    target_link_libraries(CrowEngineImageFailureTests PRIVATE CrowEngineRuntime)
    add_test(NAME image_allocation_failures COMMAND CrowEngineImageFailureTests)
    set_tests_properties(image_allocation_failures PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineReliabilityTests tests/test_reliability.cpp)
    target_link_libraries(CrowEngineReliabilityTests PRIVATE CrowEngineRuntime)
    add_test(NAME reliability COMMAND CrowEngineReliabilityTests)
    set_tests_properties(reliability PROPERTIES TIMEOUT 60 LABELS "headless")
    add_executable(CrowEngineSystemSchedulerTests tests/test_system_scheduler.cpp)
    target_link_libraries(CrowEngineSystemSchedulerTests PRIVATE CrowEngineRuntime)
    add_test(NAME system_scheduler COMMAND CrowEngineSystemSchedulerTests)
    add_test(NAME system_scheduler_serial COMMAND CrowEngineSystemSchedulerTests)
    set_tests_properties(system_scheduler PROPERTIES TIMEOUT 60 LABELS "headless"
        ENVIRONMENT "CROWENGINE_WORKERS=4")
    set_tests_properties(system_scheduler_serial PROPERTIES TIMEOUT 60 LABELS "headless"
        ENVIRONMENT "CROWENGINE_WORKERS=1")

    add_executable(CrowEngineRuntimeLifecycleTests tests/test_runtime_lifecycle.cpp)
    target_link_libraries(CrowEngineRuntimeLifecycleTests PRIVATE CrowEngineRuntime)
    add_test(NAME runtime_lifecycle COMMAND CrowEngineRuntimeLifecycleTests)
    set_tests_properties(runtime_lifecycle PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineRuntimeWindowChecks tests/runtime_window_checks.cpp)
    target_link_libraries(CrowEngineRuntimeWindowChecks PRIVATE CrowEngineRuntime)
    if(CROWENGINE_ENABLE_OPENGL AND NOT WIN32)
        add_executable(CrowEngineGLInitFailureChecks tests/gl_init_failure_checks.cpp)
        target_link_libraries(CrowEngineGLInitFailureChecks PRIVATE CrowEngineRuntime)
    endif()

    add_executable(CrowEngineRenderGraphTests tests/test_render_graph.cpp)
    target_link_libraries(CrowEngineRenderGraphTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_graph COMMAND CrowEngineRenderGraphTests)
    set_tests_properties(render_graph PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineRenderExtractTests tests/test_render_extract.cpp)
    target_link_libraries(CrowEngineRenderExtractTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_extract COMMAND CrowEngineRenderExtractTests)
    set_tests_properties(render_extract PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineRenderWorldTests tests/test_render_world.cpp)
    target_link_libraries(CrowEngineRenderWorldTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_world COMMAND CrowEngineRenderWorldTests)
    set_tests_properties(render_world PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineV2ResourceTests tests/test_v2_resources.cpp)
    target_link_libraries(CrowEngineV2ResourceTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_v2_resources COMMAND CrowEngineV2ResourceTests)

    add_executable(CrowEngineAsyncReadbackTests tests/test_async_readback.cpp)
    target_link_libraries(CrowEngineAsyncReadbackTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_async_readback COMMAND CrowEngineAsyncReadbackTests)
    set_tests_properties(render_v2_resources render_async_readback PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineRenderLifetimeTests tests/test_render_lifetime.cpp)
    target_link_libraries(CrowEngineRenderLifetimeTests PRIVATE CrowEngineRuntime)
    add_test(NAME render_lifetime COMMAND CrowEngineRenderLifetimeTests)
    set_tests_properties(render_lifetime PROPERTIES TIMEOUT 30 LABELS "headless")
    add_executable(CrowEngineLightGridTests tests/test_light_grid.cpp)
    target_include_directories(CrowEngineLightGridTests PRIVATE "${CMAKE_SOURCE_DIR}/Engine" "${CMAKE_SOURCE_DIR}/ThirdParty")
    if(TARGET glm::glm)
        target_link_libraries(CrowEngineLightGridTests PRIVATE glm::glm)
    endif()
    if(CROWENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(CrowEngineLightGridTests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(CrowEngineLightGridTests PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME render_light_grid COMMAND CrowEngineLightGridTests)
    # Kümelenmiş 3D ışıklar: modül tek başına derlenir (yalnız glm).
    add_executable(CrowEngineLightClusterTests tests/test_light_clusters.cpp Engine/Renderer3D/LightClusters.cpp)
    target_include_directories(CrowEngineLightClusterTests PRIVATE "${CMAKE_SOURCE_DIR}/Engine" "${CMAKE_SOURCE_DIR}/ThirdParty")
    if(TARGET glm::glm)
        target_link_libraries(CrowEngineLightClusterTests PRIVATE glm::glm)
    endif()
    if(CROWENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(CrowEngineLightClusterTests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(CrowEngineLightClusterTests PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME render_light_clusters COMMAND CrowEngineLightClusterTests)
    set_tests_properties(render_light_clusters PROPERTIES TIMEOUT 120 LABELS "headless")
    add_executable(CrowEngineYSortTests tests/test_y_sort.cpp)
    add_executable(CrowEngineBufferRangeTests tests/test_buffer_ranges.cpp)
    add_executable(CrowEngineBenchThermalTests tests/test_bench_thermal.cpp)
    add_test(NAME render_bench_thermal COMMAND CrowEngineBenchThermalTests)
    set_tests_properties(render_bench_thermal PROPERTIES TIMEOUT 30 LABELS "headless")
    target_include_directories(CrowEngineBufferRangeTests PRIVATE "${CMAKE_SOURCE_DIR}/Engine")
    add_test(NAME render_buffer_ranges COMMAND CrowEngineBufferRangeTests)
    set_tests_properties(render_buffer_ranges PROPERTIES TIMEOUT 30 LABELS "headless")
    if(CROWENGINE_ENABLE_VULKAN)
        add_executable(CrowEngineVulkanStateTests tests/test_vulkan_state.cpp)
        target_include_directories(CrowEngineVulkanStateTests PRIVATE "${CMAKE_SOURCE_DIR}/Engine")
        target_link_libraries(CrowEngineVulkanStateTests PRIVATE Vulkan::Headers)
        add_test(NAME render_vulkan_state COMMAND CrowEngineVulkanStateTests)
        set_tests_properties(render_vulkan_state PROPERTIES TIMEOUT 30 LABELS "headless")
    endif()
    if(CROWENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        foreach(_range_test CrowEngineBufferRangeTests CrowEngineVulkanStateTests CrowEngineBenchThermalTests)
            if(TARGET ${_range_test})
                target_compile_options(${_range_test} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
                target_link_options(${_range_test} PRIVATE -fsanitize=address,undefined)
            endif()
        endforeach()
    endif()
    target_include_directories(CrowEngineYSortTests PRIVATE "${CMAKE_SOURCE_DIR}/Engine")
    if(CROWENGINE_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(CrowEngineYSortTests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(CrowEngineYSortTests PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME render_y_sort COMMAND CrowEngineYSortTests)
    add_executable(CrowEngineCoreTests tests/test_v3.cpp)
    target_link_libraries(CrowEngineCoreTests PRIVATE crowengine_editor CrowEngineRuntime)
    target_compile_definitions(CrowEngineCoreTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME engine_core COMMAND CrowEngineCoreTests)

    add_executable(CrowEngineExporterTests tests/test_exporter.cpp)
    target_link_libraries(CrowEngineExporterTests PRIVATE crowengine_editor CrowEngineRuntime)
    add_test(NAME game_exporter COMMAND CrowEngineExporterTests)

    # Çapraz dışa aktarma: yapay şablonlarla iki platform tek bilgisayardan.
    add_executable(CrowEngineCrossExportTests tests/test_cross_export.cpp)
    target_link_libraries(CrowEngineCrossExportTests PRIVATE crowengine_editor CrowEngineRuntime)
    add_test(NAME cross_export COMMAND CrowEngineCrossExportTests)
    set_tests_properties(cross_export PROPERTIES TIMEOUT 120 LABELS "headless")

    add_executable(CrowEngineScriptBuilderTests tests/test_scripts.cpp)
    target_link_libraries(CrowEngineScriptBuilderTests PRIVATE crowengine_editor)
    target_compile_definitions(CrowEngineScriptBuilderTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    if(APPLE)
        # Oyun gibi script host: tests/sdk/KitchenSink.cpp modülü bu sürece
        # yüklenir; motorun bütün sembolleri (kullanılmayanlar da) dışa açık olmalı.
        target_link_libraries(CrowEngineScriptBuilderTests PRIVATE
            "$<LINK_LIBRARY:WHOLE_ARCHIVE,CrowEngineRuntime>")
        set_target_properties(CrowEngineScriptBuilderTests PROPERTIES ENABLE_EXPORTS ON)
        target_link_options(CrowEngineScriptBuilderTests PRIVATE "LINKER:-export_dynamic"
                            ${CROWENGINE_SCRIPT_HOST_FORCE_LOAD})
    else()
        target_link_libraries(CrowEngineScriptBuilderTests PRIVATE CrowEngineRuntime)
    endif()
    add_test(NAME script_builder COMMAND CrowEngineScriptBuilderTests)

    add_executable(CrowEngineGameplayTests tests/test_gameplay.cpp)
    target_link_libraries(CrowEngineGameplayTests PRIVATE CrowEngineRuntime)
    add_test(NAME gameplay_layer COMMAND CrowEngineGameplayTests)

    # 3D dünyanın GPU gerektirmeyen parçaları: dönüşümler, ışın, model okuma, kayıt.
    add_executable(CrowEngineWorld3DTests tests/test_world3d.cpp)
    target_link_libraries(CrowEngineWorld3DTests PRIVATE CrowEngineRuntime)
    add_test(NAME world3d COMMAND CrowEngineWorld3DTests)
    set_tests_properties(world3d PROPERTIES TIMEOUT 60 LABELS "headless")
    # İskelet ve model animasyonu: okuyucu, örnekleme, bükme, animatör, ağaç, kayıt.
    add_executable(CrowEngineSkeletal3DTests tests/test_skeletal3d.cpp)
    target_link_libraries(CrowEngineSkeletal3DTests PRIVATE CrowEngineRuntime)
    add_test(NAME skeletal3d COMMAND CrowEngineSkeletal3DTests)
    set_tests_properties(skeletal3d PROPERTIES TIMEOUT 60 LABELS "headless")
    # 3D fizik (Jolt): düşme, temas, tetik, sorgular, kinematik, karakter, kayıt.
    add_executable(CrowEnginePhysics3DTests tests/test_physics3d.cpp)
    target_link_libraries(CrowEnginePhysics3DTests PRIVATE CrowEngineRuntime)
    add_test(NAME physics3d COMMAND CrowEnginePhysics3DTests)
    set_tests_properties(physics3d PROPERTIES TIMEOUT 120 LABELS "headless")

    # Mimari geçişin güvenlik ağı: serileştirici altın dosyaları + sistem sırası.
    add_executable(CrowEngineBaselineTests tests/test_baseline.cpp)
    target_link_libraries(CrowEngineBaselineTests PRIVATE crowengine_editor CrowEngineRuntime)
    target_compile_definitions(CrowEngineBaselineTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME baseline COMMAND CrowEngineBaselineTests)

    add_executable(CrowEngineSceneCorrectnessTests tests/test_scene_correctness.cpp)
    target_link_libraries(CrowEngineSceneCorrectnessTests PRIVATE crowengine_editor CrowEngineRuntime)
    target_compile_definitions(CrowEngineSceneCorrectnessTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME scene_correctness COMMAND CrowEngineSceneCorrectnessTests)

    # Editörün pencere açmadan denenebilen parçaları (C5.3: sahne testlerinden ayrıldı).
    add_executable(CrowEngineEditorTests tests/test_editor.cpp)
    target_link_libraries(CrowEngineEditorTests PRIVATE crowengine_editor CrowEngineRuntime)
    target_compile_definitions(CrowEngineEditorTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME editor_tools COMMAND CrowEngineEditorTests)

    add_executable(CrowEngineEditorDocumentTests tests/test_editor_documents.cpp)
    target_link_libraries(CrowEngineEditorDocumentTests PRIVATE crowengine_editor CrowEngineRuntime)
    target_compile_definitions(CrowEngineEditorDocumentTests PRIVATE
        CROWENGINE_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    add_test(NAME editor_documents COMMAND CrowEngineEditorDocumentTests)
    set_tests_properties(editor_documents PROPERTIES TIMEOUT 30 LABELS "headless"
        ENVIRONMENT "CROWENGINE_EDITOR_NO_PERSIST=1;CROWENGINE_NO_ERROR_DIALOGS=1")
    if(APPLE)
        add_executable(CrowEngineNativeMenuChecks tests/native_menu_checks.mm)
        set_source_files_properties(tests/native_menu_checks.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(CrowEngineNativeMenuChecks PRIVATE crowengine_editor CrowEngineRuntime)
    endif()

    # Güvenilmeyen içerik okuyucularının fuzz hedefleri (C5.2). Varsayılan:
    # her derleyicide çalışan mutasyon sürücüsü; ctest kısa bir duman koşusu
    # yapar. CROWENGINE_LIBFUZZER=ON: clang'in libFuzzer'ıyla (uzun koşular).
    option(CROWENGINE_LIBFUZZER "Fuzz hedeflerini libFuzzer ile derle (-fsanitize=fuzzer)" OFF)
    # tests/fuzz/corpus: bir kez bulunmuş hataların girdileri (her koşuda yeniden denenir).
    set(_fuzz_seeds_scene "${CMAKE_SOURCE_DIR}/tests/fuzz/corpus/scene" "${CMAKE_SOURCE_DIR}/tests/golden"
                          "${CMAKE_SOURCE_DIR}/templates/sonfener/prefabs")
    set(_fuzz_seeds_pak)
    set(_fuzz_seeds_project "${CMAKE_SOURCE_DIR}/templates/sonfener/project.json"
                            "${CMAKE_SOURCE_DIR}/templates/empty/project.json")
    foreach(_fuzz IN ITEMS scene pak project)
        if(CROWENGINE_LIBFUZZER)
            add_executable(CrowEngineFuzz_${_fuzz} tests/fuzz/fuzz_${_fuzz}.cpp)
            target_compile_options(CrowEngineFuzz_${_fuzz} PRIVATE -fsanitize=fuzzer)
            target_link_options(CrowEngineFuzz_${_fuzz} PRIVATE -fsanitize=fuzzer)
        else()
            add_executable(CrowEngineFuzz_${_fuzz} tests/fuzz/fuzz_${_fuzz}.cpp tests/fuzz/FuzzDriver.cpp)
            add_test(NAME fuzz_${_fuzz} COMMAND CrowEngineFuzz_${_fuzz} --iterations 3000 ${_fuzz_seeds_${_fuzz}})
            set_tests_properties(fuzz_${_fuzz} PROPERTIES TIMEOUT 120 LABELS "headless")
        endif()
        target_link_libraries(CrowEngineFuzz_${_fuzz} PRIVATE CrowEngineRuntime)
    endforeach()

    # Backend'ler arasi gorsel esitlik araci (pencere gerektirdigi icin
    # ctest'e bagli degildir; tools/rhi_parity.sh ile calistirilir).
    add_executable(CrowEngineRhiParity tests/rhi_parity.cpp)
    target_link_libraries(CrowEngineRhiParity PRIVATE CrowEngineRuntime)

    # 3D çizim yolunun GPU testleri (pencere gerektirir; tools/qa.py gpu aşaması).
    add_executable(CrowEngineRender3DTests tests/render3d_checks.cpp)
    target_link_libraries(CrowEngineRender3DTests PRIVATE CrowEngineRuntime)

    add_executable(CrowEngineRenderTests tests/render_correctness.cpp)
    target_link_libraries(CrowEngineRenderTests PRIVATE CrowEngineRuntime)
    target_sources(CrowEngineRenderTests PRIVATE tests/imgui_font_checks.cpp Editor/ImGuiBackend/ImGuiBackend.cpp)
    target_include_directories(CrowEngineRenderTests PRIVATE "${CMAKE_SOURCE_DIR}")
    target_link_libraries(CrowEngineRenderTests PRIVATE crowengine_imgui)
    if(CROWENGINE_ENABLE_METAL)
        set_source_files_properties(tests/metal_bloom_checks.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_sources(CrowEngineRenderTests PRIVATE tests/metal_bloom_checks.mm tests/metal_imgui_checks.cpp
            Editor/ImGuiBackend/ImGuiBackendMetal.mm)
    endif()

    # Örnek oyun (Son Fener) uçtan uca: script'leri teste derlenir, pencere
    # açmadan klavye olaylarıyla oynanır (menü → üç bölüm → son; hareket hissi,
    # kontrol noktası, düşmanlar, bulmacalar, duraklatma).
    set(CROWENGINE_SONFENER_DIR "${CMAKE_SOURCE_DIR}/templates/sonfener")
    file(GLOB CROWENGINE_SONFENER_SCRIPTS CONFIGURE_DEPENDS "${CROWENGINE_SONFENER_DIR}/Scripts/*.cpp")
    add_executable(CrowEngineRuntimeSoak tests/runtime_soak.cpp ${CROWENGINE_SONFENER_SCRIPTS})
    target_include_directories(CrowEngineRuntimeSoak PRIVATE "${CROWENGINE_SONFENER_DIR}/Scripts")
    target_link_libraries(CrowEngineRuntimeSoak PRIVATE CrowEngineRuntime)
    add_executable(CrowEngineSonFenerTests tests/test_sonfener.cpp ${CROWENGINE_SONFENER_SCRIPTS})
    target_include_directories(CrowEngineSonFenerTests PRIVATE "${CROWENGINE_SONFENER_DIR}/Scripts")
    target_link_libraries(CrowEngineSonFenerTests PRIVATE CrowEngineRuntime)
    add_test(NAME sonfener COMMAND CrowEngineSonFenerTests)
    set_tests_properties(sonfener PROPERTIES WORKING_DIRECTORY "${CROWENGINE_SONFENER_DIR}"
                         TIMEOUT 120 LABELS "headless")

    # 3D örnek (Kristal Vadisi) uçtan uca: script'leri teste derlenir, klavye
    # olaylarıyla oynanır (yürüme, zıplama, merdiven, rampa, asansör, sandık,
    # kristaller ve skor, düşünce başa dönme).
    set(CROWENGINE_KRISTAL3D_DIR "${CMAKE_SOURCE_DIR}/templates/kristal3d")
    file(GLOB CROWENGINE_KRISTAL3D_SCRIPTS CONFIGURE_DEPENDS "${CROWENGINE_KRISTAL3D_DIR}/Scripts/*.cpp")
    add_executable(CrowEngineKristal3DTests tests/test_kristal3d.cpp ${CROWENGINE_KRISTAL3D_SCRIPTS})
    target_include_directories(CrowEngineKristal3DTests PRIVATE "${CROWENGINE_KRISTAL3D_DIR}/Scripts")
    target_link_libraries(CrowEngineKristal3DTests PRIVATE CrowEngineRuntime)
    add_test(NAME kristal3d COMMAND CrowEngineKristal3DTests)
    set_tests_properties(kristal3d PROPERTIES WORKING_DIRECTORY "${CROWENGINE_KRISTAL3D_DIR}"
                         TIMEOUT 120 LABELS "headless")

    # 2.5D örnek (Fener Mahzeni) uçtan uca: eğik ortografik kamerayla yürüme,
    # sprite yönü ve klipleri, meşale/kayıt noktası, kıvılcımlar, böcek ve
    # gölge (ışığa giremez), kapı, çıkış, canlar bitince baştan başlama.
    set(CROWENGINE_MAHZEN25D_DIR "${CMAKE_SOURCE_DIR}/templates/mahzen25d")
    file(GLOB CROWENGINE_MAHZEN25D_SCRIPTS CONFIGURE_DEPENDS "${CROWENGINE_MAHZEN25D_DIR}/Scripts/*.cpp")
    add_executable(CrowEngineMahzen25DTests tests/test_mahzen25d.cpp ${CROWENGINE_MAHZEN25D_SCRIPTS})
    target_include_directories(CrowEngineMahzen25DTests PRIVATE "${CROWENGINE_MAHZEN25D_DIR}/Scripts")
    target_link_libraries(CrowEngineMahzen25DTests PRIVATE CrowEngineRuntime)
    add_test(NAME mahzen25d COMMAND CrowEngineMahzen25DTests)
    set_tests_properties(mahzen25d PROPERTIES WORKING_DIRECTORY "${CROWENGINE_MAHZEN25D_DIR}"
                         TIMEOUT 120 LABELS "headless")

    # Katman kuralı (tools/check_layers.py --strict): hiçbir ihlal kabul edilmez.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME qa_runner COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_qa.py")
        add_test(NAME shipping COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_SOURCE_DIR}/tests/test_shipping.py")
        set_tests_properties(shipping PROPERTIES TIMEOUT 30 LABELS "headless")
        set_tests_properties(qa_runner PROPERTIES TIMEOUT 30 LABELS "headless")
        add_test(NAME render_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_render_report.py")
        add_test(NAME render_performance_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_render_performance.py")
        add_test(NAME vulkan_scene_selection_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_vulkan_scene_select.py")
        set_tests_properties(vulkan_scene_selection_report PROPERTIES TIMEOUT 30 LABELS "headless")
        add_test(NAME metal_scene_comparison_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_metal_scene_compare.py")
        set_tests_properties(metal_scene_comparison_report PROPERTIES TIMEOUT 30 LABELS "headless")
        add_test(NAME render_frontier_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_render_frontier.py")
        add_test(NAME vulkan_comparison_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_vulkan_compare.py")
        add_test(NAME render_checks_report COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_render_checks.py")
        set_tests_properties(render_report render_performance_report render_frontier_report vulkan_comparison_report render_checks_report PROPERTIES TIMEOUT 30 LABELS "headless")
        add_test(NAME architecture_layers
                 COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/check_layers.py" --strict)
        set_tests_properties(architecture_layers PROPERTIES TIMEOUT 60 LABELS "headless")
        # Script API başvurusu başlık yorumlarıyla aynı mı (tools/make_api_doc.py; C5.4).
        add_test(NAME api_doc
                 COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/make_api_doc.py" --check)
        set_tests_properties(api_doc PROPERTIES TIMEOUT 60 LABELS "headless")
        # Editörün İngilizce kataloğu her arayüz metnini karşılıyor mu, printf
        # biçimleri iki dilde aynı mı (tools/lang/catalog.py).
        add_test(NAME editor_language_catalog
                 COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/lang/catalog.py" check)
        set_tests_properties(editor_language_catalog PROPERTIES TIMEOUT 60 LABELS "headless")
        # Oyun çalıştırıcısında editör/ImGui sembolü, script SDK'sında başlığı yok
        # (tools/check_player.py). Windows'ta nm olmadığından yalnız macOS.
        if(CROWENGINE_SCRIPT_HOST AND NOT WIN32)
            add_test(NAME game_purity
                     COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/check_player.py"
                             --player "$<TARGET_FILE:CrowEnginePlayer>"
                             --sdk "${CROWENGINE_SCRIPT_SDK_FILE}"
                             --out "${CMAKE_BINARY_DIR}/sdk_check")
            set_tests_properties(game_purity PROPERTIES TIMEOUT 120 LABELS "headless")
        endif()
    endif()

    set_tests_properties(engine_core game_exporter gameplay_layer scene_correctness
        editor_tools baseline PROPERTIES
        TIMEOUT 60
        LABELS "headless"
    )
    if(CROWENGINE_ENABLE_SANITIZERS)
        # ASan oyuncusu çok daha büyük. İmzalama ve arşivleme gerçek
        # çalıştırıcı üzerinde ve birkaç farklı proje için tekrarlanıyor.
        set_tests_properties(game_exporter PROPERTIES TIMEOUT 180)
    endif()
    # Gerçek derleyiciyle birkaç derleme yapar; Windows'ta MSVC ortamının
    # kurulması her derlemeye saniyeler ekler (60 sn sınırına dayanıyordu).
    set_tests_properties(script_builder PROPERTIES TIMEOUT 180 LABELS "headless")

    if(WIN32)
        # Uygulamalarla aynı UTF-8 kod sayfası (Türkçe karakterli yollar) ve
        # hata anında pencere açmadan çıkış (tests/windows_test_init.cpp).
        foreach(_test IN ITEMS CrowEngineSystemSchedulerTests CrowEngineImageFailureTests CrowEngineReliabilityTests CrowEngineCoreTests CrowEngineExporterTests
                CrowEngineCrossExportTests
                CrowEngineScriptBuilderTests CrowEngineGameplayTests CrowEngineBaselineTests
                CrowEngineSceneCorrectnessTests CrowEngineEditorTests CrowEngineEditorDocumentTests CrowEngineRhiParity
                CrowEngineSonFenerTests CrowEngineRuntimeSoak CrowEngineRuntimeWindowChecks CrowEngineRenderTests
                CrowEngineRuntimeLifecycleTests CrowEngineRenderGraphTests CrowEngineRenderExtractTests
                CrowEngineRenderWorldTests CrowEngineV2ResourceTests CrowEngineAsyncReadbackTests
                CrowEngineRenderLifetimeTests CrowEngineLightGridTests CrowEngineLightClusterTests CrowEngineYSortTests
                CrowEngineBufferRangeTests CrowEngineBenchThermalTests
                CrowEngineFuzz_scene CrowEngineFuzz_pak CrowEngineFuzz_project)
            target_sources(${_test} PRIVATE tests/windows_test_init.cpp
                                            "${CMAKE_SOURCE_DIR}/cmake/windows.manifest")
        endforeach()
    endif()
endif()

# ---- Render ölçüm aracı -----------------------------------------------------
# Geçti/kaldı testi değildir, ctest'e bağlı değildir. Ölçüm yalnız Release'te
# anlamlı olduğundan BUILD_TESTING kapalı olan mac-release'te de derlenir.
if(CROWENGINE_BUILD_BENCH)
    add_executable(CrowEngineFrontierBench tests/render_frontier_bench.cpp)
    target_link_libraries(CrowEngineFrontierBench PRIVATE CrowEngineRuntime)
    if(APPLE)
        target_sources(CrowEngineFrontierBench PRIVATE tests/bench_thermal_mac.mm)
        set_source_files_properties(tests/bench_thermal_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_link_libraries(CrowEngineFrontierBench PRIVATE "-framework Foundation")
    endif()
    add_executable(CrowEngineRender3DBench tests/render3d_bench.cpp)
    target_link_libraries(CrowEngineRender3DBench PRIVATE CrowEngineRuntime)
    add_executable(CrowEngineRenderBench tests/render_bench.cpp)
    target_link_libraries(CrowEngineRenderBench PRIVATE CrowEngineRuntime)
    if(WIN32)
        target_sources(CrowEngineRenderBench PRIVATE "${CMAKE_SOURCE_DIR}/cmake/windows.manifest")
    endif()
    if(APPLE)
        target_sources(CrowEngineRenderBench PRIVATE tests/bench_front_mac.mm tests/bench_thermal_mac.mm)
        set_source_files_properties(tests/bench_front_mac.mm PROPERTIES COMPILE_OPTIONS
            "-fobjc-arc;-Wno-deprecated-declarations")
        target_compile_definitions(CrowEngineRenderBench PRIVATE CROWENGINE_BENCH_FRONT=1)
        target_link_libraries(CrowEngineRenderBench PRIVATE "-framework AppKit" "-framework Foundation")
    endif()
endif()

# ---- Shader denetleyicisi -----------------------------------------------------
# .shader dosyasını derler; hataları satır numarasıyla yazar ve isteğe göre
# üretilen GLSL 450 / GLSL 330 / MSL çıktısını gösterir (tools/shaderc.cpp).
add_executable(CrowEngineShaderc tools/shaderc.cpp)
target_link_libraries(CrowEngineShaderc PRIVATE CrowEngineRuntime)
if(WIN32)
    target_sources(CrowEngineShaderc PRIVATE "${CMAKE_SOURCE_DIR}/cmake/windows.manifest")
endif()
