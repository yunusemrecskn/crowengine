# Box2D 3.1.1 (https://github.com/erincatto/box2d, MIT lisansı: LICENSE)
#
# Motorun fizik kodu ve script API'si Box2D 3.1'e göre yazılmıştır. Kaynak
# depoya alınır; macOS ve Linux derlemeleri sistemdeki (Homebrew) sürüm ne
# olursa olsun aynı fizik kodunu kullanır. Windows'ta vcpkg aynı sürümü (3.1.1)
# kurar. Yalnız include/ ve src/ alınmıştır; örnekler ve testler dışarıda.

file(GLOB CROWENGINE_BOX2D_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
     "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")

add_library(box2d STATIC ${CROWENGINE_BOX2D_SOURCES})
add_library(box2d::box2d ALIAS box2d)

target_include_directories(box2d SYSTEM
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Box2D C17 ister (_Static_assert, isimsiz birlikler).
set_target_properties(box2d PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS YES
    C_VISIBILITY_PRESET hidden
    POSITION_INDEPENDENT_CODE ON
    FOLDER "ThirdParty")

# box2d_EXPORTS: statik derlemede de genel API görünür kalır. Script modülleri
# motorun kendisinin çağırmadığı Box2D işlevlerini de kullanabilir.
target_compile_definitions(box2d PRIVATE box2d_EXPORTS)

if(NOT MSVC)
    # Platformlar arası aynı sonuç (https://box2d.org/posts/2024/08/determinism/):
    # derleyici çarpma-toplamayı FMA'ya birleştirmez.
    target_compile_options(box2d PRIVATE -ffp-contract=off -w)
endif()
