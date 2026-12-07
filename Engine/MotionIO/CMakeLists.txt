# KomaEngine MotionIO module.
# Depends on KomaEngineAnimation (canonical motion data model). One-way dependency:
# MotionIO -> Animation. Animation must NOT depend on MotionIO.
# 08-141: compiled library (process backend, NPZ import). No Python/MediaPipe links.

find_package(ZLIB QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(MINIZIP QUIET minizip)
endif()

set(KOMA_MOTIONIO_SOURCES
    ProcessRunner.cpp
    MotionNpzImport.cpp
    ExternalProcessMotionExtractionBackend.cpp
    BvhParser.cpp
    BvhImport.cpp
    MotionNormalization.cpp
    MotionEdit.cpp
    MotionClipSerializer.cpp
    SourceProfile.cpp
)

add_library(KomaEngineMotionIO STATIC ${KOMA_MOTIONIO_SOURCES})

target_compile_features(KomaEngineMotionIO PUBLIC cxx_std_20)

target_include_directories(KomaEngineMotionIO PUBLIC
    ${PROJECT_SOURCE_DIR}/Engine
)

target_link_libraries(KomaEngineMotionIO PUBLIC
    KomaEngineAnimation
    nlohmann_json
)

# NPZ = ZIP container of .npy arrays. Use system minizip/zlib (MSYS2 ucrt64) if available.
# Kept isolated to MotionIO; not added to Core/Engine.
if(MINIZIP_FOUND)
    target_include_directories(KomaEngineMotionIO PRIVATE ${MINIZIP_INCLUDE_DIRS})
    target_link_directories(KomaEngineMotionIO PRIVATE ${MINIZIP_LIBRARY_DIRS})
    target_link_libraries(KomaEngineMotionIO PRIVATE ${MINIZIP_LIBRARIES})
    target_compile_definitions(KomaEngineMotionIO PRIVATE KOMA_MOTIONIO_HAS_MINIZIP=1)
elseif(ZLIB_FOUND)
    target_link_libraries(KomaEngineMotionIO PRIVATE ZLIB::ZLIB)
    target_compile_definitions(KomaEngineMotionIO PRIVATE KOMA_MOTIONIO_HAS_MINIZIP=0)
else()
    target_compile_definitions(KomaEngineMotionIO PRIVATE KOMA_MOTIONIO_HAS_MINIZIP=0)
endif()
