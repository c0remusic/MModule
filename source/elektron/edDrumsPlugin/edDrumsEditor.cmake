# The editor, after the Lockstep mockup (.scratch/elektron-drums/concepts/t.html), included by CMakeLists.txt: its
# sources in the plug-in, its face, and its test
set(ED_DRUMS_EDITOR_SOURCES
	edDrumsEditor.cpp edDrumsEditor.h edDrumsEditorPages.cpp edDrumsEditorPages.h edDrumsEditorScreen.cpp
	edDrumsEditorScreen.h edDrumsEditorPageHost.h edDrumsEditorFx.h edDrumsEditorFx.cpp
	edDrumsEditorKits.h edDrumsEditorKits.cpp edDrumsEditorMaster.h edDrumsEditorMaster.cpp
	edDrumsEditorBrowse.h edDrumsEditorBrowse.cpp
	edDrumsEditorSeq.h edDrumsEditorSeq.cpp edDrumsEditorTrack.h edDrumsEditorTrack.cpp
	edDrumsEditorPattern.h edDrumsEditorPattern.cpp edDrumsEditorMix.h edDrumsEditorMix.cpp)
target_sources(edDrumsPlugin PRIVATE ${ED_DRUMS_EDITOR_SOURCES})
source_group("editor" FILES ${ED_DRUMS_EDITOR_SOURCES})

set(ED_DRUMS_FONTS)
# The style guide's face, its two weights and the v17 grammar's thin numerals (SIL OFL 1.1, fonts/OFL.txt)
foreach(weight Medium SemiBold ExtraLight)
	list(APPEND ED_DRUMS_FONTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/lockstep/fonts/BarlowSemiCondensed-${weight}.ttf)
endforeach()
juce_add_binary_data(edDrumsLockstepAssets HEADER_NAME LockstepAssets.h NAMESPACE LockstepAssets
	SOURCES ${ED_DRUMS_FONTS})
set_property(TARGET edDrumsLockstepAssets PROPERTY FOLDER "Elektron")
target_link_libraries(edDrumsPlugin PRIVATE edDrumsLockstepAssets)

if(BUILD_TESTING)
	# Headless: one control per parameter, a cell's drag in one gesture, a step key's click, each page to a PNG
	add_executable(edDrumsEditorTest edDrumsEditorTest.cpp)
	target_link_libraries(edDrumsEditorTest PRIVATE edDrumsPlugin edDrums mdProtocol juce_plugin_modules)
	target_compile_definitions(edDrumsEditorTest PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
		ED_DRUMS_NAME="${ED_DRUMS_NAME}")
	add_test(NAME edDrumsEditorTest COMMAND edDrumsEditorTest)
	set_tests_properties(edDrumsEditorTest PROPERTIES TIMEOUT 120)
	set_property(TARGET edDrumsEditorTest PROPERTY FOLDER "Elektron/test")

	# By hand, not a test, on Windows: memory, the editor's opening, frames and layouts, a block's cost (before and
	# after a change)
	if(WIN32)
		add_executable(edDrumsPerfBench edDrumsPerfBench.cpp)
		target_link_libraries(edDrumsPerfBench PRIVATE edDrumsPlugin edDrums mdProtocol juce_plugin_modules)
		target_compile_definitions(edDrumsPerfBench PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
			ED_DRUMS_NAME="${ED_DRUMS_NAME}")
		set_property(TARGET edDrumsPerfBench PROPERTY FOLDER "Elektron/test")
	endif()
endif()
