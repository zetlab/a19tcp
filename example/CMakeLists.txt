if(WIN32)
	set(PLATFORM_LIBS ws2_32)
else()
	set(PLATFORM_LIBS pthread m)
endif()

if(BUILD_STATIC)
	add_executable(example_a19tcp_static example_a19tcp.c)
	target_include_directories(example_a19tcp_static PRIVATE ../include)
	target_link_libraries(example_a19tcp_static PRIVATE a19tcp_static ${PLATFORM_LIBS})
endif()

if(BUILD_SHARED)
	add_executable(example_a19tcp_shared example_a19tcp.c)
	target_include_directories(example_a19tcp_shared PRIVATE ../include)
	target_link_libraries(example_a19tcp_shared PRIVATE a19tcp_shared ${PLATFORM_LIBS})

	if (A19TCP_SHARED_LIB_PATH AND A19TCP_SHARED_LIB_NAME)
		add_custom_command(TARGET example_a19tcp_shared POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy
				${A19TCP_SHARED_LIB_PATH}
				${CMAKE_CURRENT_BINARY_DIR}/${A19TCP_SHARED_LIB_NAME}
			COMMENT "Copying a19tcp shared library to output directory"
		)
	endif()
endif()

add_executable(example_a19tcp_source example_a19tcp.c ../include/a19tcp.h ../src/a19tcp.c)
target_include_directories(example_a19tcp_source PRIVATE ../include)
target_link_libraries(example_a19tcp_source PRIVATE ${PLATFORM_LIBS})
