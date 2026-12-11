cmake_minimum_required(VERSION 3.15)

# The instrument's engine, without JUCE: 16 Tracks of either family, syntakt::fast or md::voice (ticket 11 of
# .scratch/elektron-drums-v1). mdEngine serves its flash image reader alone.
add_library(edDrums STATIC edDrumsAnalog.h edDrumsAnalogPort.h edDrumsAnalogShared.cpp edDrumsAnalogVoice.h edDrumsAnalogVoice.cpp
	edDrumsAnalogKick.cpp edDrumsAnalogKickVoice.cpp edDrumsAnalogSnare.cpp edDrumsAnalogSnareVoice.cpp
	edDrumsAnalogSynth.cpp edDrumsAnalogSynthVoice.cpp edDrumsAnalogUtility.cpp edDrumsAnalogUtilityVoice.cpp
	edDrumsAnalogRates.h edDrumsAnalogRates.cpp edDrumsAnalogMetal.cpp edDrumsAnalogMetalVoice.cpp
	edDrumsRytm.h edDrumsRytmControl.cpp edDrumsRytmVoice.h edDrumsRytmVoice.cpp
	edDrumsAnalogDrive.h edDrumsAnalogDrive.cpp edDrumsChain.h edDrumsChain.cpp edDrumsDt2Stages.h edDrumsDt2Stages.cpp edDrumsDt2Filters.h edDrumsDt2Filters.cpp
	edDrumsDt2Player.h edDrumsDt2Player.cpp edDrumsLayer.h edDrumsLayer.cpp edDrumsRytmSound.h edDrumsRytmSound.cpp
	edDrumsEngine.h edDrumsEngine.cpp edDrumsHitPreview.h edDrumsHitPreview.cpp edDrumsHouseWaves.h edDrumsHouseWaves.cpp
	edDrumsLfo.h edDrumsLfo.cpp edDrumsLibrary.h edDrumsLibrary.cpp edDrumsOversampler.h edDrumsOversampler.cpp
	edDrumsOversamplerKernel.h edDrumsOversamplerAvx2.cpp edDrumsMasterAvx2.cpp
	edDrumsMaster.h edDrumsMaster.cpp edDrumsRate.h edDrumsRate.cpp edDrumsRateAvx2.cpp edDrumsSamples.h edDrumsSamples.cpp
	edDrumsSendFx.h edDrumsSendFx.cpp edDrumsSends.h edDrumsSends.cpp edDrumsDt2Chorus.h edDrumsDt2Chorus.cpp
	edDrumsDt2Reverb.h edDrumsDt2Reverb.cpp edDrumsSequencer.h edDrumsSequencer.cpp edDrumsVintage.h edDrumsVintage.cpp
	edDrumsTunePitch.h edDrumsTunePitch.cpp)
target_include_directories(edDrums PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# The rates' FIRs in AVX2 and FMA, which run only where rate::fastFir() finds the CPU has them: their file alone built
# for it, as stEngine's stSimdAvx2.cpp
if(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "x64")
	set_source_files_properties(edDrumsRateAvx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
	# /fp:precise: under the Release build's /fp:fast, AVX2 lets the compiler fuse a multiply and an add that the SSE build
	# keeps apart, and the samples would differ
	set_source_files_properties(edDrumsOversamplerAvx2.cpp edDrumsMasterAvx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2;/fp:precise")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
	set_source_files_properties(edDrumsRateAvx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
	# AVX without FMA, so that nothing fuses a multiply and an add the SSE build keeps apart
	set_source_files_properties(edDrumsOversamplerAvx2.cpp edDrumsMasterAvx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-ffp-contract=off")
endif()
# The DT2's filters' setters, its chorus and its reverb in the order the DSP computes them, nothing reordered or fused;
# ANALOG ≈, whose vector kernel and scalar one must give the same samples
if(MSVC)
	set_source_files_properties(edDrumsDt2Filters.cpp edDrumsDt2Chorus.cpp edDrumsDt2Reverb.cpp edDrumsAnalogDrive.cpp
		PROPERTIES COMPILE_OPTIONS "/fp:precise")
else()
	set_source_files_properties(edDrumsDt2Filters.cpp edDrumsDt2Chorus.cpp edDrumsDt2Reverb.cpp edDrumsAnalogDrive.cpp
		PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
target_link_libraries(edDrums PUBLIC mdVoice mdFast stFast cyFast sophie PRIVATE mdEngine opendrum)
set_property(TARGET edDrums PROPERTY FOLDER "Elektron")

if(BUILD_TESTING)
	# A Hit at its note's sample on every machine, what an off voice costs and changes, Chokes and machine changes
	# (GEARMULATOR_MD_FIRMWARE_BIN: exit 77 without it)
	add_executable(edDrumsEngineTest edDrumsEngineTest.cpp)
	target_link_libraries(edDrumsEngineTest PRIVATE edDrums mdEngine mdProtocol)
	target_include_directories(edDrumsEngineTest PRIVATE ../md/mdDrums ../md/mdEngine/engine)
	set_property(TARGET edDrumsEngineTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsEngineTest COMMAND edDrumsEngineTest)
	set_tests_properties(edDrumsEngineTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The engine at 44.1, 48, 88.2, 96 and 192 kHz: 44.1 unchanged, Q15, pitch, HitDelay and its jitter, the cost
	# (GEARMULATOR_MD_FIRMWARE_BIN: exit 77 without it)
	add_executable(edDrumsRateTest edDrumsRateTest.cpp)
	target_link_libraries(edDrumsRateTest PRIVATE edDrums)
	set_property(TARGET edDrumsRateTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsRateTest COMMAND edDrumsRateTest)
	set_tests_properties(edDrumsRateTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 600)

	# A Track's chain on its own: Q5, Q6, Q7, Q9, Q12, the skeleton's order; Q3 against the exact port (SYNTAKT_SECTION7,
	# SYNTAKT_SAMPLES: exit 77 without them)
	add_executable(edDrumsChainTest edDrumsChainTest.cpp)
	target_link_libraries(edDrumsChainTest PRIVATE edDrums stEngine)
	set_property(TARGET edDrumsChainTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsChainTest COMMAND edDrumsChainTest)
	set_tests_properties(edDrumsChainTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 120)

	# ANALOG ≈: the behaviours its model is to give, its 16 lanes against 1, 44.1 against 48 kHz, its cost
	add_executable(edDrumsAnalogDriveTest edDrumsAnalogDriveTest.cpp)
	target_link_libraries(edDrumsAnalogDriveTest PRIVATE edDrums)
	set_property(TARGET edDrumsAnalogDriveTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsAnalogDriveTest COMMAND edDrumsAnalogDriveTest)
	set_tests_properties(edDrumsAnalogDriveTest PROPERTIES TIMEOUT 120)

	# The Cycles dist drive against the Model:Cycles' VOL+DIST stage run in its OS (CYCLES_DIST_VECTORS: exit 77 without
	# them), its 16 lanes against 1, 44.1 against 48 kHz
	add_executable(edDrumsCyclesDistTest edDrumsCyclesDistTest.cpp)
	target_link_libraries(edDrumsCyclesDistTest PRIVATE edDrums)
	set_property(TARGET edDrumsCyclesDistTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsCyclesDistTest COMMAND edDrumsCyclesDistTest)
	set_tests_properties(edDrumsCyclesDistTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 120)

	# The Digitakt II's BR, SRR and base-width against the stages run in its OS (DT2_VECTORS, vectors-dt2: exit 77
	# without them), 16 lanes against 1, 44.1 against 48 kHz, their cost
	add_executable(edDrumsDt2StagesTest edDrumsDt2StagesTest.cpp)
	target_link_libraries(edDrumsDt2StagesTest PRIVATE edDrums)
	set_property(TARGET edDrumsDt2StagesTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsDt2StagesTest COMMAND edDrumsDt2StagesTest)
	set_tests_properties(edDrumsDt2StagesTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 120)

	# The Digitakt II's six track filters against the filters run in its OS (DT2_VECTORS, vectors-dt2: exit 77 without
	# them), 16 lanes against 1, 44.1 against 48 kHz, their cost
	add_executable(edDrumsDt2FiltersTest edDrumsDt2FiltersTest.cpp)
	target_link_libraries(edDrumsDt2FiltersTest PRIVATE edDrums)
	set_property(TARGET edDrumsDt2FiltersTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsDt2FiltersTest COMMAND edDrumsDt2FiltersTest)
	set_tests_properties(edDrumsDt2FiltersTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The Digitakt II's send chorus against the chorus run in its OS (DT2_VECTORS, vectors-dt2\sends: exit 77 without
	# them), 44.1 against 48 kHz, its glides and cost
	add_executable(edDrumsDt2ChorusTest edDrumsDt2ChorusTest.cpp)
	target_link_libraries(edDrumsDt2ChorusTest PRIVATE edDrums)
	set_property(TARGET edDrumsDt2ChorusTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsDt2ChorusTest COMMAND edDrumsDt2ChorusTest)
	set_tests_properties(edDrumsDt2ChorusTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The Digitakt II's send reverb against the model its formulas come from and the reverb on the DT2's own tables
	# (DT2_VECTORS, vectors-dt2\sends\dense: exit 77 without them), 44.1 against 48 kHz, its cost
	add_executable(edDrumsDt2ReverbTest edDrumsDt2ReverbTest.cpp)
	target_link_libraries(edDrumsDt2ReverbTest PRIVATE edDrums)
	set_property(TARGET edDrumsDt2ReverbTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsDt2ReverbTest COMMAND edDrumsDt2ReverbTest)
	set_tests_properties(edDrumsDt2ReverbTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 600)

	# The Sampler's DT2 player in ONESHOT against the Digitakt II's voice run in its OS (DT2_VECTORS, vectors-dt2: exit 77
	# without them), its 16 lanes against 1, 44.1 against 48 kHz, its cost
	add_executable(edDrumsDt2PlayerTest edDrumsDt2PlayerTest.cpp)
	target_link_libraries(edDrumsDt2PlayerTest PRIVATE edDrums)
	set_property(TARGET edDrumsDt2PlayerTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsDt2PlayerTest COMMAND edDrumsDt2PlayerTest)
	set_tests_properties(edDrumsDt2PlayerTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The sample layer: off silent, its Hit at HitDelay on both paths, its retrig, BR, envelope, 44.1 against 48 kHz,
	# its cost; neither flash image nor vectors
	add_executable(edDrumsLayerTest edDrumsLayerTest.cpp)
	target_link_libraries(edDrumsLayerTest PRIVATE edDrums)
	set_property(TARGET edDrumsLayerTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsLayerTest COMMAND edDrumsLayerTest)
	set_tests_properties(edDrumsLayerTest PROPERTIES TIMEOUT 120)

	# A Rytm sound's dump read and made a layer, against the Rytm's sample layer run in its OS (RYTM_LAYER_VECTORS,
	# vectors-rytm-layer: exit 77 without them)
	add_executable(edDrumsRytmSoundTest edDrumsRytmSoundTest.cpp)
	target_link_libraries(edDrumsRytmSoundTest PRIVATE edDrums)
	set_property(TARGET edDrumsRytmSoundTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsRytmSoundTest COMMAND edDrumsRytmSoundTest)
	set_tests_properties(edDrumsRytmSoundTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 120)

	# A Lock of the Sampler's sample on each grain, the host's samples sample for sample, nothing allocated, the cost of
	# 16 locked Hits in a block; neither flash image nor vectors
	add_executable(edDrumsSampleLockTest edDrumsSampleLockTest.cpp)
	target_link_libraries(edDrumsSampleLockTest PRIVATE edDrums)
	target_include_directories(edDrumsSampleLockTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsSampleLockTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsSampleLockTest COMMAND edDrumsSampleLockTest)
	set_tests_properties(edDrumsSampleLockTest PROPERTIES TIMEOUT 120)

	# The hand-offs between the message thread and the audio thread (ticket 30 of the v1 map), each under stress on two
	# threads; header-only
	add_executable(edDrumsHandoffTest edDrumsHandoffTest.cpp)
	set_property(TARGET edDrumsHandoffTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsHandoffTest COMMAND edDrumsHandoffTest)
	set_tests_properties(edDrumsHandoffTest PROPERTIES TIMEOUT 60)

	# The Hit preview (ticket 37 of the v2 map): the engine's Hit, the latest request alone, its cost; no flash image
	add_executable(edDrumsHitPreviewTest edDrumsHitPreviewTest.cpp)
	target_link_libraries(edDrumsHitPreviewTest PRIVATE edDrums)
	set_property(TARGET edDrumsHitPreviewTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsHitPreviewTest COMMAND edDrumsHitPreviewTest)
	set_tests_properties(edDrumsHitPreviewTest PROPERTIES TIMEOUT 120)

	# Two LFOs a Track on the transport, aimed at any Track; their laws against syntakt::main's and mdDrums::Lfo
	# (GEARMULATOR_MD_FIRMWARE_BIN: exit 77 without it)
	add_executable(edDrumsLfoTest edDrumsLfoTest.cpp ../md/mdDrums/mdDrumsLfo.cpp)
	target_link_libraries(edDrumsLfoTest PRIVATE edDrums stEngine)
	target_include_directories(edDrumsLfoTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsLfoTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsLfoTest COMMAND edDrumsLfoTest)
	set_tests_properties(edDrumsLfoTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# OPEN DRUM against the original engine's renders, through the engine too, and its cost (OPENDRUM_REFERENCES: exit 77
	# without them)
	add_executable(edDrumsOpenDrumTest edDrumsOpenDrumTest.cpp)
	target_link_libraries(edDrumsOpenDrumTest PRIVATE edDrums opendrum)
	target_include_directories(edDrumsOpenDrumTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsOpenDrumTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsOpenDrumTest COMMAND edDrumsOpenDrumTest)
	set_tests_properties(edDrumsOpenDrumTest PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

	# SOPHIE through the engine against the voice alone, its factory sounds, BODY, its start, stop and cost
	add_executable(edDrumsSophieTest edDrumsSophieTest.cpp)
	target_link_libraries(edDrumsSophieTest PRIVATE edDrums sophie)
	target_include_directories(edDrumsSophieTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsSophieTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsSophieTest COMMAND edDrumsSophieTest)
	set_tests_properties(edDrumsSophieTest PROPERTIES TIMEOUT 300)

	# The analog voices' control against the original routines' vectors, and its fitted tables against the original's
	# words (ANALOG_VECTORS, SYNTAKT_SECTION3: exit 77 without them)
	add_executable(edDrumsAnalogControlTest edDrumsAnalogControlTest.cpp)
	target_link_libraries(edDrumsAnalogControlTest PRIVATE edDrums)
	set_property(TARGET edDrumsAnalogControlTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsAnalogControlTest COMMAND edDrumsAnalogControlTest)
	set_tests_properties(edDrumsAnalogControlTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The Rytm's own analog voices' control against the original routines' vectors, and its tables against the original's
	# words (RYTM_VECTORS, RYTM_SECTION3: exit 77 without them)
	add_executable(edDrumsRytmControlTest edDrumsRytmControlTest.cpp)
	target_link_libraries(edDrumsRytmControlTest PRIVATE edDrums)
	set_property(TARGET edDrumsRytmControlTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsRytmControlTest COMMAND edDrumsRytmControlTest)
	set_tests_properties(edDrumsRytmControlTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)

	# The analog family through the engine: Hits sample for sample against the voice alone, HitDelay, jitter 0, let go
	# once quiet, no allocation, the dearest kit's cost
	add_executable(edDrumsAnalogTest edDrumsAnalogTest.cpp)
	target_link_libraries(edDrumsAnalogTest PRIVATE edDrums)
	target_include_directories(edDrumsAnalogTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsAnalogTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsAnalogTest COMMAND edDrumsAnalogTest)
	set_tests_properties(edDrumsAnalogTest PROPERTIES TIMEOUT 600)

	# The Syntakt family's fresh amp against its machines' own decay to -40 dB
	add_executable(edDrumsAmpTest edDrumsAmpTest.cpp)
	target_link_libraries(edDrumsAmpTest PRIVATE edDrums)
	set_property(TARGET edDrumsAmpTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsAmpTest COMMAND edDrumsAmpTest)
	set_tests_properties(edDrumsAmpTest PROPERTIES TIMEOUT 300)

	# The vintage PCM character: the DAC's codes, the low-pass, the VINTAGE grain's hold and pitch, the DAC drive, old
	# Samplers, allocations and cost
	add_executable(edDrumsVintageTest edDrumsVintageTest.cpp)
	target_link_libraries(edDrumsVintageTest PRIVATE edDrums)
	target_include_directories(edDrumsVintageTest PRIVATE ../md/mdDrums)
	set_property(TARGET edDrumsVintageTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsVintageTest COMMAND edDrumsVintageTest)
	set_tests_properties(edDrumsVintageTest PROPERTIES TIMEOUT 300)

	# The internal sequencer's core: steps at their sample whatever the block size, conditions, locks, jumps (ticket 17)
	add_executable(edDrumsSequencerTest edDrumsSequencerTest.cpp)
	target_link_libraries(edDrumsSequencerTest PRIVATE edDrums)
	set_property(TARGET edDrumsSequencerTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsSequencerTest COMMAND edDrumsSequencerTest)
	set_tests_properties(edDrumsSequencerTest PROPERTIES TIMEOUT 120)

	# What 16 Tracks of both families cost at their worst, by hand, not a test: edDrumsCost [RUNS] [SECONDS]
	add_executable(edDrumsCost edDrumsCost.cpp)
	target_link_libraries(edDrumsCost PRIVATE edDrums)
	set_property(TARGET edDrumsCost PROPERTY FOLDER "Elektron/test")

	# What the chain, the sample layer and the master cost alone, and a hash of their samples, by hand, not a test:
	# edDrumsStageCost [RUNS] [SECONDS] [STAGE]
	add_executable(edDrumsStageCost edDrumsStageCost.cpp)
	target_link_libraries(edDrumsStageCost PRIVATE edDrums)
	set_property(TARGET edDrumsStageCost PROPERTY FOLDER "Elektron/test")

	# The worst kit's cost at the gate (spec v2, section 3): red over 15 % of a core
	add_executable(edDrumsWorstKitCost edDrumsWorstKitCost.cpp)
	target_link_libraries(edDrumsWorstKitCost PRIVATE edDrums)
	set_property(TARGET edDrumsWorstKitCost PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsWorstKitCost COMMAND edDrumsWorstKitCost)
	set_tests_properties(edDrumsWorstKitCost PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 600)

	# The machines made here against the flash image's, for listening, by hand, not a test
	add_executable(edDrumsHouseListen edDrumsHouseListen.cpp)
	target_link_libraries(edDrumsHouseListen PRIVATE edDrums)
	set_property(TARGET edDrumsHouseListen PROPERTY FOLDER "Elektron/test")

	# A beat through our chorus, phaser and flanger, for listening, by hand, not a test
	add_executable(edDrumsSendListen edDrumsSendListen.cpp)
	target_link_libraries(edDrumsSendListen PRIVATE edDrums)
	set_property(TARGET edDrumsSendListen PROPERTY FOLDER "Elektron/test")

	# Ticket 40 of the v2 map: the note TUNE shows on a Machinedrum machine, from its voice's code, against its Hit
	# measured
	add_executable(edDrumsTunePitchTest edDrumsTunePitchTest.cpp)
	target_link_libraries(edDrumsTunePitchTest PRIVATE edDrums mdProtocol)
	set_property(TARGET edDrumsTunePitchTest PROPERTY FOLDER "Elektron/test")
	add_test(NAME edDrumsTunePitchTest COMMAND edDrumsTunePitchTest)
	set_tests_properties(edDrumsTunePitchTest PROPERTIES LABELS "FirmwareTest" SKIP_RETURN_CODE 77 TIMEOUT 300)
endif()
