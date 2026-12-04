cmake_minimum_required(VERSION 3.15)

option(${CMAKE_PROJECT_NAME}_SYNTH_ELEKTRON "Build MD Drums" on)
# Lockstep's own build: the plug-in alone on JUCE 9 (source/JUCE9), without the Gearmulator layers it does not use, in a
# build directory of its own (temp/cmake_lockstep). Off, the rest: MoDule and ST Drums on the JUCE fork (source/JUCE)
option(${CMAKE_PROJECT_NAME}_LOCKSTEP "Build Lockstep alone, on JUCE 9" off)

# ----------------- Add our cmake scripts to IDE

add_custom_target(cmakeScripts SOURCES
	exporttarget.cmake
	juce.cmake
	macsetup.cmake
	macsetup.command.in
	runAuValidation.cmake
	skins.cmake
	skins.h.in
	../base.cmake)

# ----------------- DSP56300 emulator

set(ASMJIT_STATIC TRUE)
set(ASMJIT_NO_INSTALL TRUE)
set(BUILD_SHARED_LIBS OFF)

add_subdirectory(dsp56300/source)

# ----------------- Common libraries

add_subdirectory(baseLib)
add_subdirectory(synthLib)
add_subdirectory(libresample)

add_subdirectory(3rdparty)

include(macsetup.cmake)
include(skins.cmake)
include(exporttarget.cmake)

# ----------------- network bridge

add_subdirectory(ptypes EXCLUDE_FROM_ALL)
add_subdirectory(networkLib EXCLUDE_FROM_ALL)
add_subdirectory(bridge)

# ----------------- Juce based audio plugin dependencies

set_property(GLOBAL PROPERTY USE_FOLDERS YES)
if(${CMAKE_PROJECT_NAME}_BUILD_JUCEPLUGIN)
	set(JUCE_ENABLE_MODULE_SOURCE_GROUPS ON CACHE BOOL "" FORCE)
endif()
if(${CMAKE_PROJECT_NAME}_BUILD_JUCEPLUGIN AND ${CMAKE_PROJECT_NAME}_LOCKSTEP)
	add_subdirectory(JUCE9 EXCLUDE_FROM_ALL)
	include(juce.cmake)
elseif(${CMAKE_PROJECT_NAME}_BUILD_JUCEPLUGIN)
	add_subdirectory(JUCE EXCLUDE_FROM_ALL)
	# Visual Studio omits test executables from an excluded subdirectory's
	# top-level solution, so explicit `cmake --build --target` calls cannot find
	# them. Keep normal release builds lazy while making shared tests addressable
	# on every generator when testing is requested.
	if(BUILD_TESTING)
		add_subdirectory(jucePluginLib)
	else()
		add_subdirectory(jucePluginLib EXCLUDE_FROM_ALL)
	endif()
	add_subdirectory(mcpServerLib EXCLUDE_FROM_ALL)
	add_subdirectory(juceRmlUi)
	add_subdirectory(juceRmlPlugin)
	add_subdirectory(juceUiLib EXCLUDE_FROM_ALL)
	add_subdirectory(jucePluginEditorLib EXCLUDE_FROM_ALL)
	add_subdirectory(jucePluginData EXCLUDE_FROM_ALL)
	include(juce.cmake)
endif()

# ----------------- dependencies

add_subdirectory(mc68k EXCLUDE_FROM_ALL)
add_subdirectory(hardwareLib EXCLUDE_FROM_ALL)

# ----------------- MD Drums

add_subdirectory(elektron)
