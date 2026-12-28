cmake_minimum_required(VERSION 3.20)
project(AthenaRecomp
    VERSION 0.1.0
    LANGUAGES C CXX
    DESCRIPTION "God of War Collection (PS3, BCUS98229) static recompilation on ps3recomp"
)

# One program, Athena-R.exe, holds the runtime and none of the game's code. The update's three programs (the menu,
# God of War, God of War II) are each a DLL, athena_<program>.dll, built against nothing: what the lifted code
# calls comes through a table (port/game_module.h). They are all linked at guest address 0x10000 and use the same
# symbol names, so one process runs one of them. Build with scripts/athena.py build.

if(NOT (WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
    message(FATAL_ERROR "Builds with clang-cl on Windows: python scripts/athena.py build")
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PS3RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ps3recomp" CACHE PATH "The ps3recomp checkout (the submodule)")
set(RECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/recompiled" CACHE PATH "The lifter's output, a folder for each program")
set(SPU_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/spu" CACHE PATH "The lifted policy module, and each program's job regions")
set(PORT_SPU_INPUTS "" CACHE STRING "The decrypted ELFs, semicolon-separated: their embedded SPU programs are lifted, each once")
set(PROGRAMS menu gow1 gow2)

# ---------------------------------------------------------------------------
# The runtime library
# ---------------------------------------------------------------------------
get_directory_property(port_compile_defs COMPILE_DEFINITIONS)
add_compile_definitions(PS3_GAME_MODULE_HOST)
# The games have no EDAT or SDATA: no decryption and no keys in the exe.
option(PS3RECOMP_NO_DECRYPT "Build without EDAT/SDATA decryption or its keys" ON)
add_subdirectory("${PS3RECOMP_DIR}" "${CMAKE_BINARY_DIR}/ps3recomp_sdk" EXCLUDE_FROM_ALL)
set_directory_properties(PROPERTIES COMPILE_DEFINITIONS "${port_compile_defs}")

# Which handler answers each firmware import.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(HLE_NID_TABLE "${CMAKE_CURRENT_BINARY_DIR}/ppu_hle_nids.cpp")
file(GLOB_RECURSE HLE_NID_SOURCES CONFIGURE_DEPENDS "${PS3RECOMP_DIR}/libs/*.c")
set(HLE_NID_SOURCE_LIST "${CMAKE_CURRENT_BINARY_DIR}/hle_nid_sources.txt")
file(GENERATE OUTPUT "${HLE_NID_SOURCE_LIST}" CONTENT "${HLE_NID_SOURCES}\n")
add_custom_command(
    OUTPUT "${HLE_NID_TABLE}"
    COMMAND "${Python3_EXECUTABLE}" "${PS3RECOMP_DIR}/tools/gen_hle_nids.py" --out "${HLE_NID_TABLE}" --all --skip cellAtrac
    DEPENDS "${PS3RECOMP_DIR}/tools/gen_hle_nids.py" "${PS3RECOMP_DIR}/tools/nid_database.py"
            ${HLE_NID_SOURCES} "${HLE_NID_SOURCE_LIST}"
    COMMENT "Generating the HLE NID -> handler table")

# ---------------------------------------------------------------------------
# The program
# ---------------------------------------------------------------------------
# The PPU scaffold includes the lifter's ppu_recomp.h, for the context and the helpers, which are the same whichever
# program was lifted; the function table comes from the DLL (port/game_module_host.c).
set(PS3RECOMP_SCAFFOLD
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_loader.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_hle.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_fs.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_sysprx.cpp")
if(PS3RECOMP_NO_DECRYPT)
    set_source_files_properties("${PS3RECOMP_DIR}/runtime/ppu/ppu_fs.cpp" PROPERTIES COMPILE_DEFINITIONS PS3RECOMP_NO_DECRYPT)
endif()
set(port_includes
    "${PS3RECOMP_DIR}" "${PS3RECOMP_DIR}/include" "${PS3RECOMP_DIR}/runtime/ppu" "${PS3RECOMP_DIR}/runtime/spu"
    "${PS3RECOMP_DIR}/runtime/memory" "${PS3RECOMP_DIR}/runtime/syscalls" "${PS3RECOMP_DIR}/runtime/platform"
    "${PS3RECOMP_DIR}/libs/video" "${CMAKE_CURRENT_SOURCE_DIR}/port")
# -fwrapv: the lift spells PPC arithmetic as signed C arithmetic, which must wrap.
# /W4: clang-cl takes -Wall for every warning there is.
set(port_options /W4 -Wno-unused-parameter -fno-strict-aliasing -fwrapv)

add_executable(Athena-R
    port/main.cpp
    port/diag.cpp
    port/stall_log.cpp
    port/stubs.cpp
    port/lfqueue.cpp
    port/back_to_menu.cpp
    port/picture.cpp
    port/ultrawide.cpp port/cheats.cpp port/qte.cpp port/textures.cpp
    port/shader_build.cpp
    port/options.cpp
    port/game_menu.cpp
    port/i18n.cpp
    port/trophies.cpp
    port/saves.cpp
    port/button_icons.cpp
    port/session.cpp
    port/builder.cpp
    port/launcher.cpp
    port/launcher_art.cpp
    port/cpu_check.c
    port/game_module_host.c
    port/app.rc
    ${PS3RECOMP_SCAFFOLD}
    ${HLE_NID_TABLE})
set_source_files_properties(port/app.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/port/athena.manifest;${CMAKE_CURRENT_SOURCE_DIR}/port/athena.ico;${CMAKE_CURRENT_SOURCE_DIR}/port/lang/id.po")
set_source_files_properties(port/options.cpp port/button_icons.cpp port/game_menu.cpp port/i18n.cpp port/trophies.cpp port/saves.cpp
    port/launcher.cpp port/session.cpp PROPERTIES COMPILE_OPTIONS "/utf-8")
set_source_files_properties(port/cpu_check.c PROPERTIES COMPILE_DEFINITIONS "")
target_include_directories(Athena-R PRIVATE "${RECOMP_ROOT}/menu" ${port_includes})
target_compile_options(Athena-R PRIVATE ${port_options} $<$<COMPILE_LANGUAGE:CXX>:/Zc:tlsGuards->)
target_link_libraries(Athena-R PRIVATE ps3recomp_runtime dbghelp user32 gdi32 winmm d2d1 dwrite dwmapi shell32
    ole32 virtdisk dxgi)
set_target_properties(Athena-R PROPERTIES LINKER_LANGUAGE CXX)
target_link_options(Athena-R PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:athena_entry /MANIFEST:NO "/MAP:${CMAKE_BINARY_DIR}/Athena-R.map")

# ---------------------------------------------------------------------------
# The lifted SPU code, compiled once for the three DLLs
# ---------------------------------------------------------------------------
include("${PS3RECOMP_DIR}/cmake/PS3RecompSPU.cmake")
set(PS3RECOMP_SPU_MERGE_CHUNKS ON)
ps3recomp_generate_spu("${CMAKE_CURRENT_BINARY_DIR}/generated_spu" ${PORT_SPU_INPUTS})
file(GLOB WWS_PM_SOURCES CONFIGURE_DEPENDS "${SPU_ROOT}/wwspm/*.c")
if(NOT WWS_PM_SOURCES)
    message(FATAL_ERROR "No ${SPU_ROOT}/wwspm: python scripts/athena.py lift")
endif()
set(spu_defs SPU_USE_DISPATCH_MT SPU_INLINE_MFC_PARAMS PS3_GAME_MODULE SPU_LS_NO_DIAG SPU_FLOAT_RZ_ONLY)
set(spu_options -w -O2 -msse4.1 -mavx2 -mfma -ffp-contract=off /GS-)
add_library(athena_spu OBJECT ${SPU_GENERATED_SOURCES} ${WWS_PM_SOURCES})
target_include_directories(athena_spu PRIVATE ${port_includes})
target_compile_definitions(athena_spu PRIVATE ${spu_defs})
target_compile_options(athena_spu PRIVATE ${port_options} ${spu_options})

# ---------------------------------------------------------------------------
# The game's code
# ---------------------------------------------------------------------------
# -w: warnings about generated code are nobody's to act on. /bigobj: a lifted file passes the format's section limit.
# -mfma: PPC fmadd is lifted as fma(), a CRT call without it. PPU_MM_LEAN: the lean memory helpers (main.cpp calls
# ppu_mm_fix before the guest runs). PPU_FAST_FP: the host's NaN in place of the PPC's, which God of War's frames do not show.
foreach(program IN LISTS PROGRAMS)
    file(GLOB sources CONFIGURE_DEPENDS "${RECOMP_ROOT}/${program}/*.cpp")
    if(NOT sources)
        message(FATAL_ERROR "No lifted code in ${RECOMP_ROOT}/${program}: python scripts/athena.py lift")
    endif()
    list(LENGTH sources count)
    message(STATUS "athena_${program}: ${count} lifted files")
    set(target athena_${program})
    add_library(${target} SHARED port/game_module.c "${SPU_ROOT}/${program}/job_regions.c" ${sources}
                $<TARGET_OBJECTS:athena_spu>)
    target_include_directories(${target} PRIVATE "${RECOMP_ROOT}/${program}" ${port_includes})
    target_compile_options(${target} PRIVATE ${port_options} -w /bigobj /GS- /clang:-ffp-contract=off /clang:-mfma
                           $<$<COMPILE_LANGUAGE:CXX>:/Zc:tlsGuards->)
    target_compile_definitions(${target} PRIVATE PPU_MM_LEAN PPU_FAST_FP)
    set_target_properties(${target} PROPERTIES LINKER_LANGUAGE CXX)
    target_link_options(${target} PRIVATE /NODEFAULTLIB /NOENTRY /MANIFEST:NO "/MAP:${CMAKE_BINARY_DIR}/${target}.map")
    target_link_libraries(${target} PRIVATE kernel32)
endforeach()
