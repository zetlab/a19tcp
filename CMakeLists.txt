cmake_minimum_required (VERSION 3.10)

project (a19tcp VERSION 1.0.0 LANGUAGES C)

option(BUILD_SHARED "Build shared library" ON)
option(BUILD_STATIC "Build static library" ON)
option(BUILD_EXAMPLES "Build examples" ON)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(A19TCP_INCLUDE
	include/a19tcp.h
)

set(A19TCP_SOURCES
	src/a19tcp.c
)

if(WIN32)
	set(PLATFORM_LIBS ws2_32)
else()
	set(PLATFORM_LIBS pthread)
endif()

if(BUILD_STATIC)
	add_library(a19tcp_static STATIC ${A19TCP_SOURCES} ${A19TCP_INCLUDE})
	target_include_directories(a19tcp_static PRIVATE src include)
	set_target_properties(a19tcp_static PROPERTIES
		OUTPUT_NAME "a19tcp_s"
		VERSION ${PROJECT_VERSION}
		SOVERSION ${PROJECT_VERSION_MAJOR}
		POSITION_INDEPENDENT_CODE ON
	)
endif()

if(BUILD_SHARED)
	add_library(a19tcp_shared SHARED ${A19TCP_SOURCES} ${A19TCP_INCLUDE})
	target_include_directories(a19tcp_shared PRIVATE src include)
	target_link_libraries(a19tcp_shared PRIVATE ${PLATFORM_LIBS})
	if(MSVC)
		set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
		target_sources(a19tcp_shared PRIVATE win32/a19tcp.def)
	endif()
	set(A19TCP_SHARED_LIB_PATH $<TARGET_FILE:a19tcp_shared> CACHE INTERNAL "A19TCP_SHARED_LIB_PATH")
	set(A19TCP_SHARED_LIB_NAME $<TARGET_FILE_NAME:a19tcp_shared> CACHE INTERNAL "A19TCP_SHARED_LIB_NAME")
	set_target_properties(a19tcp_shared PROPERTIES
		OUTPUT_NAME "a19tcp"
		VERSION ${PROJECT_VERSION}
		SOVERSION ${PROJECT_VERSION_MAJOR}
		POSITION_INDEPENDENT_CODE ON
	)
endif()

if(MSVC)
	add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

if(BUILD_EXAMPLES)
	add_subdirectory(example)
endif()
