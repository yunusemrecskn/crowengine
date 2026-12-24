# Jolt Physics 5.7.0 (https://github.com/jrouwe/JoltPhysics, MIT lisansı: LICENSE)
# Kaynak: v5.7.0 etiketi (cf16769bb0ede9c45d57d06068ff0689e9702f5c).
#
# Motorun 3D fiziği (Engine/Physics3D) Jolt'u kullanır; Jolt başlıkları yalnız
# o klasörün .cpp dosyalarına girer, script SDK'sı ve diğer başlıklar Jolt'u
# görmez. Depoya yalnız Jolt/ ve LICENSE alınmıştır (örnekler, testler ve
# araçlar dışarıda). Kaynak listesi ve genel tanımlar Jolt'un kendi
# Jolt.cmake dosyasından gelir; burada yalnız seçimler yapılır:
#
#   - Komut kümesi x86-64'te SSE2 tabanıdır (AVX/AVX2/FMA açılmaz): dışa
#     aktarılan oyun eski işlemcilerde de açılır. arm64'te NEON bayraksız gelir;
#     macOS evrensel derlemesi (arm64;x86_64) de böyle çalışır.
#   - Nesne akışı (ObjectStream), GPU hesaplama, hata ayıklama çizimi ve profil
#     kapalı.
#   - Önceden derlenmiş başlık kapalı: Windows CI'daki sccache onu önbelleğe
#     alamaz; kapalıyken her Jolt dosyası bir kez derlenip önbellekten gelir.
set(PHYSICS_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
set(ENABLE_OBJECT_STREAM OFF)
set(USE_ASSERTS OFF)
set(DOUBLE_PRECISION OFF)
set(OBJECT_LAYER_BITS 16)
foreach(_jolt_isa USE_SSE4_1 USE_SSE4_2 USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD)
    set(${_jolt_isa} OFF)
endforeach()
foreach(_jolt_gpu JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
    set(${_jolt_gpu} OFF)
endforeach()
set(JPH_BUILD_SHARED_LIBS OFF)

include("${PHYSICS_REPO_ROOT}/Jolt/Jolt.cmake")

set_target_properties(Jolt PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    FOLDER "ThirdParty")
# Başlıklar sistem başlığı sayılır: motorun uyarı ayarları Jolt'a uygulanmaz.
get_target_property(_jolt_inc Jolt INTERFACE_INCLUDE_DIRECTORIES)
set_target_properties(Jolt PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_jolt_inc}")
if(MSVC)
    target_compile_options(Jolt PRIVATE /W0)
else()
    target_compile_options(Jolt PRIVATE -w)
endif()
