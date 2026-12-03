cmake_minimum_required(VERSION 3.15)

# The instrument as a VST3, a plain JUCE AudioProcessor. Its name, Lockstep since 2026-11-11 (ticket 27 of
# .scratch/elektron-drums-v1), is the host's, the bundle's file name and the data folder's; the VST3 class stays the one
# PLUGIN_MANUFACTURER_CODE and PLUGIN_CODE make, so that the sets saved before load it.
set(ED_DRUMS_NAME "Lockstep")
project(edDrumsPlugin VERSION ${CMAKE_PROJECT_VERSION})

set(SOURCES edDrumsProcessor.cpp edDrumsProcessor.h edDrumsParameters.cpp edDrumsParameters.h edDrumsSampleFiles.cpp
	edDrumsSampleFiles.h edDrumsSampleLibrary.cpp edDrumsSampleLibrary.h edDrumsKits.cpp edDrumsKits.h
	edDrumsTrackSounds.cpp edDrumsTrackSounds.h edDrumsLockerImport.cpp edDrumsLockerImport.h edDrumsMachineFiles.cpp edDrumsMachineFiles.h edDrumsNames.cpp edDrumsNames.h
	edDrumsLocks.cpp edDrumsLocks.h edDrumsPushLink.cpp edDrumsPushLink.h edDrumsPushCompanion.cpp
	edDrumsPushCompanion.h)

juce_add_plugin(edDrumsPlugin
	COMPANY_NAME "c0remusic"
	IS_SYNTH TRUE
	NEEDS_MIDI_INPUT TRUE
	NEEDS_MIDI_OUTPUT FALSE
	IS_MIDI_EFFECT FALSE
	EDITOR_WANTS_KEYBOARD_FOCUS FALSE
	COPY_PLUGIN_AFTER_BUILD FALSE
	PLUGIN_MANUFACTURER_CODE C0rm
	PLUGIN_CODE Eldr
	PRODUCTS_FOLDER "${GEARMULATOR_JUCE_PRODUCTS_ROOT}/$<CONFIG>"
	FORMATS VST3
	PRODUCT_NAME "${ED_DRUMS_NAME}"
	VST3_AUTO_MANIFEST TRUE
	BUNDLE_ID "local.c0remusic.eldrums"
)

set_property(TARGET edDrumsPlugin PROPERTY ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shared-code/$<CONFIG>")

target_sources(edDrumsPlugin PRIVATE ${SOURCES})
source_group("source" FILES ${SOURCES})
removeJuceDependencies(edDrumsPlugin)
target_compile_definitions(edDrumsPlugin PUBLIC JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
target_compile_definitions(edDrumsPlugin PRIVATE ED_DRUMS_NAME="${ED_DRUMS_NAME}")
target_link_libraries(edDrumsPlugin PRIVATE edDrums mdProtocol juce_plugin_modules)
set_property(TARGET edDrumsPlugin PROPERTY FOLDER "Elektron")

# The factory's 16 Kits, their patterns, their Tracks' sounds and those hit once as samples (ticket 21), made with the
# plug-in itself: the Bank's first Slots, the Track sounds and the Locker's LOCKSTEP on the first open, a new
# instance's A01-A16
file(GLOB ED_DRUMS_FACTORY CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/factory/*.edkit
	${CMAKE_CURRENT_SOURCE_DIR}/resources/factory/*.edpattern
	${CMAKE_CURRENT_SOURCE_DIR}/resources/factory/sounds/*.edsound
	${CMAKE_CURRENT_SOURCE_DIR}/resources/factory/samples/*.flac)
juce_add_binary_data(edDrumsFactoryAssets HEADER_NAME FactoryAssets.h NAMESPACE FactoryAssets
	SOURCES ${ED_DRUMS_FACTORY})
set_property(TARGET edDrumsFactoryAssets PROPERTY FOLDER "Elektron")
target_link_libraries(edDrumsPlugin PRIVATE edDrumsFactoryAssets)

if(BUILD_TESTING)
	# With no flash image, needing none (it clears what leads to one)
	add_executable(edDrumsNoFlashTest edDrumsNoFlashTest.cpp)
	target_link_libraries(edDrumsNoFlashTest PRIVATE edDrumsPlugin edDrums mdProtocol juce_plugin_modules)
	target_compile_definitions(edDrumsNoFlashTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 ED_DRUMS_NAME="${ED_DRUMS_NAME}")
	add_test(NAME edDrumsNoFlashTest COMMAND edDrumsNoFlashTest)
	set_tests_properties(edDrumsNoFlashTest PROPERTIES TIMEOUT 300)
	set_property(TARGET edDrumsNoFlashTest PROPERTY FOLDER "Elektron/test")

	# The Locker's sources and what it reads of a folder, on files it writes itself; with GEARMULATOR_MD_FIRMWARE_BIN,
	# also an image's words imported
	add_executable(edDrumsSampleLibraryTest edDrumsSampleLibraryTest.cpp)
	target_link_libraries(edDrumsSampleLibraryTest PRIVATE edDrumsPlugin edDrums mdProtocol juce_plugin_modules)
	target_compile_definitions(edDrumsSampleLibraryTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
		ED_DRUMS_NAME="${ED_DRUMS_NAME}")
	add_test(NAME edDrumsSampleLibraryTest COMMAND edDrumsSampleLibraryTest)
	set_tests_properties(edDrumsSampleLibraryTest PROPERTIES TIMEOUT 120)
	set_property(TARGET edDrumsSampleLibraryTest PROPERTY FOLDER "Elektron/test")

	# The sequencer's Locks as they play and as a lane draws them, without a Processor or JUCE
	add_executable(edDrumsLocksTest edDrumsLocksTest.cpp edDrumsLocks.cpp edDrumsLocks.h)
	target_link_libraries(edDrumsLocksTest PRIVATE edDrums)
	add_test(NAME edDrumsLocksTest COMMAND edDrumsLocksTest)
	set_tests_properties(edDrumsLocksTest PROPERTIES TIMEOUT 60)
	set_property(TARGET edDrumsLocksTest PROPERTY FOLDER "Elektron/test")

	# The Push companion's link alone (ticket 22 of the v2 map): its OSC, its hello, two links on 127.0.0.1
	add_executable(edDrumsPushLinkTest edDrumsPushLinkTest.cpp edDrumsPushLink.cpp edDrumsPushLink.h)
	target_link_libraries(edDrumsPushLinkTest PRIVATE juce_plugin_modules)
	target_compile_definitions(edDrumsPushLinkTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
	add_test(NAME edDrumsPushLinkTest COMMAND edDrumsPushLinkTest)
	set_tests_properties(edDrumsPushLinkTest PROPERTIES TIMEOUT 60)
	set_property(TARGET edDrumsPushLinkTest PROPERTY FOLDER "Elektron/test")

	# The companion's protocol without a socket or a Processor
	add_executable(edDrumsPushCompanionTest edDrumsPushCompanionTest.cpp edDrumsPushCompanion.cpp edDrumsPushCompanion.h
		edDrumsPushLink.cpp edDrumsPushLink.h)
	target_link_libraries(edDrumsPushCompanionTest PRIVATE edDrums juce_plugin_modules)
	target_compile_definitions(edDrumsPushCompanionTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
	add_test(NAME edDrumsPushCompanionTest COMMAND edDrumsPushCompanionTest)
	set_tests_properties(edDrumsPushCompanionTest PROPERTIES TIMEOUT 60)
	set_property(TARGET edDrumsPushCompanionTest PROPERTY FOLDER "Elektron/test")

	# The host's transport, the frozen IDs, every parameter against the engine, the state (GEARMULATOR_MD_FIRMWARE_BIN:
	# exit 77 without it)
	add_executable(edDrumsProcessorTest edDrumsProcessorTest.cpp)
	target_link_libraries(edDrumsProcessorTest PRIVATE edDrumsPlugin edDrums opendrum mdProtocol juce_plugin_modules)
	target_compile_definitions(edDrumsProcessorTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 ED_DRUMS_NAME="${ED_DRUMS_NAME}"
		ED_DRUMS_PARAMETER_IDS="${CMAKE_CURRENT_SOURCE_DIR}/edDrumsParameterIds.txt")
	# Its tests hold several Processors (88 KB each) on the stack at once, which a host never does: 1 MB overflowed once
	# the sample layer's parameters came (ticket 06 of the v2 map)
	if(MSVC)
		target_link_options(edDrumsProcessorTest PRIVATE /STACK:8388608)
	endif()
	add_test(NAME edDrumsProcessorTest COMMAND edDrumsProcessorTest)
	set_tests_properties(edDrumsProcessorTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)
	set_property(TARGET edDrumsProcessorTest PROPERTY FOLDER "Elektron/test")

	# A Syntakt machine's Machine 1-8 in its SYN page's order: against the original (SYNTAKT_SECTION3, SYNTAKT_SECTION7),
	# and the states and Kits of before (GEARMULATOR_MD_FIRMWARE_BIN: exit 77 without it)
	add_executable(edDrumsSyntaktSlotsTest edDrumsSyntaktSlotsTest.cpp)
	target_link_libraries(edDrumsSyntaktSlotsTest PRIVATE edDrumsPlugin edDrums stEngine mdProtocol juce_plugin_modules)
	target_compile_definitions(edDrumsSyntaktSlotsTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
		ED_DRUMS_NAME="${ED_DRUMS_NAME}")
	add_test(NAME edDrumsSyntaktSlotsTest COMMAND edDrumsSyntaktSlotsTest)
	set_tests_properties(edDrumsSyntaktSlotsTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)
	set_property(TARGET edDrumsSyntaktSlotsTest PROPERTY FOLDER "Elektron/test")
endif()

if(BUILD_TESTING AND TARGET edDrumsPlugin_VST3)
	# The VST3 itself, loaded through JUCE's VST3 hosting as Live loads it, against the engine driven directly
	# (GEARMULATOR_MD_FIRMWARE_BIN: exit 77 without it)
	add_executable(edDrumsVst3HostTest edDrumsVst3HostTest.cpp)
	target_link_libraries(edDrumsVst3HostTest PRIVATE edDrums juce::juce_audio_processors juce::juce_gui_basics)
	target_compile_definitions(edDrumsVst3HostTest PRIVATE ED_DRUMS_NAME="${ED_DRUMS_NAME}"
		JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_STANDALONE_APPLICATION=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0
		JUCE_PLUGINHOST_AU=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
		ED_DRUMS_PARAMETER_IDS="${CMAKE_CURRENT_SOURCE_DIR}/edDrumsParameterIds.txt")
	add_dependencies(edDrumsVst3HostTest edDrumsPlugin_VST3)
	add_test(NAME edDrumsVst3HostTest COMMAND edDrumsVst3HostTest "$<TARGET_FILE:edDrumsPlugin_VST3>")
	set_tests_properties(edDrumsVst3HostTest PROPERTIES LABELS "FirmwareTest;AudioIo" SKIP_RETURN_CODE 77 TIMEOUT 300)
	set_property(TARGET edDrumsVst3HostTest PROPERTY FOLDER "Elektron/test")
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/edDrumsEditor.cmake OPTIONAL)
