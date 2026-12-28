# LegacyClonk
#
# Copyright (c) 2017-2025, The LegacyClonk Team and contributors
#
# Distributed under the terms of the ISC license; see accompanying file
# "COPYING" for details.
#
# "Clonk" is a registered trademark of Matthes Bender, used with permission.
# See accompanying file "TRADEMARK" for details.
#
# To redistribute this file separately, substitute the full license texts
# for the above references.

cmake_minimum_required(VERSION 3.16)

# Prefer GLVND OpenGL libraries
cmake_policy(SET CMP0072 NEW)

# Enable <PackageName>_ROOT for find_package
cmake_policy(SET CMP0074 NEW)

# Enable option() honoring existing variables
cmake_policy(SET CMP0077 NEW)

project("LegacyClonk" LANGUAGES CXX)

set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")


include(GetArchitecture)

if (TARGET_ARCHITECTURE_KNOWN)
	message(STATUS "Determined target architecture: ${TARGET_ARCHITECTURE}")
else ()
	message(FATAL_ERROR "Could not determine target architecture")
endif ()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)


include(CheckCXXSymbolExists)
include(CheckIncludeFileCXX)
include(CMakeDependentOption)
include(FetchContent)

# Make sure headers of the project are found
include_directories(src)

# Additional directory to search for library files
set(EXTRA_DEPS_DIR "deps" CACHE PATH "Additional directory to search for libraries and headers")
include_directories(${EXTRA_DEPS_DIR}/include)
link_directories("${EXTRA_DEPS_DIR}/lib")
list(APPEND CMAKE_PREFIX_PATH ${EXTRA_DEPS_DIR})

# Add cmake directory to module path
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

# Set by android/app/build.gradle.kts. The toolchain looks for libraries only there and in the system.
if (LC_ANDROID_PREFIX)
	list(PREPEND CMAKE_PREFIX_PATH "${LC_ANDROID_PREFIX}/${ANDROID_ABI}")
	list(PREPEND CMAKE_FIND_ROOT_PATH "${LC_ANDROID_PREFIX}/${ANDROID_ABI}")
endif ()

# Define options

option(DEBUGREC "Write additional debug control to records" OFF)
option(SOLIDMASK_DEBUG "Solid mask debugging" OFF)
option(USE_CONSOLE "Dedicated server mode (compile as pure console application)" OFF)
option(USE_LTO "Enable Link Time Optimization" ON)
option(USE_PCH "Precompile Headers" ON)
option(USE_STAT "Enable internal performance statistics for developers" OFF)
option(USE_TESTS "Enable testing" OFF)

# ENABLE_SOUND
CMAKE_DEPENDENT_OPTION(ENABLE_SOUND "Compile with sound support" ON
	"NOT USE_CONSOLE" OFF)
# USE_SDL_MIXER
CMAKE_DEPENDENT_OPTION(USE_SDL_MIXER "Whether SDL2_mixer shall be used for sound" ON
	"ENABLE_SOUND" OFF)
# USE_SDL_MAINLOOP: the game always runs with SDL, only the dedicated server does not need it
if (USE_CONSOLE)
	set(USE_SDL_MAINLOOP OFF)
else ()
	set(USE_SDL_MAINLOOP ON)
endif ()
# USE_MINIUPNPC
if (ANDROID OR IOS OR LC_SAILFISH)
	set(LC_MOBILE ON)
	# Like OpenClonk Mobile: games over the internet are reached with the netpuncher
	set(USE_MINIUPNPC OFF)
endif ()
option(USE_MINIUPNPC "Use miniupnpc for UPnP support" ON)
# USE_SYSTEM_SPDLOG
option(USE_SYSTEM_SPDLOG "Use system spdlog instead of local checkout" OFF)

if (USE_LTO)
	include(CheckIPOSupported)
	check_ipo_supported()

	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif ()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	add_compile_options(-Wall -Wextra)

	add_compile_options(
		-Werror=cast-function-type
		-Werror=dangling-else
		-Werror=ignored-qualifiers
		-Werror=implicit-fallthrough
		-Werror=misleading-indentation
		-Werror=suggest-override
		-Werror=parentheses
		-Werror=reorder
		-Werror=type-limits
	)
	add_compile_options(-Wno-overloaded-virtual -Wno-unused-parameter -Wno-missing-field-initializers)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
	add_compile_options(-Wall -Wextra)

	add_compile_options(
		-Werror=cast-function-type-mismatch
		-Werror=dangling-else
		-Werror=ignored-qualifiers
		-Werror=implicit-fallthrough
		-Werror=inconsistent-missing-override
		-Werror=misleading-indentation
		-Werror=parentheses
		-Werror=reorder
		-Werror=type-limits
	)

	add_compile_options(-Wno-overloaded-virtual -Wno-unused-parameter -Wno-missing-designated-field-initializers -Wno-missing-field-initializers)
endif ()

# Fused multiply-add rounds differently, so it could desynchronize network games between devices
add_compile_options(-ffp-contract=off)

# char has no sign on ARM with Linux and Android. The engine and its scripts were written for one that has, and all
# devices have to calculate the same.
add_compile_options(-fsigned-char)

# Adds the lines of file LIST_FILE to variable TARGET_LIST
function(append_filelist TARGET_LIST LIST_FILE)
	include("cmake/filelists/${LIST_FILE}.cmake")
	list(APPEND ${TARGET_LIST} ${FILE_LIST})
	set(${TARGET_LIST} "${${TARGET_LIST}}" PARENT_SCOPE)
endfunction()

# Makes a text file includable
# https://stackoverflow.com/a/47801116

function(make_includable INPUT_FILE OUTPUT_VAR)
	set(DELIM "for_c++_include")
	set(CHUNK_SIZE 2048)

	file(READ "${INPUT_FILE}" CONTENT)
	set(RESULT "")

	string(LENGTH "${CONTENT}" LENGTH)
	foreach (BEGIN RANGE 0 ${LENGTH} ${CHUNK_SIZE})
		string(SUBSTRING "${CONTENT}" ${BEGIN} ${CHUNK_SIZE} PART)
		set(PART "R\"${DELIM}(${PART})${DELIM}\" ")
		string(APPEND RESULT "${PART}")
	endforeach ()

	set(${OUTPUT_VAR} "${RESULT}" PARENT_SCOPE)
endfunction()

# Add engine target

append_filelist(CLONK_SOURCES Engine)

set(LICENSES
	"COPYING@LegacyClonk@ISC"
	"TRADEMARK@Clonk Trademark"
	"licenses/clonk_content_license.txt@Game content@CC BY-NC 4.0"
	"licenses/Inter.txt@Inter@OFL 1.1"
	"licenses/FreeType.txt@FreeType@FTL"
	"licenses/fmt.txt@fmt@MIT"
	"licenses/libjpeg-turbo.txt@libjpeg-turbo@IJG, BSD"
	"licenses/libpng.txt@libpng@libpng"
	"licenses/libxmp.txt@libxmp@MIT"
	"licenses/SDL2.txt@SDL2@zlib"
	"licenses/SDL2_mixer.txt@SDL2_mixer@zlib"
	"licenses/spdlog.txt@spdlog@MIT"
	"licenses/zlib.txt@zlib@zlib")

# The app for iPhone and iPad does without them
if (NOT LC_PLATFORM_IOS AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
	list(APPEND LICENSES
		"licenses/curl.txt@curl@curl"
		"licenses/OpenSSL.txt@OpenSSL@Apache 2.0")
endif ()

include(deps/licenses.cmake OPTIONAL)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(LICENSES_TEXT "")
set(FIRST TRUE)
foreach (LICENSE IN LISTS LICENSES)
	if (NOT ${FIRST})
		string(APPEND LICENSES_TEXT ",\n")
	endif ()
	set(FIRST FALSE)

	string(REGEX MATCH "^([^@]+)@([^@]+)(@([^@]+))?$" PARTS "${LICENSE}")
	make_includable("${CMAKE_MATCH_1}" THIS_LICENSE_TEXT)
	string(APPEND LICENSES_TEXT "{\"${CMAKE_MATCH_2}\", R\"(${CMAKE_MATCH_4})\", ${THIS_LICENSE_TEXT}}")
endforeach ()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/licenses.h" "${LICENSES_TEXT}")
include_directories("${CMAKE_CURRENT_BINARY_DIR}")

if (ENABLE_SOUND)
	if (USE_SDL_MIXER)
		list(APPEND CLONK_SOURCES src/C4AudioSystemSdl.cpp)
		list(APPEND CLONK_SOURCES src/C4AudioSystemSdl.h)
	endif ()
endif ()

list(APPEND CLONK_SOURCES src/StdAppUnix.cpp)

if (USE_SDL_MAINLOOP OR USE_SDL_MIXER)
	append_filelist(CLONK_SOURCES EngineSdl)
endif ()

if (USE_SDL_MAINLOOP)
	append_filelist(CLONK_SOURCES EngineSdlMainloop)
endif ()

list(APPEND CLONK_SOURCES
	src/StdJpegLibjpeg.cpp src/StdPNGLibpng.cpp)

if (USE_CONSOLE)
	append_filelist(CLONK_SOURCES EngineConsole)
endif ()

if (USE_MINIUPNPC)
	list(APPEND CLONK_SOURCES src/C4Network2UPnPMiniUPnPc.cpp)
else ()
	list(APPEND CLONK_SOURCES src/C4Network2UPnPDummy.cpp)
endif ()

if (USE_CONSOLE)
	add_executable(clonk ${CLONK_SOURCES})
	target_compile_definitions(clonk PRIVATE USE_CONSOLE=1)
elseif (ANDROID)
	# SDLActivity loads libmain.so
	add_library(clonk SHARED ${CLONK_SOURCES})
	set_target_properties(clonk PROPERTIES OUTPUT_NAME main)
else ()
	add_executable(clonk ${CLONK_SOURCES})
endif ()
target_link_libraries(clonk standard)
target_compile_definitions(clonk PRIVATE C4ENGINE)

# The app runs on phones and tablets only. Builds on a computer are for tests; they show the
# menus of Android, or with LC_PREVIEW_IOS those of iPhone and iPad.
option(LC_PREVIEW_IOS "Show the menus of iPhone and iPad in a test build on a computer" OFF)
if (ANDROID)
	set(LC_PLATFORM ANDROID)
elseif (IOS)
	set(LC_PLATFORM IOS)
elseif (LC_SAILFISH)
	set(LC_PLATFORM SAILFISH)
endif ()
file(STRINGS AppVersion.txt LC_APP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS AppVersion.txt)
target_compile_definitions(clonk PRIVATE
	LC_PLATFORM_MOBILE
	C4RELEASE="${LC_APP_VERSION}"
	$<$<BOOL:${LC_PLATFORM}>:LC_PLATFORM_${LC_PLATFORM}>
	$<$<BOOL:${LC_PREVIEW_IOS}>:LC_PREVIEW_IOS>)

if (IOS)
	include(cmake/AppIOS.cmake)
endif ()

set(RES_STR_TABLE_INPUT "${CMAKE_SOURCE_DIR}/src/C4ResStrTable.txt")
set(RES_STR_TABLE_OUTPUT_CPP "${CMAKE_BINARY_DIR}/generated/C4ResStrTableGenerated.cpp")
set(RES_STR_TABLE_OUTPUT_H "${CMAKE_BINARY_DIR}/generated/C4ResStrTableGenerated.h")

add_custom_command(
	OUTPUT "${RES_STR_TABLE_OUTPUT_CPP}" "${RES_STR_TABLE_OUTPUT_H}"
	COMMAND "${CMAKE_COMMAND}" -DINPUT_FILE=${RES_STR_TABLE_INPUT} -DOUTPUT_FILE_CPP=${RES_STR_TABLE_OUTPUT_CPP} -DOUTPUT_FILE_H=${RES_STR_TABLE_OUTPUT_H} -P "${CMAKE_SOURCE_DIR}/cmake/GenerateStringTableFiles.cmake"
	DEPENDS ${RES_STR_TABLE_INPUT} "${CMAKE_SOURCE_DIR}/cmake/GenerateStringTableFiles.cmake"
	VERBATIM
)

target_sources(clonk PUBLIC ${RES_STR_TABLE_OUTPUT_CPP} ${RES_STR_TABLE_OUTPUT_H})

# Add c4group target

if (NOT LC_MOBILE)
	append_filelist(C4GROUP_SOURCES C4Group)

	add_executable(c4group ${C4GROUP_SOURCES})
	target_link_libraries(c4group standard)
	target_compile_definitions(c4group PRIVATE USE_CONSOLE)
endif ()

# Add libstandard target

append_filelist(LIBSTANDARD_SOURCES Std)

if (APPLE)
	# Use the system's CommonCrypto, so that the app contains no encryption of its own
	list(APPEND LIBSTANDARD_SOURCES src/StdSha1CommonCrypto.cpp)
else ()
	list(APPEND LIBSTANDARD_SOURCES src/StdSha1OpenSSL.cpp)
endif ()

add_library(standard STATIC ${LIBSTANDARD_SOURCES})
target_compile_definitions(standard PRIVATE C4ENGINE)

# Set C4_OS macro
if (ANDROID)
	set(C4_OS "android")
elseif (IOS)
	set(C4_OS "ios")
elseif (APPLE)
	set(C4_OS "mac")
elseif (UNIX)
	set(C4_OS "linux")
else ()
	message(FATAL_ERROR "Unsupported platform: LegacyClonk is built for Android, iOS and Sailfish OS")
endif ()

# Link OpenSSL crypto library
if (NOT APPLE)
	find_package(OpenSSL)
	if (NOT TARGET OpenSSL::Crypto)
		message(FATAL_ERROR "Cannot find OpenSSL crypto library")
	endif ()
	target_link_libraries(standard OpenSSL::Crypto)
endif ()

# Link libraries

# Link Catch2
if (USE_TESTS)
	find_package(Catch2 3 REQUIRED)
endif ()

# Link CURL
find_package(CURL REQUIRED)
target_link_libraries(clonk CURL::libcurl)

# Link fmt
find_package(fmt REQUIRED)
target_link_libraries(standard fmt::fmt)
list(APPEND PCH_EXTRA <fmt/format.h> <fmt/printf.h>)

# Link Freetype
if (NOT USE_CONSOLE)
	find_package(Freetype REQUIRED)
	target_link_libraries(clonk Freetype::Freetype)
	set(HAVE_FREETYPE 1)
endif ()

# Link iconv (Android and Sailfish OS use StdIconv)
if (NOT ANDROID AND NOT LC_SAILFISH)
	find_package(Iconv REQUIRED)
	target_link_libraries(clonk Iconv::Iconv)
endif ()
set(HAVE_ICONV 1)

# Link libjpeg
find_package(JPEG REQUIRED)
target_link_libraries(clonk JPEG::JPEG)

# Link OpenGL ES
if (NOT USE_CONSOLE)
	if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
		target_link_libraries(clonk "-framework OpenGLES")
	else ()
		find_library(GLES_LIBRARY NAMES GLESv3 GLESv2 REQUIRED)
		target_link_libraries(clonk ${GLES_LIBRARY})
	endif ()
endif ()

# Link libpng
find_package(PNG REQUIRED)
target_link_libraries(clonk PNG::PNG)

# Link the libraries of the home screen of Sailfish OS, see src/C4Sailfish.cpp
if (LC_SAILFISH)
	enable_language(C)
	find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
	find_library(WAYLAND_CLIENT_LIBRARY wayland-client REQUIRED)
	find_path(WAYLAND_CLIENT_INCLUDE_DIR wayland-client.h REQUIRED)
	find_path(DBUS_INCLUDE_DIR dbus/dbus.h PATH_SUFFIXES dbus-1.0 REQUIRED)
	find_path(DBUS_ARCH_INCLUDE_DIR dbus/dbus-arch-deps.h HINTS ${DBUS_INCLUDE_DIR} ${DBUS_INCLUDE_DIR}/..
		PATH_SUFFIXES dbus-1.0/include lib/dbus-1.0/include PATHS /usr/lib/${CMAKE_LIBRARY_ARCHITECTURE} REQUIRED)

	set(PROTOCOL "${CMAKE_SOURCE_DIR}/src/wayland-surface-extension.xml")
	set(PROTOCOL_HEADER "${CMAKE_BINARY_DIR}/generated/wayland-surface-extension-client-protocol.h")
	set(PROTOCOL_CODE "${CMAKE_BINARY_DIR}/generated/wayland-surface-extension-protocol.c")
	add_custom_command(OUTPUT "${PROTOCOL_HEADER}" "${PROTOCOL_CODE}"
		COMMAND "${WAYLAND_SCANNER}" client-header "${PROTOCOL}" "${PROTOCOL_HEADER}"
		COMMAND "${WAYLAND_SCANNER}" private-code "${PROTOCOL}" "${PROTOCOL_CODE}"
		DEPENDS "${PROTOCOL}" VERBATIM)
	set_source_files_properties("${PROTOCOL_CODE}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
	target_sources(clonk PRIVATE src/C4Sailfish.cpp src/C4Sailfish.h "${PROTOCOL_HEADER}" "${PROTOCOL_CODE}")
	target_include_directories(clonk SYSTEM PRIVATE "${CMAKE_BINARY_DIR}/generated"
		${WAYLAND_CLIENT_INCLUDE_DIR} ${DBUS_INCLUDE_DIR} ${DBUS_ARCH_INCLUDE_DIR})
	target_link_libraries(clonk ${WAYLAND_CLIENT_LIBRARY} ${CMAKE_DL_LIBS})
endif ()

# Link SDL2
if (USE_SDL_MAINLOOP OR USE_SDL_MIXER)
	find_package(SDL2 REQUIRED)
	if (SDL2_FOUND AND USE_SDL_MAINLOOP)
		set(USE_SDL_FOR_GAMEPAD ON)
	endif ()
	# (The iOS app contains the static library)
	target_link_libraries(clonk $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>)
endif ()

if (IOS)
	target_link_libraries(clonk SDL2::SDL2main)
endif ()

# Link SDL2_mixer
if (USE_SDL_MIXER)
	find_package(SDL2_mixer REQUIRED)
	target_link_libraries(clonk $<IF:$<TARGET_EXISTS:SDL2_mixer::SDL2_mixer>,SDL2_mixer::SDL2_mixer,SDL2_mixer::SDL2_mixer-static>)
endif ()

# Link spdlog
if (USE_SYSTEM_SPDLOG)
	find_package(spdlog REQUIRED)
else ()
	FetchContent_Declare(
		spdlog
		GIT_REPOSITORY https://github.com/gabime/spdlog.git
		GIT_TAG v1.14.1
	)

	set(SPDLOG_BUILD_EXAMPLE OFF)
	set(SPDLOG_DISABLE_DEFAULT_LOGGER ON)
	set(SPDLOG_ENABLE_PCH ${USE_PCH})
	set(SPDLOG_USE_STD_FORMAT ON)

	FetchContent_MakeAvailable(spdlog)

	target_compile_definitions(spdlog PUBLIC SPDLOG_EOL=\"\\x0A\")
endif ()

target_link_libraries(standard spdlog::spdlog)

# Link thread library
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads)
if (THREADS_FOUND)
	target_link_libraries(clonk Threads::Threads)
endif ()

# Link miniupnpc
if (USE_MINIUPNPC)
	find_package(miniupnpc CONFIG REQUIRED)
	target_link_libraries(clonk miniupnpc::miniupnpc)
endif ()

# Link zlib
find_package(ZLIB REQUIRED)
target_link_libraries(standard ZLIB::ZLIB)

# Setup testing

if (USE_TESTS)
	enable_testing()
	add_subdirectory(tests)
	get_property(MACRO_TARGETS DIRECTORY tests PROPERTY BUILDSYSTEM_TARGETS)
endif ()

list(PREPEND MACRO_TARGETS standard)

# Define macros

foreach (MACRO_TARGET ${MACRO_TARGETS})
	target_compile_definitions(${MACRO_TARGET} PUBLIC
		C4_OS="${C4_OS}"
		ICONV_CONST=
		# A standard product name for this project which is used in window registration etc.
		STD_PRODUCT="LegacyClonk"
		ZLIB_CONST=1
	)

	# Define macros if their variable is set
	foreach(MACRO_VAR
		DEBUGREC
		ENABLE_SOUND
		HAVE_FREETYPE
		HAVE_ICONV
		SOLIDMASK_DEBUG
		USE_SDL_FOR_GAMEPAD
		USE_SDL_MAINLOOP
		USE_SDL_MIXER
		USE_STAT
	)
		if (${MACRO_VAR})
			target_compile_definitions(${MACRO_TARGET} PUBLIC ${MACRO_VAR}=1)
		endif ()
	endforeach()

	# Define DEBUGREC_* macros if DEBUGREC is set
	if (DEBUGREC)
		foreach(DEBUGREC_MACRO
			MATSCAN=1
			MENU=1
			OBJCOM=1
			OCF=1
			PXS=1
			#RECRUITMENT=1
			SCRIPT=1
			START_FRAME=0
		)
			target_compile_definitions(${MACRO_TARGET} PUBLIC "DEBUGREC_${DEBUGREC_MACRO}")
		endforeach()
	endif ()
endforeach ()

# Precompile headers

function(set_up_pch TARGET)
	# Go through each source file of the target
	get_target_property(SOURCES ${TARGET} SOURCES)
	foreach(SOURCE ${SOURCES})
		get_source_file_property(SOURCE_GENERATED ${SOURCE} GENERATED)
		if (SOURCE_GENERATED)
			continue()
		endif ()

		file(STRINGS "${SOURCE}" SOURCE_LINES ENCODING UTF-8)
		# Include header files that use "#pragma once"
		if (SOURCE MATCHES ".*\.h$")
			foreach(SOURCE_LINE ${SOURCE_LINES})
				if (SOURCE_LINE MATCHES "^[\t ]*#[\t ]*pragma[\t ]*once$")
					list(APPEND PCH_LIST "${SOURCE}")
					break()
				endif ()
			endforeach()
		endif ()
		# Find C++ standard library headers used by the target and add them to the PCH list
		foreach(SOURCE_LINE ${SOURCE_LINES})
			string(REGEX MATCH "^[\t ]*#[\t ]*include[\t ]*<[\t ]*([_a-z]+)[\t ]*>" INCLUDE_MATCH "${SOURCE_LINE}")
			if (NOT INCLUDE_MATCH STREQUAL "")
				list(APPEND PCH_LIST "<${CMAKE_MATCH_1}>")
			endif ()
		endforeach()
	endforeach()
	# Don't precompile certain headers
	include("cmake/filelists/PchExclude.cmake")
	list(REMOVE_ITEM PCH_LIST ${FILE_LIST})
	# Include headers of external libraries
	list(APPEND PCH_LIST ${PCH_EXTRA})
	# Clean up PCH list
	list(REMOVE_DUPLICATES PCH_LIST)
	list(SORT PCH_LIST)
	# Enable PCH
	target_precompile_headers(${TARGET} PRIVATE ${PCH_LIST})
endfunction()

if (USE_PCH)
	foreach(TARGET c4group clonk standard)
		if (NOT TARGET ${TARGET})
			continue()
		endif ()
		set_up_pch(${TARGET})
	endforeach()
endif ()
