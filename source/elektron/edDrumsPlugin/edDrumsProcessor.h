#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "edDrumsEngine.h"
#include "edDrumsHandoff.h"
#include "edDrumsHitPreview.h"
#include "edDrumsKits.h"
#include "edDrumsLockerImport.h"
#include "edDrumsLocks.h"
#include "edDrumsParameters.h"
#include "edDrumsPushCompanion.h"
#include "edDrumsPushLink.h"
#include "edDrumsSampleLibrary.h"
#include "edDrumsSequencer.h"
#include "edDrumsTrackSounds.h"

// The instrument: the engine (elektron::drums::Engine) as a plain JUCE AudioProcessor, VST3. Notes 36-51 on any channel
// hit Tracks 1-16 with their velocity, their note-off ends a held voice (notes 124-127 are the Push companion's hello,
// edDrumsPushLink.h); outputs Main and Out 01-15, stereo. It runs at
// 44.1, 48, 88.2, 96 and 192 kHz (ticket 16: each family at its own rate, edDrumsRate.h), reporting the engine's
// hitDelay as its latency; at any other it plays silence, reporting none. As the instrument loads it reads the factory bank's words the LOCKER keeps in the data folder
// (edDrumsLockerImport.h), else its flash image, from the variable GEARMULATOR_MD_FIRMWARE_BIN or the data folder's roms.
//
// The parameters of a Track, the IDs t01_*, the names "T01 ...": Machine and Chokes, which a host does not automate,
// Machine 1-8, Note, Level, Pan, Output; then Tempo; then, appended by ticket 18 (edDrumsParameters.h), each Track's
// chain, LFOs, sends and accent, the shared effects, the master and the oversampling; then Pattern; then, appended by
// ticket 26, each Track's Machine 9-24, which a machine of 8 does not use; then the effects' sync; then the 64 relays
// for Push (parameters::relaySpecs), which neither a Kit nor the state holds. Every ID is frozen in
// edDrumsParameterIds.txt. The audio thread gives the engine only what changed since it last did.
//
// The Sampler (ticket 20) is the Machine list's choice where ROM-33 stood: ROM-33 to -48 left the list, its last 16,
// and an older state on one of them loads the Sampler. OPEN DRUM's four machines follow it (ticket 26). Since state
// version 4 and Kit version 2 the list holds none of the Machinedrum's INP, CTR, MID and RAM machines: an older state's
// or Kit's choice is read in the list it was written with, a machine no longer offered loading as Off. Since state
// version 5 and Kit version 3 nor does it hold ROM-01 to -32 (ticket 27): an older Track on ROM-n plays the Sampler on
// factory slot n, a reference to the user's flash image that the state keeps without its audio. A Track's sample
// is loaded on the message thread (loadSample), kept in the state, and reaches the audio thread through a mailbox per
// Track.
//
// The internal sequencer (ticket 17, edDrumsSequencer.h) runs every block from the host's transport, its Hits and
// Locks at their samples beside the host's notes. A Lock's parameter is a host parameter's index in getParameters(),
// which is the frozen ID order (the line of edDrumsParameterIds.txt, from 0), and its value the parameter's plain value,
// as the host shows it. A Lock on a parameter of its own Track: Machine 1-8 lock the Hit (Engine::lock); Note, Level,
// Pan, the chain, the LFOs, the sends and the accent take the value from the Lock's step until the Track's next Hit or
// Lock, host note or step, which give the host's value back first; a Lock without a trig does the same with Machine
// 1-8. A Lock on any other parameter does nothing. Parameter "pattern" (1-128) and a program change (0-127) ask for a
// pattern, which starts at the end of the one playing. The patterns are edited on the message thread
// (editSequencer), and the audio thread takes the copy published at its next block.
namespace elektron::drums
{
	class Processor final : public juce::AudioProcessor, juce::Timer, Locks::Sink
	{
	public:
		Processor();
		~Processor() override;

		void prepareToPlay(double _sampleRate, int _maxBlock) override;
		void releaseResources() override {}
		bool isBusesLayoutSupported(const BusesLayout& _layout) const override;
		void processBlock(juce::AudioBuffer<float>& _buffer, juce::MidiBuffer& _midi) override;
		using AudioProcessor::processBlock;

		juce::AudioProcessorEditor* createEditor() override;
		bool hasEditor() const override { return true; }

		const juce::String getName() const override { return ED_DRUMS_NAME; }
		bool acceptsMidi() const override { return true; }
		bool producesMidi() const override { return false; }
		double getTailLengthSeconds() const override { return 2.0; }

		int getNumPrograms() override { return 1; }
		int getCurrentProgram() override { return 0; }
		void setCurrentProgram(int) override {}
		const juce::String getProgramName(int) override { return {}; }
		void changeProgramName(int, const juce::String&) override {}

		// The state: its XML (version StateVersion), compressed since 2026-11-12 behind a header of its own (magic,
		// format, the XML's size); a state of before, the XML as copyXmlToBinary wrote it, still loads. readState gives
		// the XML of either, nullptr for neither
		void getStateInformation(juce::MemoryBlock& _data) override;
		void setStateInformation(const void* _data, int _size) override;
		static std::unique_ptr<juce::XmlElement> readState(const void* _data, int _size);

		// Each Track's colour, 0 (ivory) to TrackColours - 1, which the editor lights its key with and names its number in.
		// Message thread. Kept in the set's state, not in a Kit
		static constexpr int TrackColours = 10;
		// The editor's width as the user last sized it, kept in the state (0: none yet, the editor's default)
		int editorWidth() const { return m_editorWidth; }
		void setEditorWidth(const int _width) { m_editorWidth = _width; }
		int trackColour(const int _track) const { return m_colours[static_cast<size_t>(_track)]; }
		void setTrackColour(int _track, int _colour);

		// The Track the editor shows, 0-15, which the relays for Push aim at (parameters::relaySpecs) and which their
		// Track relay sets. Any thread. Not kept in the state
		int shownTrack() const { return m_shownTrack.load(std::memory_order_acquire); }
		void setShownTrack(const int _track) { m_shownTrack.store(juce::jlimit(0, Tracks - 1, _track), std::memory_order_release); }
		// The timer's, which a test calls: the Track shown's values to the relays, silently with _reread
		void syncRelays(bool _reread);

		static juce::File dataFolder();
		// The data folder before the name Lockstep (ticket 27), beside dataFolder()
		static juce::File legacyDataFolder();
		// Message thread. Copies each file of _from that _to lacks, at its place, then writes _to's MigratedMark, after
		// which it copies nothing more: a file the user deletes later is not brought back. _from is left as it is. False
		// when a file could not be copied; the mark lists those, and the next load tries them alone.
		static bool migrateData(const juce::File& _from, const juce::File& _to);
		static constexpr const char* MigratedMark = "Migrated.txt";

		// The machines a Track's parameter chooses from, and what each has of its data (dataOf)
		const std::vector<Machine>& machines() const { return m_machines; }
		MachineData machineData(const size_t _choice) const { return dataOf(*m_library, m_machines[_choice]); }

		// The audio thread's, after prepareToPlay, for a test between blocks
		Engine* engine() { return m_engine.get(); }

		// Where an editor finds the parameters: by ID, nullptr for none; a Track's by box, or all of them; the shared
		// ones by section. Built by the constructor, read-only after
		enum class Section { Machine, Drive, Band, Filter, Amp, Lfo1, Lfo2, Sends, Effects, Master, Global, Relays };
		static constexpr int TrackSections = static_cast<int>(Section::Effects);
		juce::RangedAudioParameter* parameter(const juce::String& _id) const;
		// _track for a Track's section, ignored for a shared one
		const juce::StringArray& ids(Section _section, int _track = 0) const;
		const juce::StringArray& trackIds(const int _track) const { return m_trackIds[static_cast<size_t>(_track)]; }

		// What a host parameter is to a Lock of the sequencer's (edDrumsLocks.h)
		using LockKind = drums::LockKind;
		using LockTarget = drums::LockTarget;
		// The parameter of index _index's, one of getParameters()
		const LockTarget& lockTarget(const int _index) const { return m_locks.target(_index); }
		// Which parameters take a Lock, and a Seq lane's steps: its targets are set at construction, and never change
		const Locks& locks() const { return m_locks; }

		// The Sampler's index in machines(), OPEN DRUM's four after it, then SOPHIE
		int samplerChoice() const
		{
			return static_cast<int>(m_machines.size()) - 1 - OpenDrumMachines - SophieMachines - SyntaktAnalogMachines
				- RytmAnalogMachines - FmDrumsMachines;
		}
		// The rate _track's chain runs at: the Syntakt's for a Track that took its chain (its family's or FM DRUMS's), the
		// Machinedrum's 44.1 kHz otherwise, whatever the host's
		double chainRate(const int _track) const
		{
			return onLanes(m_chainFamily[static_cast<size_t>(_track)]) ? syntakt::fast::MachineRate : SampleRate;
		}
		int sophieChoice() const
		{
			return static_cast<int>(m_machines.size()) - SophieMachines - SyntaktAnalogMachines - RytmAnalogMachines
				- FmDrumsMachines;
		}
		int analogChoice() const
		{
			return static_cast<int>(m_machines.size()) - SyntaktAnalogMachines - RytmAnalogMachines - FmDrumsMachines;
		}
		int rytmChoice() const { return static_cast<int>(m_machines.size()) - RytmAnalogMachines - FmDrumsMachines; }
		int fmDrumsChoice() const { return static_cast<int>(m_machines.size()) - FmDrumsMachines; }

		// Message thread. One of SOPHIE's 16 factory sounds (sophie::soundValues) on _track's Machine 1-20, each an edit
		// the host is told of, as the editor's own. The sound the Track's Machine 1-20 hold, -1 for none
		void setSophieSound(int _track, int _sound);
		int sophieSound(int _track) const;

		// A Track holds two samples: its machine's, which the Sampler plays, at slot _track, and its sample layer's
		// (ticket 06 of the v2 map) at layerSlot(_track). The sample functions below take either slot as _track
		static constexpr int SampleSlots = 2 * Tracks;
		static constexpr int layerSlot(const int _track) { return Tracks + _track; }
		static constexpr bool isLayerSlot(const int _slot) { return _slot >= Tracks; }
		static constexpr int trackOfSlot(const int _slot) { return _slot % Tracks; }

		// Message thread. A Track's sample from a WAV, AIFF or FLAC file (readSampleFile): false and why in _error when
		// it cannot be read; the Track plays it on the Sampler, or its layer, from the next block. Its name, empty for
		// none
		bool loadSample(int _track, const juce::File& _file, juce::String& _error);
		juce::String sampleName(int _track) const;
		void clearSample(int _track);

		// Message thread. The Track's slices, which the CLEAN grain's MODE SLICE plays (ticket 12 of the v2 map),
		// kept in the state and in Kits with the Track's sound, whatever sample it holds. setSlices sorts the marks,
		// drops those at 0 and the repeated, holds Slices::Max - 1 at most, and reaches the engine from the next block
		const Slices& slices(const int _track) const { return m_played.slices[static_cast<size_t>(_track)]; }
		void setSlices(int _track, const Slices& _slices);

		// Message thread. The Track's layer ends as the Rytm's sample layer does (SampleLayers::setRytmEnd): a Rytm
		// sound imported (ticket 21 of the v2 map). No host parameter: kept in the state, Kits and Track sounds,
		// reaching the engine from the next block
		bool rytmEnd(const int _track) const
		{
			return m_rytmEnds[static_cast<size_t>(_track)].load(std::memory_order_relaxed);
		}
		void setRytmEnd(int _track, bool _on);

		// Message thread. The LOCKER's sources (edDrumsSampleLibrary.h), which the timer follows. A sample of the Locker
		// on a Track by its fingerprint, as loadSample loads its file: one of a source, of FACTORY or IN THIS SET. A
		// Track's sample's fingerprint, which the state and a Kit keep beside its copy: empty for none
		SampleLibrary& sampleLibrary() { return *m_sampleLibrary; }
		bool loadLibrarySample(int _track, const juce::String& _fingerprint, juce::String& _error);

		// Message thread. A Lock of the Sampler's sample (ticket 07 of the v2 map) on _track's step _step of pattern
		// _pattern: the Locker's sample of _fingerprint, which a Hit there plays; _name what the status line calls it
		// should it go missing, which the state keeps; _layer: the sample layer's sample instead (ticket 08). False
		// where _fingerprint names no sample
		bool lockSample(int _pattern, int _track, int _step, const juce::String& _fingerprint,
			const juce::String& _name, bool _layer = false);
		// The name a sample Lock's fingerprint was locked with, as the state keeps it; empty where none is kept
		juce::String lockSampleName(const uint64_t _fingerprint) const
		{
			const auto it = m_lockNames.find(_fingerprint);
			return it != m_lockNames.end() ? it->second : juce::String();
		}
		// Message thread, which the timer calls: the samples the patterns' Locks name and this instance lacks, loaded
		// from another instance of the process that holds them, else from the Locker; the ones the Locker lacks once
		// its scan is known are missingSamples(), by name, and noticed once. A step whose sample is missing plays the
		// Track's own, and its Lock's again once its fingerprint comes back
		void takeLockSamples();
		const juce::StringArray& missingSamples() const { return m_missingSamples; }
		juce::String sampleFingerprint(const int _track) const { return m_played.refs[static_cast<size_t>(_track)]; }
		// The Locker's FACTORY source, the factory bank of the user's flash image or its words (ticket 27): an entry each
		// slot that holds one, no file, folder FactoryFolder, its fingerprint "factory:<slot>", named and typed as the
		// user chose (SampleLibrary::dress), which loadLibrarySample loads and a state or Kit keeps as a reference, never
		// the audio. Empty without the image, or once removed
		const std::vector<SampleLibrary::Entry>& factorySamples();
		bool auditionFactorySample(int _slot, juce::String& _error);
		// FACTORY taken out of the Locker: its words file erased, its samples gone from the list; the machines whose
		// waves it gave play the house's from the next load. False where the bank is read from an image the Locker does
		// not hold (the data folder's roms, the variable)
		bool removeFactory();
		int64_t factoryBytes() const;

		// Message thread. IN THIS SET: the samples the Tracks hold that no source of the Locker has by fingerprint (a set
		// or Kit made elsewhere), once the Locker's scan is known, one entry each, folder SetFolder, no file. Kept in the
		// Locker: the sample written as a WAV into the IMPORTED source "From sets", the Tracks that hold it then holding
		// that file's fingerprint
		const std::vector<SampleLibrary::Entry>& setSamples();
		bool auditionSetSample(const juce::String& _fingerprint, juce::String& _error);
		bool keepInLocker(const juce::String& _fingerprint, juce::String& _error);

		// Message thread. ADD FOLDER (_copy false: linked) or IMPORT PACK (copied into the Locker's Imported) of _folder,
		// walked by LockerImport: false while a walk runs. The timer takes its report, gives the Locker the folder, or
		// its copy, when it holds samples the Locker lacks, and counts the reports taken, for the editor's toast. A flash
		// image found plays from the instrument's next load. A Kit found in a SysEx file goes into the first empty Slot of
		// the Bank (machineFiles::kitOf), the report saying which (kitSlots) and, a line each, what it did not take
		// (notTaken), which the log also writes. libraryFromWords: the engine plays the words the Locker keeps
		bool addToLocker(const juce::File& _folder, bool _copy);
		// The timer's, which a test calls: a walk ended, its report taken
		bool takeLockerImport();
		bool importing() const { return m_import->running(); }
		const LockerImport::Report& lastImport() const { return m_lastImport; }
		uint32_t imports() const { return m_imports; }
		bool libraryFromWords() const { return m_libraryFromWords; }

		// Message thread. The audition: _file read as the Sampler reads it, played once on Main as it is, through no
		// Track, from the next block; false and why when it cannot be read. What it played last, nullptr for none
		bool auditionSample(const juce::File& _file, juce::String& _error);
		const Sample* auditioned() const { return m_auditioned.get(); }
		// Where the audition stands, 0 to 1, -1 when none plays; one stopped from the next block
		float auditionProgress() const { return m_auditionProgress.load(std::memory_order_relaxed); }
		void stopAudition();
		// The sample a Track (or its layer, at layerSlot) holds, nullptr for none
		const Sample* trackSample(const int _slot) const { return m_played.samples[static_cast<size_t>(_slot)].get(); }

		// Message thread. What the user should hear of once, for the editor to show: a Library sample of an old ROM-n
		// Track, replaced by the factory slot it played (takeRoms), which the log names by fingerprint. Taken, they are gone
		juce::StringArray takeNotices();

		// Message thread. _edit changes the message thread's copy, which the audio thread takes whole at its next block
		void editSequencer(const std::function<void(Sequencer&)>& _edit);
		const Sequencer& sequencer() const { return *m_edited; }

		// LIVE (spec 7), not kept in the state. While it is on and the transport plays, a host's note of a Track becomes a
		// trig of the pattern playing, at the step nearest with the micro-timing that puts it where it was played
		// (Sequencer::nearestStep), and a Track's parameter moved becomes a Lock of the step playing: in a gesture on the
		// message thread (the editor), or by the host on the audio thread (a controller, a relay for Push, and the host's
		// automation too, which VST3 does not tell apart). A change on the message thread without a gesture records
		// nothing. The timer writes them into the patterns (takeLive, which a test calls)
		void setLive(const bool _on) { m_live.store(_on); }
		bool live() const { return m_live.load(); }
		void takeLive();
		// The Push companion (ticket 22 of the v2 map, edDrumsPushLink.h), which the timer serves and a test calls: a
		// hello the audio thread heard opens the link if none is open, and answers; the companion's writes go into the
		// patterns, its pattern asked for into Pattern as an edit, its LIVE into setLive (ticket 25); the view it shows
		// (the pattern playing, the Track shown), the step playing, the patterns and LIVE go to it as they change.
		// companionLinkPort() is Lockstep's port, 0 before a hello
		void serviceCompanion();
		int companionLinkPort() const { return m_pushLink ? m_pushLink->port() : 0; }
		// The chain asked for (Sequencer::requestChain), from the next block
		void requestChain() { m_chainAsked.store(true); }
		// The chain ended at the end of the pattern playing, which plays on (the pattern playing asked for)
		void endChain() { m_chainEnd.store(true); }
		// Pattern _index asked for from the next block even where parameter "pattern" already names it (a chain or
		// endChain asked for something else since): the editor sets the parameter as well, for the host
		void askPattern(const int _index) { m_patternAskedNow.store(_index); }
		// Any thread: the chain's entry playing, -1 for none, and its pass; fill playing, held or the chain entry's
		int chainSlot() const { return m_chainSlot.load(std::memory_order_relaxed); }
		// Any thread: the tempo the last block played at, the host's while "tempo_host" is on and its playhead gives
		// one, else "tempo"; 0 before the first block
		double playedTempo() const { return m_playedTempo.load(std::memory_order_relaxed); }
		// The step playing counted from the pattern's start, past the Track's length, -1 stopped (Sequencer::stepSinceStart)
		int playingRowStep(const int _track) const { return m_playingRowStep[static_cast<size_t>(_track)].load(std::memory_order_relaxed); }
		int chainPass() const { return m_chainPass.load(std::memory_order_relaxed); }
		bool fillPlaying() const { return m_fillPlaying.load(std::memory_order_relaxed); }
		// One pass of a pattern as a Standard MIDI File (Sequencer::patternMidi), with the sequencer's seed
		bool exportPatternMidi(int _pattern, const juce::File& _file) const;
		// The same written for a drag to the host, as _name.mid in the instrument's own temporary folder (MidiDragFolder
		// under the system's), which a drag hands over and the next one may replace: the file, File() when not written
		juce::File patternMidiForDrag(int _pattern, const juce::String& _name) const;
		static constexpr const char* MidiDragFolder = "Lockstep MIDI";

		// Message thread. The Kits' Bank (edDrumsKits.h): a Kit is every parameter but the Global ones (Tempo,
		// Oversampling, Pattern) and the Tracks' samples, nothing of the sequencer. Loaded, its values change as a
		// state's do, re-read by the host, none told as an edit, and a parameter it lacks takes its default. Saved, the
		// sound goes into a Slot under the Slot's name, "Kit NN" for an empty one. The Kit played is the Slot last
		// loaded or saved, -1 for none, which the state keeps; kitDiffers says whether the sound is no longer what that
		// Slot holds, which another instance may have rewritten. followKits reads again the Slots whose file changed,
		// which the timer does twice a second and each call here does first
		static constexpr int KitSlots = KitBank::Slots;
		const KitBank::Slot& kitSlot(const int _slot) const { return m_kits->slot(_slot); }
		// The machine Slot _slot's Kit puts on Track _track, as loading it would (machineIn): its index in machines(),
		// -1 for an empty Slot
		int kitMachine(int _slot, int _track) const;
		void followKits();
		bool loadKit(int _slot);
		bool saveKit(int _slot);
		bool renameKit(int _slot, const juce::String& _name);
		bool clearKit(int _slot);
		int currentKit() const { return m_kitSlot; }
		bool kitDiffers() const;
		// A Slot's Kit to a file the user chose, as the Slot's file is; a Kit file into a Slot, under its own name
		bool exportKit(int _slot, const juce::File& _file);
		bool importKit(int _slot, const juce::File& _file);

		// Message thread. A pattern's Kit at its start (Pattern::kit), -1 to keep the Kit playing. The Kits patterns
		// load are read from the Bank ahead, here, as a state loads and as the Slots' files change (prepareKits), so that
		// the audio thread loads one where its pattern starts, at that sample, without a file or an allocation; the
		// message thread then takes it as the Kit played
		void setPatternKit(int _pattern, int _slot);
		int patternKit(const int _pattern) const { return m_edited->pattern(_pattern).kit; }
		// A pattern to a file and back, its Locks and its Kit at its start included
		bool exportPattern(int _pattern, const juce::File& _file) const;
		bool importPattern(int _pattern, const juce::File& _file);

		// Message thread. The Track sounds' Library (edDrumsTrackSounds.h), which the timer follows. Saved from any
		// Track, loaded on any, as a Kit loads: re-read by the host, none told as an edit. The audition renders the
		// sound's Hit on an engine of its own and plays it as a sample's audition plays
		TrackSounds& trackSounds() { return *m_trackSounds; }
		juce::File saveTrackSound(int _track, const juce::String& _name);
		bool loadTrackSound(int _track, const juce::File& _file);
		bool auditionTrackSound(const juce::File& _file);
		// The name of the machine _sound plays, as the list names it now: not the name it was saved with (ticket 27)
		juce::String trackSoundMachine(const TrackSounds::Entry& _sound) const;

		// Message thread (ticket 37 of .scratch/elektron-drums-v2). The Hit of _track's sound rendered apart, for the Sound
		// page's VOICE picture: asked again when the sound changes, at most every PreviewGap ms; without Locks, accent,
		// sends or LFOs, at velocity 100. The last picture rendered, or nullptr; whether a later one is on its way; its Hit
		// played on Main as a sample's audition plays
		static constexpr juce::uint32 PreviewGap = 50;
		void previewTrack(int _track);
		std::shared_ptr<const HitPreview::Picture> trackPreview() const;
		bool previewPending() const;
		bool auditionPreview();
		// Message thread (ticket 08 of .scratch/lockstep-redesign). Each machine's Hit rendered apart for Browse: at
		// its defaults on a neutral chain (no LFO, no send), velocity 127, one machine at a time on an engine of its
		// own, those of _wanted in its order, each once. A machine's sound once rendered (empty where it is silent or
		// could not be rendered), nullptr before; played as a sample's audition
		void previewMachines(const std::vector<int>& _wanted);
		const Sample* machinePreview(int _machine) const;
		bool auditionMachine(int _machine);

		// Any thread: what the audio thread last played. The step under the transport, -1 stopped; the pattern playing,
		// 0-127; the Tracks whose voice sounds, a bit each; an output bus's peak, both channels, falling 20 dB/s
		int playingStep(const int _track) const { return m_playingStep[static_cast<size_t>(_track)].load(std::memory_order_relaxed); }
		int currentPattern() const { return m_currentPattern.load(std::memory_order_relaxed); }
		// The pattern asked for that has not started yet, -1 for none
		int askedPattern() const { return m_askedPattern.load(std::memory_order_relaxed); }
		uint32_t liveTracks() const { return m_liveTracks.load(std::memory_order_relaxed); }
		// The share of the audio callback's time that processBlock takes, 1 a whole block, smoothed over about 0.3 s
		float cpuLoad() const { return m_cpu.load(std::memory_order_relaxed); }
		// Whether every parameter the audio thread gives the engine tells it when it changes, so that a block reads
		// only those (a test's)
		bool syncsChangesOnly() const { return m_allMarked; }
		float outputPeak(const int _bus) const { return m_outputPeak[static_cast<size_t>(_bus)].load(std::memory_order_relaxed); }
		// A send's return's peak, as outputPeak; the master's gain reduction in dB, 0 or under, 0 while it is off
		float returnPeak(const int _send) const { return m_returnPeak[static_cast<size_t>(_send)].load(std::memory_order_relaxed); }
		// A Track's own peak, after its level and before its pan, as outputPeak
		float trackPeak(const int _track) const
		{
			return m_trackPeak[static_cast<size_t>(_track)].load(std::memory_order_relaxed);
		}
		float masterReduction() const { return m_reduction.load(std::memory_order_relaxed); }

	private:
		// A parameter and the value the engine last got from it, normalised: due, it gets it at the next block
		struct Watched
		{
			juce::RangedAudioParameter* parameter = nullptr;
			float applied = 0;
			bool due = true;

			bool changed()
			{
				const float v = parameter->getValue();
				if(!due && v == applied)
					return false;
				due = false;
				applied = v;
				return true;
			}
			float value() const { return parameter->convertFrom0to1(applied); }
			int integer() const { return juce::roundToInt(value()); }
		};

		struct TrackParameters
		{
			juce::AudioParameterChoice* machine = nullptr;
			std::array<juce::AudioParameterInt*, MachineParameters> values{};	// Machine 1-24
			juce::AudioParameterInt* note = nullptr;
			juce::AudioParameterInt* level = nullptr;
			juce::AudioParameterInt* pan = nullptr;
			juce::AudioParameterInt* output = nullptr;
			juce::AudioParameterInt* chokes = nullptr;

			std::array<Watched, parameters::ChainValues> chain{};
			std::array<std::array<Watched, parameters::LfoValues>, 2> lfo{};
			std::array<Watched, SendCount> sends{};
			Watched accent;
			Watched repeatSync, repeatNote;		// the Sampler's REPEAT GAP in note values
			std::array<Watched, parameters::LayerValues> layer{};	// the sample layer's
		};

		// A sample on its way to the audio thread (a Track's, or the audition)
		struct SampleMail
		{
			Sample sample;
			uint64_t hash = 0;		// sampleHash's
		};

		// What a Kit plays besides its parameters: each slot's sample (a Track's, then its layer's) and its reference
		// (the fingerprint, a factory slot's reference for a factory sample), each Track's slices and whether its layer
		// ends as the Rytm's. The Tracks', the Kit played's and a Kit read ahead's are each one (m_played, m_kit,
		// PreparedKit)
		struct KitSamples
		{
			std::array<std::unique_ptr<Sample>, SampleSlots> samples;
			std::array<juce::String, SampleSlots> refs;
			std::array<Slices, Tracks> slices{};
			std::array<bool, Tracks> rytmEnds{};

			// The same samples, a factory one by its reference alone (without the image it plays nothing), the same
			// slices and ends
			bool same(const KitSamples& _other) const;
			// _other's, its samples copied
			void copy(const KitSamples& _other);
		};
		// What _xml (a state, a Kit, a Track sound as a Kit) holds of them: none where it has none
		KitSamples kitSamplesIn(const juce::XmlElement& _xml) const;

		// A Kit of the Bank read ahead for a pattern's start (setPatternKit): its values normalised by parameter index (a
		// Kit's parameters alone count), its samples and what the message thread takes of it once the audio thread has
		// loaded it. The audio thread reads one only within a block, the message thread frees it after
		struct PreparedKit
		{
			int slot = -1;
			juce::Time written;
			int64_t size = -1;
			std::vector<float> values;
			KitSamples sounds;
			std::array<uint64_t, SampleSlots> sampleHash{};
			std::unique_ptr<juce::XmlElement> xml;
		};

		void publishSlices(int _track);
		// The slices a state or a Kit holds for _track, as writeSound writes them: none where it has none
		static Slices slicesIn(const juce::XmlElement& _xml, int _track);
		static bool rytmEndIn(const juce::XmlElement& _xml, int _track);
		static juce::String slicesText(const Slices& _slices);	// the marks in frames, a space between

		static BusesProperties buses();
		void timerCallback() override;
		void buildLockTargets();
		bool held(const juce::AudioProcessorParameter* _parameter) const
		{
			return m_locks.held(_parameter->getParameterIndex());
		}
		float lockOr(const Watched& _watched) const;
		parameters::ChainArray chainValues(int _track) const;
		parameters::LayerArray layerValues(int _track) const;
		parameters::LfoArray lfoValues(int _track, int _lfo) const;
		void setChainHeld(int _track);
		// The one binding of a Track's sound to an engine: every parameter of the Track sound but its machine, read
		// through _values (the Track played, or a Kit's values; see the .cpp), given to Track _track of _engine.
		// _chainHeld, the chain _engine holds, spares giving the same chain again; null gives it whenever it moved
		struct PlayedValues;
		struct KitValues;
		template<typename Values>
		static void giveTrack(Engine& _engine, int _track, TrackParameters& _p, Values& _values,
			parameters::ChainArray* _chainHeld);
		void applyTarget(int _parameter);
		void releaseLocks(int _track) { m_locks.release(_track, *this); }
		void applyEvent(const Event& _event, int64_t _at);
		// Locks::Sink, on the audio thread
		float host(int _parameter) const override;
		float snap(int _parameter, float _value) const override;
		void apply(const int _parameter) override { applyTarget(_parameter); }
		void hitLock(int _track, int _machine, uint8_t _value) override;
		void hitSample(int _track, uint64_t _sample, bool _layer) override;
		void publishSequencer();
		void publishSample(int _track);
		void pruneSamples();
		bool isKitParameter(const int _index) const { return m_kitParameter[static_cast<size_t>(_index)] != 0; }
		bool isRelay(const int _index) const
		{
			return m_firstRelay >= 0 && _index >= m_firstRelay && _index < m_firstRelay + parameters::RelayCount;
		}
		void takeRelays();
		void tellHostAll();
		void writeSound(juce::XmlElement& _xml, bool _all) const;
		juce::XmlElement* writeSample(juce::XmlElement& _xml, int _track) const;
		std::unique_ptr<Sample> readSample(const juce::XmlElement& _element, juce::String& _ref) const;
		// A state (_state), a Kit or a Track sound as a Kit (_sound, its Track) of any version at the current one:
		// every take* below in order, the one place that knows them (a pattern alone: takePageOrderLocks)
		void takeVersion(juce::XmlElement& _xml, bool _state, int _sound = -1) const;
		void takeRoms(juce::XmlElement& _xml, bool _state) const;
		void notice(const juce::String& _text, const juce::String& _detail) const;
		void takePageOrder(juce::XmlElement& _xml, bool _state, int _sound = -1) const;
		// A state of a version before 7 or a Kit before 5 (_state false) held a Sampler Track's GRAIN in two halves:
		// its value goes to the middle of its grain's third (vintage::GrainValues), so that the set sounds as it did
		void takeGrain(juce::XmlElement& _xml, bool _state, int _sound = -1) const;
		void takeSliceMode(juce::XmlElement& _xml, bool _state, int _sound = -1) const;
		void takePageOrderLocks(juce::XmlElement& _pattern, const std::function<bool(int)>& _syntakt) const;
		Machine machineIn(const juce::XmlElement& _xml, int _track, bool _state) const;
		std::unique_ptr<juce::XmlElement> readKit(int _slot) const;
		std::unique_ptr<juce::XmlElement> soundAsKit(const juce::XmlElement& _sound, int _track) const;
		void sendAudition();
		void markDue(int _track);
		void readSound(const juce::XmlElement& _xml, bool _all);
		void rememberKit(const juce::XmlElement* _kit);
		// A new instance: the factory's Kits in the Bank's first Slots on the first open (_fillBank), its Track sounds
		// in the Library on the first (_fillSounds), its patterns as A01-A16, each playing its Slot at its start, and
		// the first Kit played
		void factoryStart(bool _fillBank, bool _fillSounds);
		// The first open: the factory's 118 samples (each Track sound hit once, FLAC) into the Locker's Imported
		// "LOCKSTEP", a source once adoptImported takes it
		void writeFactorySamples();
		std::vector<float> kitValuesOf(const juce::XmlElement& _kit) const;
		// Whether a state (_all) or a Kit sets parameter _index; what it sets them to, the rules in one place
		bool inSound(int _index, bool _all) const;
		std::vector<float> soundValues(const juce::XmlElement& _xml, bool _all) const;
		void prepareKits(uint64_t _changed);
		void takeKitSwitch();
		void switchKit(const PreparedKit& _kit);
		std::unique_ptr<juce::XmlElement> trackSoundOf(int _track) const;
		void sync(bool _hostIsTruth, int _samples);
		void syncSound(bool _hostIsTruth);
		void syncShared();
		template<typename P> P* add(P* _parameter, Section _section, int _track = -1);
		void watch(Watched& _watched, const parameters::Spec& _spec, const juce::String& _id, const juce::String& _name,
			int _default, Section _section, int _track = -1);
		juce::AudioParameterIntAttributes machineUnits(int _track, int _index) const;

		std::shared_ptr<Library> m_library;
		// The sampled data as the data folder gives it (readLibrary: the Locker's words, else an image found, else the
		// house's, and FMD CHORD's waves), read once for the instances of a process while one holds it and the files
		// it is read from stay as they were (sharedLibrary). _fromWords: whether the Locker's words gave it
		static std::shared_ptr<Library> sharedLibrary(bool& _fromWords);
		static std::shared_ptr<Library> readLibrary(bool& _fromWords);
		std::vector<Machine> m_machines;	// Machine's choices
		std::array<TrackParameters, Tracks> m_tracks{};
		juce::AudioParameterFloat* m_tempo = nullptr;
		juce::AudioParameterBool* m_tempoHost = nullptr;
		std::atomic<double> m_playedTempo{0};
		std::array<float*, 2 * Outputs> m_outputs{};

		// The shared effects, the master and the oversampling, each byte in its setter's order
		std::array<Watched, 2> m_sources{};
		std::array<Watched, SendCount> m_sendOutputs{};
		std::array<Watched, 8> m_echo{}, m_gateBox{};
		std::array<Watched, StDelayBytes> m_syntaktDelay{};
		std::array<Watched, StReverbBytes> m_syntaktReverb{};
		Watched m_syntaktDelaySend, m_syntaktDelayVolume, m_delayFree;
		std::array<Watched, ChorusBytes> m_chorus{};
		std::array<Watched, PhaserBytes> m_phaser{};
		std::array<Watched, MasterBytes> m_master{};
		Watched m_masterOn, m_oversampling;
		Watched m_delaySync, m_delayNote, m_dp4SampleHold, m_chorusType, m_chorusXOver;
		std::array<Watched, parameters::ChorusDt2Bytes> m_chorusDt2;
		std::array<Watched, DenseBytes> m_dense;
		Watched m_masterModel;
		std::array<Watched, 2> m_lfoSync{}, m_lfoNote{};	// the chorus's, the phaser's
		std::vector<Watched*> m_watched;	// all of them, made due for a new engine
		// What syncSound reads again at the next block: a bit per Track, then the shared effects', each set as one of
		// their parameters is set, on any thread (Marked, edDrumsProcessor.cpp). Every one, where a parameter it reads
		// would not set its bit (m_allMarked false: never, but syncSound then reads everything at each block)
		static constexpr uint32_t SharedDirty = 1u << Tracks, AllDirty = (SharedDirty << 1) - 1;
		std::atomic<uint32_t> m_dirty{AllDirty};
		bool m_allMarked = false;
		uint32_t trackDirty(const int _track) const { return _track >= 0 ? 1u << _track : SharedDirty; }

		std::map<juce::String, juce::RangedAudioParameter*> m_byId;
		std::array<std::array<juce::StringArray, TrackSections>, Tracks> m_trackSections;
		std::array<juce::StringArray, 4> m_sharedSections;
		std::array<juce::StringArray, Tracks> m_trackIds;
		std::array<Family, Tracks> m_chainFamily{};	// the family whose chain the parameters took last
		// The audio thread's: the family whose chain the engine loaded last, as Engine's, and the chain it holds
		std::array<Family, Tracks> m_engineFamily{};
		std::array<parameters::ChainArray, Tracks> m_chainHeld{};

		std::unique_ptr<Engine> m_engine;	// the audio thread's after prepareToPlay, none at a rate it does not run at
		std::array<int, Tracks> m_machineSeen{};	// Machine's choice whose defaults the Track's parameters took
		std::atomic<uint32_t> m_stateSerial{0};
		uint32_t m_stateSeen = 0;
		std::atomic<bool> m_reread{false};	// the audio thread changed parameters: the host reads them again
		juce::AudioParameterInt* m_pattern = nullptr;

		// Each Track's sample and slices, the message thread's; their mailboxes to the audio thread, which gives the
		// engine what it takes at its next block (the engine copies them: a mail goes once taken)
		KitSamples m_played;
		std::array<handoff::Mailbox<SampleMail, handoff::Hold::WhileTaking>, SampleSlots> m_sampleBox;
		std::array<handoff::Mailbox<Slices, handoff::Hold::WhileTaking>, Tracks> m_sliceBox;
		// m_played's ends as the audio thread reads them, which it gives the engine each block; a pattern's Kit
		// switched there sets them, then the message thread's copy (takeKitSwitch)
		std::array<std::atomic<bool>, Tracks> m_rytmEnds{};
		// The values the engine's VINTAGE grain reads where they lie (Sample::source): the message thread holds every one it
		// may be given (a mail's, a prepared Kit's, the Tracks') and drops one once nothing else holds it; the audio thread
		// holds those it gave the engine and lets go of one there, which never frees it
		std::vector<std::shared_ptr<const std::vector<int16_t>>> m_heldSources;
		std::array<std::shared_ptr<const std::vector<int16_t>>, SampleSlots> m_engineSources;
		void holdSource(const Sample* _sample);
		void giveSample(int _track, const Sample* _sample);
		// The first sample slot whose sample has _fingerprint, -1 for none
		int slotHolding(const juce::String& _fingerprint) const;
		std::unique_ptr<SampleLibrary> m_sampleLibrary;
		// The samples the patterns' Locks name, by fingerprint (takeLockSamples): each one loaded kept for the
		// instance's life, so that no table the audio thread reads points at a freed one, and each table published kept
		// as long
		using LockTable = std::vector<std::pair<uint64_t, const Sample*>>;	// by fingerprint
		std::map<uint64_t, std::shared_ptr<const Sample>> m_lockSamples;
		std::map<uint64_t, juce::String> m_lockNames;
		std::vector<std::unique_ptr<const LockTable>> m_lockTables;
		std::atomic<const LockTable*> m_lockTable{nullptr};
		bool m_lockSamplesDue = true;			// a pattern changed since takeLockSamples looked
		uint32_t m_lockGeneration = ~0u;		// the Locker's generation it looked at
		juce::StringArray m_missingSamples;
		std::shared_ptr<const Sample> lockerSample(uint64_t _fingerprint) const;
		// FACTORY's entries as the bank holds them, and dressed as the Locker's generation last given; IN THIS SET's, and
		// what they were made of (the Tracks' references and the Locker's generation)
		std::vector<SampleLibrary::Entry> m_factorySamples, m_factoryDressed, m_setSamples;
		uint32_t m_factoryGeneration = ~0u;
		juce::String m_setKey;
		std::unique_ptr<LockerImport> m_import;
		LockerImport::Report m_lastImport;
		uint32_t m_imports = 0;
		bool m_libraryFromWords = false;

		// The audition: the message thread's copy, its mailbox (the audio thread plays the mail in place, which stays
		// until a later one is taken); where it stands, nullptr when it has ended
		std::unique_ptr<Sample> m_auditioned;
		handoff::Mailbox<SampleMail, handoff::Hold::UntilReplaced> m_auditionBox;
		const Sample* m_auditionPlaying = nullptr;
		double m_auditionAt = 0;
		std::atomic<float> m_auditionProgress{-1};

		// The sequencer: the message thread's copy, and three that change hands without a lock: the audio thread plays
		// the triple buffer's reading one, the message thread fills its spare
		std::unique_ptr<Sequencer> m_edited;
		std::unique_ptr<handoff::TripleBuffer<Sequencer>> m_sequencers;
		Events m_events;
		int m_patternAsked = 0;

		// LIVE: the notes the audio thread recorded, for the timer; the Locks the message thread's gestures recorded;
		// the gestures under way by parameter index
		struct LiveNote
		{
			uint8_t pattern, track, step, velocity;
			int8_t timing;
		};
		static constexpr int LiveNotes = 256;
		std::atomic<bool> m_live{false}, m_chainAsked{false}, m_chainEnd{false};
		std::atomic<int> m_patternAskedNow{-1};
		juce::AbstractFifo m_liveFifo{LiveNotes};
		std::array<LiveNote, LiveNotes> m_liveNotes{};
		struct LiveLock
		{
			int pattern, track, step, parameter;
			float value;
		};
		static constexpr int HeldSteps = -1;	// a LiveLock's pattern: for each step the companion holds on its Track
		std::vector<LiveLock> m_liveLocks;
		std::vector<int> m_gestures;
		// The host's moves the audio thread recorded, for the timer. On the heap, as m_relayTargets
		juce::AbstractFifo m_hostLockFifo{LiveNotes};
		std::vector<LiveLock> m_hostLocks = std::vector<LiveLock>(LiveNotes);
		void liveHostChange(int _index, float _value);
		void addLiveLock(const LiveLock& _lock);
		struct LiveListener final : juce::AudioProcessorListener
		{
			Processor& processor;
			explicit LiveListener(Processor& _p) : processor(_p) {}
			void audioProcessorParameterChanged(juce::AudioProcessor*, const int _index, const float _value) override
			{
				processor.liveParameter(_index, _value);
			}
			void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
			void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, const int _index) override
			{
				processor.liveGesture(_index, true);
			}
			void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, const int _index) override
			{
				processor.liveGesture(_index, false);
			}
		};
		LiveListener m_liveListener{*this};
		void liveParameter(int _index, float _value);
		void liveGesture(int _index, bool _begin);
		std::atomic<int> m_chainSlot{-1}, m_chainPass{0};
		std::array<std::atomic<int>, Tracks> m_playingRowStep{};
		std::atomic<bool> m_fillPlaying{false};

		// The Kits: by parameter index, whether a Kit holds it; the Bank; the Slot played and what it held when the Kit
		// played was loaded, saved or rewritten, normalised values by parameter index and samples by Track
		std::vector<uint8_t> m_kitParameter;
		std::unique_ptr<KitBank> m_kits;
		int m_kitSlot = -1;
		std::array<uint8_t, Tracks> m_colours{};
		int m_editorWidth = 0;
		bool m_kitHeld = false;		// m_kitValues and m_kitSamples hold the Slot's Kit: false for an empty Slot
		std::vector<float> m_kitValues;
		KitSamples m_kit;

		// takeNotices's, and every one given, so that a Kit read again does not give its own twice
		mutable juce::StringArray m_notices, m_noticesGiven;
		int m_kitFollow = 0;		// the timer's ticks since it last followed the Bank

		// The Kits read ahead for the patterns' starts: the message thread's, by Slot; the pointers the audio thread
		// reads; the ones replaced, freed once a block has ended since (the audio thread counts its blocks there); the
		// one the audio thread loaded last, which the message thread takes
		std::array<std::unique_ptr<PreparedKit>, KitSlots> m_preparedKits;
		std::array<std::atomic<PreparedKit*>, KitSlots> m_prepared{};
		handoff::Retirement<PreparedKit> m_preparedRetired;
		std::atomic<PreparedKit*> m_kitSwitched{nullptr};
		std::array<uint64_t, SampleSlots> m_engineSampleHash{};	// the audio thread's: the samples it gave the engine

		std::unique_ptr<TrackSounds> m_trackSounds;

		// The relays for Push (relaySpecs' order) and the normalised value the audio thread last took from each: one
		// that differs is the host's turn, which takeRelays gives the Track shown's parameter, silently; syncRelays (the
		// timer's) gives each relay the Track shown's value and leaves one the audio thread has not taken yet. Its
		// targets by Track, nullptr for the Track relay; the first relay's parameter index, -1 before they are made; the
		// Track the relays last held
		struct Relay
		{
			juce::RangedAudioParameter* parameter = nullptr;
			std::atomic<float> taken{0};
		};
		std::array<Relay, parameters::RelayCount> m_relays;
		// On the heap: the tests hold several processors on the stack
		std::vector<std::array<juce::RangedAudioParameter*, parameters::RelayCount>> m_relayTargets =
			std::vector<std::array<juce::RangedAudioParameter*, parameters::RelayCount>>(Tracks);
		int m_firstRelay = -1;
		std::atomic<int> m_shownTrack{0};
		int m_relaysTrack = 0;

		// The audio thread's Locks and slides, by parameter index and by Track
		Locks m_locks;
		int64_t m_now = 0;		// samples processed since prepareToPlay
		double m_rate = SampleRate;	// the host's, since prepareToPlay

		// The audio thread's transport at the block, from sync
		double m_blockBpm = 120;
		bool m_blockPlaying = false;
		double m_blockQuarters = 0;
		// HOST off while the host plays: the sequencer's own position in quarters, and whether it runs (sync)
		double m_ownQuarters = 0;
		bool m_ownClock = false;

		std::array<std::atomic<int>, Tracks> m_playingStep{};
		std::atomic<int> m_currentPattern{0}, m_askedPattern{-1};

		// The Push companion: the hello the audio thread reads and the port it last gave; the link, what was last sent
		PushHello m_pushHello;
		std::atomic<int> m_pushHelloPort{0};
		std::unique_ptr<PushLink> m_pushLink;
		// Its protocol: the steps it holds (ticket 24), whose Locks the relays turn while one of the Track shown is
		// held, which the audio thread reads (m_holding); the hold the relays last showed, -1 for none
		PushCompanion m_companion;
		std::atomic<bool> m_holding{false};
		int m_relaysHold = -1;
		std::atomic<uint32_t> m_liveTracks{0};
		std::array<std::atomic<float>, Outputs> m_outputPeak{};
		std::array<std::atomic<float>, SendCount> m_returnPeak{};
		std::array<std::atomic<float>, Tracks> m_trackPeak{};
		std::atomic<float> m_reduction{0};
		std::atomic<float> m_cpu{0};

		// The Hit preview (previewTrack): made at its first request; what each Track's sound is; the key of the last
		// request, whether a later one waits for PreviewGap, when the last left; the samples it plays, copied as the
		// Tracks' change. Last, so that its thread stops before anything it reads goes
		struct PreviewSample
		{
			const Sample* from = nullptr;
			juce::String ref;
			std::shared_ptr<const Sample> copy;
		};
		std::array<std::vector<const juce::RangedAudioParameter*>, Tracks> m_previewParameters;
		uint64_t m_previewKey = 0;
		bool m_previewDue = false;
		juce::uint32 m_previewAt = 0;
		std::array<PreviewSample, SampleSlots> m_previewSamples;
		std::unique_ptr<HitPreview> m_hitPreview;
		// The machines' previews: their engine, each one's sound, whether asked, the one rendering and since when
		std::unique_ptr<HitPreview> m_machinePreview;
		std::vector<std::unique_ptr<const Sample>> m_machineSounds;
		std::vector<bool> m_machineTried;
		int m_machineAsked = -1;
		uint64_t m_machineSerial = 0;
		juce::uint32 m_machineAskedAt = 0;
	};
}
