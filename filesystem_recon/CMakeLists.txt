cmake_minimum_required(VERSION 3.20)
project(FileSystem_Stdio)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release)
# Original has RSDS PDB debug directory (c:\buildslave\...FileSystem_Stdio.pdb) + feat/coffgrp
# Enable PDB to match original's 3 debug entries (was 1 with NONE)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "ProgramDatabase")

# Source files
set(SOURCES
    src/dllmain.cpp
    src/CFileSystem.cpp
    src/CFileHandle.cpp
    src/PackFile.cpp
    src/CompatImports.cpp
    res/FileSystem_Stdio.rc
)

# Header files
set(HEADERS
    include/interface.h
    include/FileSystem.h
    include/CFileSystem.h
    include/CFileHandle.h
    include/CSearchPath.h
    include/PackFile.h
)

# Create DLL
add_library(FileSystem_Stdio SHARED ${SOURCES} ${HEADERS})

# Deprecated CRT calls (fopen, strncpy, ...) are intentional: they keep the
# original import table. Silence C4996 instead of changing the CRT surface.
target_compile_definitions(FileSystem_Stdio PRIVATE _CRT_SECURE_NO_WARNINGS)

# Output name
set_target_properties(FileSystem_Stdio PROPERTIES
    OUTPUT_NAME "FileSystem_Stdio"
    PREFIX ""
    SUFFIX ".dll"
)

# Include directories
target_include_directories(FileSystem_Stdio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Compiler flags
if(MSVC)
    # Original DLL characteristics: 0x140 = DYNAMICBASE | NXCOMPAT, checksum 0x1CEF0, subsystem Windows GUI
    # Linker version original = 14.29, we use 14.51 but keep compatible flags:
    # Remove /DYNAMICBASE:NO /NXCOMPAT:NO to match original 0x140 flags
    # Keep similar optimization; original built with PGO/LTCG off but with /OPT:REF,ICF
    target_compile_options(FileSystem_Stdio PRIVATE /W4 /EHsc /O2 /GF /Gy)
    target_link_options(FileSystem_Stdio PRIVATE
        /DLL
        /SUBSYSTEM:WINDOWS
        /OPT:REF
        /OPT:ICF
        /INCREMENTAL:NO
        /DYNAMICBASE
        /NXCOMPAT
        $<$<EQUAL:${CMAKE_SIZEOF_VOID_P},4>:/LARGEADDRESSAWARE>
        $<$<EQUAL:${CMAKE_SIZEOF_VOID_P},4>:/BASE:0x10000000>
        /DEBUG
        /PDB:${CMAKE_CURRENT_BINARY_DIR}/FileSystem_Stdio.pdb
        /PDBALTPATH:c:\\buildslave\\goldsrc_win32\\build\\GoldSrc\\build-release-sln\\filesystem\\FileSystem_Stdio\\FileSystem_Stdio.pdb
        /LTCG:OFF
    )
else()
    target_compile_options(FileSystem_Stdio PRIVATE -Wall -Wextra)
endif()
