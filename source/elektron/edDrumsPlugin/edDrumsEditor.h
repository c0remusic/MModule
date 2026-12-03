#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "edDrumsEditorPages.h"
#include "edDrumsProcessor.h"

// The instrument's editor in JUCE alone, after the Lockstep mockups (.scratch/elektron-drums/concepts: HANDOFF.md, the
// screen's v17 pages) and spec section 10: concept B's unit (ticket 10 of .scratch/lockstep-redesign) drawn from
// rendered
// plates (drawImage), a screen drawn in paint on a grid of millimetres scaled to the window, a deck at its right (Menu,
// six page keys, Page and Follow, the step pages, Main, the activity lights), and 16 Tracks under the screen, each with
// its name's pane, its PLAY light, its step key and its Lock strip. Every value is a cell on the screen, set by a drag,
// the mouse alone, no right-click, no modifier.
//
// Every value change is one host gesture (beginChangeGesture, setValueNotifyingHost, endChangeGesture). A 30 Hz timer
// reads the parameters and what the Processor reports, and repaints only the areas whose state changed. A sample file
// dropped on a Track's LCD or pad, or on the Sound page's Sample block, loads into that Track's Sampler. A folder
// dropped on Browse, or chosen by ADD FOLDER (linked) or IMPORT PACK (copied), joins the LOCKER, which Browse lists by
// source and by type: a click on a sample auditions it, a double-click loads it on the Track shown, a drag onto one of
// the 16 Tracks there; SEARCH and RENAME's field are TextEditors, the controls typed into.
//
// Lock edit: a click on a Track's strip selects its step and opens Sound, where a cell dragged writes a Lock on the
// steps selected (Processor's sequencer, the parameter's index and plain value) instead of the parameter.
namespace elektron::drums
{
	class Editor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, juce::Timer
	{
	public:
		enum class Page { Sound, Seq, Master, Fx, Kits, Browse };
		// Concept B's unit at 3 px/mm, and at 2 for the smaller window
		static constexpr int Width = 1920, Height = 1008, SmallWidth = 1280, SmallHeight = 672;

		explicit Editor(Processor& _processor);
		~Editor() override;

		void showPage(Page _page);
		Page page() const { return m_page; }
		void showTrack(int _track);
		int track() const { return m_track; }
		void showMenu(bool _open);
		// Seq's views: 0 a Track's detail, 1 the tracks (the first shown), 2 the patterns
		void showSeqTab(int _tab);
		// Master's two views (the v17 grammar): its strips' rows, or the compressor and drive's detail
		void showMasterDetail(bool _detail);
		bool masterDetail() const { return m_masterDetail; }
		// Machine 1-24's page 0-2, eight a page, the voice detail's first pages: this opens it there; a page the
		// Track's machine does not use opens nothing
		void showMachinePage(int _page);
		int machinePage() const { return m_machinePage; }
		// Sound's views (ticket 02 of .scratch/lockstep-redesign): -1 the sections' rows, else a section's detail
		// (0 voice, 1 layer, 2 filter, 3 amp, 4 EQ, 5 drive, 6 LFO 1, 7 LFO 2, 8 sends) at its page of eight
		static constexpr int SoundSections = 9;
		void showSoundSection(int _section, int _page = 0);
		int soundSection() const { return m_soundSection; }
		int soundPages(int _section) const;
		void showSoundRows(int _page);
		int machinePages() const;
		// FX's views (ticket 05 of .scratch/lockstep-redesign): -1 the four send effects' rows, else effect _effect's
		// detail (0 delay, 1 reverb, 2 chorus, 3 phaser) at its page of eight
		void showFx(int _effect, int _page = 0);
		int fxShown() const { return m_fxDetail ? m_fx : -1; }
		int fxPages(int _effect) const;
		// An effect's row, its thumbnail in a detail's head, a detail's page dot, "all effects"
		juce::Rectangle<int> fxRowArea(int _effect) const;
		juce::Rectangle<int> fxThumbArea(int _effect) const;
		juce::Rectangle<int> fxPageArea(int _page) const;
		juce::Rectangle<int> fxBackArea() const;
		// The detail's type word _i, a click on which chooses that type
		juce::Rectangle<int> fxTypeArea(int _i) const;
		// The voice detail's page dot _page; a section's name in a detail's chain, a click on which opens its detail
		juce::Rectangle<int> machinePageArea(int _page) const;
		juce::Rectangle<int> soundChainArea(int _section) const;
		// The Sampler's GRAIN word _i (0 12-BIT, 1 VINTAGE, 2 CLEAN) at the voice detail's foot
		juce::Rectangle<int> grainArea(int _i) const;
		// The shown LFO detail's shape _shape (0 TRI to 6 RND) at its foot, a click on which sets its WAVE
		juce::Rectangle<int> shapeArea(int _lfo, int _shape) const;
		// LFO _lfo's ASSIGN, and the LFO it armed, -1 for none: the next click on a cell that LFO can aim at sets its
		// TARGET and disarms; a click on a cell it cannot aim at says so and stays armed; any other click disarms
		juce::Rectangle<int> assignArea(int _lfo) const;
		int assigning() const { return m_assign; }
		// Sound's COLOR, and Overview's number of Track _track: a click opens the colours
		juce::Rectangle<int> colourArea() const;
		juce::Rectangle<int> overviewNumberArea(int _track) const;
		// Seq's tracks: Track _track's step _step on the page shown
		juce::Rectangle<int> overviewStepArea(int _track, int _step) const;
		// Seq's patterns: a pattern's cell, a chain entry's box (on the chain's page shown), its buttons; the pattern
		// chosen, which "+", REQUEST and the header's COPY, PASTE, CLEAR take
		enum class PatternButton { Add, Empty, Play, MidiExport, Request };
		juce::Rectangle<int> patternCellArea(int _index) const;
		juce::Rectangle<int> chainEntryArea(int _entry) const;
		juce::Rectangle<int> patternButtonArea(PatternButton _button) const;
		int patternChosen() const { return m_patternSel; }

		// For tests: the page shown's cells, hidden ones included (the LFO not shown, a source's set); a cell's and a step
		// key's area in pixels
		const std::vector<ui::Cell>& cells() const { return m_cells; }
		juce::Rectangle<int> cellArea(const juce::String& _parameterId) const;
		juce::Rectangle<int> stepKeyArea(int _key) const;
		// The deck's activity lights (concept B): 0 OUT 1-15, sound on any Out; 1 MAIN, sound on Main; 2 MIDI, a note
		// from the host lately. USB and ACTIVE stay lit while the plug-in runs
		bool activityLight(int _light) const;
		// Where a sample or a Rytm sound dropped goes to the layer: the layer's row, or its detail's drawing
		juce::Rectangle<int> layerBlockArea() const;
		// Where a sample dropped goes to the Track's Sampler on Sound: the voice's row, or its detail's drawing
		juce::Rectangle<float> voiceDropBox() const;
		// Kits' views (ticket 06 of .scratch/lockstep-redesign): -1 the Slots' rows at their page, else Slot _slot's
		// detail. A Slot's row on the page shown, a word of the detail (empty where not shown), "all Kits", a page dot
		enum KitAction { KitLoad, KitSave, KitRename, KitDelete, KitImport, KitExport, KitPatternLoad, KitPatternKeep,
			KitPatternImport, KitPatternExport, KitSoundSave, KitSoundLoad };
		void showKits(int _slot);
		void showKitPage(int _page);
		int kitShown() const { return m_kitDetail ? m_kitSel : -1; }
		juce::Rectangle<int> kitSlotArea(int _slot) const;
		juce::Rectangle<int> kitActionArea(int _action) const;
		juce::Rectangle<int> kitBackArea() const;
		juce::Rectangle<int> kitPageArea(int _page) const;
		int kitSelected() const { return m_kitSel; }
		// For tests: where set, a Kit's or a pattern's IMPORT and EXPORT take the file it gives for the chooser's title,
		// no dialog opened; an empty File cancels
		static inline std::function<juce::File(const juce::String&)> chooseFileForTests;
		// Browse (ticket 07 of .scratch/lockstep-redesign): a library's word (0 Kits, 1 Track sounds, 2 Locker,
		// 3 Machines, 4 Samples by type), a row of the list shown and its play triangle (the large play in a detail), a
		// column's title, LISTEN WHILE CHOOSING; the list's length, the search field, the field RENAME opens over a
		// detail's name. A library shown on its rows; an entry's detail (-1: the Locker's source chosen, its card)
		juce::Rectangle<int> browseTreeArea(int _tree) const;
		juce::Rectangle<int> browseRowArea(int _row) const;
		juce::Rectangle<int> browseRowsArea() const;	// every row shown, which the wheel repaints
		juce::Rectangle<int> browsePlayArea(int _row) const;
		juce::Rectangle<int> browseSortArea(int _column) const;
		juce::Rectangle<int> browseListenArea() const;
		juce::Rectangle<int> browseBackArea() const;
		void showBrowseLibrary(int _tree);
		void showBrowseEntry(int _entry);
		bool browseDetail() const { return m_browseDetail; }
		int browseItem() const { return m_browseItem; }
		bool listenWhileChoosing() const { return m_listenChoosing; }
		// The entries of the rows, in the order shown
		std::vector<int> browseOrder() const
		{
			std::vector<int> order;
			for(const auto& r : browseRows())
				order.push_back(r.entry);
			return order;
		}
		int browseCount() const { return static_cast<int>(browseList().size()); }
		juce::TextEditor& searchField() { return m_search; }
		juce::TextEditor& renameField() { return m_rename; }
		// Ticket 20: ADD FOLDER, a sample's TYPE, IMPORT PACK, a detail's RENAME, its REMOVE SOURCE or KEEP IN LOCKER,
		// its PUT ON TRACK; a category of the list (0 all, then the Locker's sources, factory, in this set); an entry
		// of the selector open
		enum class BrowseButton { AddFolder, Type, ImportPack, Rename, Remove, Load };
		juce::Rectangle<int> browseButtonArea(BrowseButton _button) const;
		juce::Rectangle<int> browseSegmentArea(int _segment) const;
		int browseSegments() const { return browseFilters().size(); }
		// Machines' filters (ticket 35), words on their lines: a family (0 all, then machineFamilies), a source (0 all,
		// 1 synthesis, 2 samples); the machines listed, indices in machines()
		juce::Rectangle<int> machineFamilyArea(int _chip) const;
		juce::Rectangle<int> machineSourceArea(int _chip) const;
		std::vector<int> machinesListed() const { return machineList(); }
		juce::Rectangle<int> selectorItemArea(int _item) const;
		juce::Rectangle<int> voiceArea() const;		// Sound's VOICE picture, the Hit drawn (ticket 37)
		juce::Rectangle<int> sliceGridArea() const;	// its GRID in MODE SLICE (ticket 12 of the v2 map)
		// Seq's Detail: + LOCK, LANES (the lanes' page, past five), LIVE and the trig row's modes, the trig row of the
		// 16 steps shown, a lane's row shown and its X, the + LOCK menu's entry of a parameter (by its index; empty when
		// the menu is shut or the parameter has a lane already)
		enum class SeqButton { AddLock, Lanes, Live, Vel, Accent, Slide, PatLength };
		juce::Rectangle<int> seqButtonArea(SeqButton _button) const;
		juce::Rectangle<int> trigRowArea() const;
		juce::Rectangle<int> laneArea(int _row) const;
		juce::Rectangle<int> laneDeleteArea(int _row) const;
		juce::Rectangle<int> lockMenuArea(int _parameter) const;
		bool lockMenuOpen() const { return m_lockMenu; }
		int lockLanes() const { return static_cast<int>(lockLineList().size()); }
		int lockScroll() const { return m_lockScroll; }
		// The step of the Track shown whose sample Lock Browse chooses, -1 for none: a click on a step of the SAMPLE
		// lane opens Browse on the Locker's samples, where the pointer over a row auditions it and a double-click or
		// LOCK ON STEP locks it there, then shows Seq again; another page, or another Track, gives it up
		int pickStep() const { return m_pickStep; }
		// What a lane draws: the parameter _line (its index) on each step of the Track shown, normalised, at the step's
		// start and end (they differ where a slide glides), and whether the step holds its own Lock; a step whose condition
		// may not play it holds none, and may: its Lock's value would. _locks, where given, gets the steps of the 64 that
		// hold a Lock of it. A sample's lane (isSampleLock): whether each step locks a sample, its value 0
		using LaneStep = Locks::LaneStep;
		std::vector<LaneStep> laneSteps(int _line, int* _locks = nullptr) const;
		// The timer's work, once
		void tick();
		// The areas the last tick repainted, the whole window counting one
		int repainted() const { return m_repainted; }
		// The layouts built since the editor opened (a bench's)
		int layouts() const { return m_layouts; }
		// Whether the last tick repainted a watched area holding the point _mm, in mm (a test's)
		bool repaintedAt(const juce::Point<float> _mm) const
		{
			for(const auto& r : m_repaintedAreas)
				if(r.contains(_mm))
					return true;
			return false;
		}

		void paint(juce::Graphics& _g) override;
		void resized() override;
		void mouseDown(const juce::MouseEvent& _e) override;
		void mouseDrag(const juce::MouseEvent& _e) override;
		void mouseUp(const juce::MouseEvent& _e) override;
		void mouseMove(const juce::MouseEvent& _e) override;
		void mouseWheelMove(const juce::MouseEvent& _e, const juce::MouseWheelDetails& _wheel) override;

		bool isInterestedInFileDrag(const juce::StringArray& _files) override;
		void filesDropped(const juce::StringArray& _files, int _x, int _y) override;

	private:
		// A list opened under a cell: eight entries a column; a choice closes it, unless it stays (Chokes)
		struct Selector
		{
			bool open = false;
			juce::StringArray items;
			std::function<bool(int)> current;
			std::function<void(int)> choose;
			std::function<bool(int)> disabled;
			float x = 0, y = 0;
			bool stays = false;
			std::vector<juce::Colour> swatches;	// a swatch before each entry where given (COLOR)
		};

		// The press under way
		struct Press
		{
			int hit = -1;
			juce::Point<float> down, last;	// mm
			bool moved = false;
			float accumulated = 0;			// mm not yet turned into steps
			float value = 0;				// a cell's value as the drag goes, normalised
			bool gesture = false;			// a parameter's gesture begun
			int armed = -1;					// the line armed before the press, which a lane's X keeps
			int assign = -1;				// the LFO ASSIGN armed before the press, which ASSIGN's click disarms
			juce::ModifierKeys mods;		// at the press, then at each drag: Shift, Alt, the right button
		};

		// A block's title line: a rule in its hue, its name; rank 0 a block, 1 the page's first, 2 one that matters less
		struct Block
		{
			float x, y, w;
			juce::String title, section;
			const ui::Hue* hue;
			int rank;
		};

		// A gesture on Detail's trig row or a lock line: a click toggles, the first 2 mm fix the direction, horizontal
		// paints, vertical sets the velocity or the Lock's value. _line -1: the trigs, else a parameter's index
		struct GridGesture
		{
			int line = -1;
			int step = -1, last = -1;
			bool was = false, to = false;
			char direction = 0;
			float start = 0;
			juce::Point<float> travel;
		};

		void timerCallback() override { tick(); }
		float scale() const { return static_cast<float>(getWidth()) / ui::UnitWidth; }
		juce::Point<float> toMm(juce::Point<float> _px) const { return _px / scale(); }
		// A page's mm in pixels (the pages' frame, ui::PageDX and PageDY in), and the unit's
		juce::Rectangle<int> toPx(juce::Rectangle<float> _mm) const;
		juce::Rectangle<int> toPxUnit(juce::Rectangle<float> _mm) const;
		static juce::Point<float> unitOf(const juce::Point<float> _page)
		{
			return _page + juce::Point<float>(ui::PageDX, ui::PageDY);
		}
		// The Track whose column holds _unit (the unit's mm) under the screen, -1 for none; whether it is on a Lock
		// strip
		static int trackAt(juce::Point<float> _unit);
		static bool onStrip(juce::Point<float> _unit) { return _unit.y >= ui::StripY; }

		// The layout of what is shown, rebuilt when what decides it changes (layoutKey)
		juce::String layoutKey() const;
		void layout();
		int addCell(ui::Cell _cell);
		ui::Hit cellHit(int _index);	// a cell's drag, double-click and cursor
		void addHit(ui::Hit _hit)
		{
			_hit.unit = m_buildingUnit;
			m_hits.push_back(std::move(_hit));
		}
		void watch(juce::Rectangle<float> _r, std::function<uint64_t()> _state);
		void buildHardware();
		void buildSound();
		void buildSeq();
		// Seq's header: the tabs, or the way back on a Track's detail; the pattern's values; the actions
		void buildSeqTop(bool _detail);
		void buildOverview();
		void buildPatterns();
		void buildMaster();
		void buildFx();
		void buildKits();
		void buildBrowse();
		void buildMenu();
		void buildSelector();
		// A block: its title line, and a press anywhere in its _h mm gives it the focus
		void block(float _x, float _y, float _w, const juce::String& _section, const juce::String& _title,
			const ui::Hue& _hue, float _h = 68, int _rank = 0);
		juce::Rectangle<float> selectorBox(float& _columnWidth) const;

		// A cell's gestures
		void cellDown(const ui::Cell& _cell);
		// Ticket 31: a knob or a list moves up and right, down and left; _fine (Shift) a tenth as fast
		void cellDrag(const ui::Cell& _cell, juce::Point<float> _delta, bool _fine = false);
		void cellUp(const ui::Cell& _cell);
		bool lockable(const ui::Cell& _cell) const;
		bool sectionOff(const juce::String& _section) const;
		// What an LFO aims at to move a cell's parameter, None where it cannot (a cell off, a parameter no LFO reaches)
		LfoTarget lfoTargetOf(const ui::Cell& _cell) const;

		// Drawing
		void drawSprites(juce::Graphics& _g);
		void drawHardware(ui::Painter& _p);
		void drawPage(ui::Painter& _p);
		// _right in place of the pattern's name at the right (Seq: CHAIN n/m while a chain plays)
		void drawHeader(ui::Painter& _p, const juce::String& _title, const juce::String& _sub,
			const juce::String& _right = {});
		// The header's CPU, its last 44 mm: the processor's load in whole percent of the block's time, 0-100
		static constexpr float CpuWidth = 44;
		int cpuPercent() const;
		// The redesign's top bar: the page's title, then the pattern, the host's state and the CPU at the right
		void drawTop(ui::Painter& _p, const juce::String& _title);
		bool redesigned() const;
		float meterPeak(int _strip) const;	// Master's strip _strip: a Track's, a return's or Main's peak
		int m_repainted = 0, m_layouts = 0;
		std::vector<juce::Rectangle<float>> m_repaintedAreas;	// the watched areas the last tick repainted, in mm
		void drawCell(ui::Painter& _p, const ui::Cell& _cell);
		void drawBlockTitle(ui::Painter& _p, const Block& _block);
		void drawSound(ui::Painter& _p);
		// A section's drawing in _r: the Hit or a sample, a curve, bars; filled under it in a row
		void drawSoundSection(ui::Painter& _p, int _section, juce::Rectangle<float> _r, bool _row);
		// A section's values in their order, each its parameter, its name, its drawing, whether shown and greyed;
		// what Sound's two views lay out
		struct SoundItem
		{
			juce::RangedAudioParameter* parameter = nullptr;
			juce::String name;
			ui::Icon icon = ui::Icon::Level;
			juce::String section;		// the cell's section: what greys it
			bool visible = true, off = false;
			bool foot = false;			// a list in words at a detail's foot, not in its grid
			juce::StringArray labels;
			ui::Cell::Format format = ui::Cell::Format::Plain;
			int shift = 0;
		};
		std::vector<SoundItem> soundItems(int _section) const;
		int addSoundCell(const SoundItem& _item, ui::Cell::Look _look, juce::Rectangle<float> _r, juce::Colour _accent,
			int _px = 64);
		// A send effect's values in their order, its type's shown, the others hidden; the one its row shows large
		std::vector<SoundItem> fxItems(int _effect) const;
		// What of the FX page's own state its layout depends on (layoutKey's part), beside what reads it
		juce::String fxKey() const;
		static size_t fxBig(int _effect, const std::vector<SoundItem>& _items);
		// A send effect's drawing in _r: 0 in a row, filled under it; 1 a detail's thumbnail; 2 a detail's own
		void drawFxEffect(ui::Painter& _p, int _effect, juce::Rectangle<float> _r, int _style);
		void drawSeq(ui::Painter& _p);
		void drawSeqTop(ui::Painter& _p, bool _detail);
		void drawOverview(ui::Painter& _p);
		void drawPatterns(ui::Painter& _p);
		void drawMaster(ui::Painter& _p);
		void drawFx(ui::Painter& _p);
		void drawKits(ui::Painter& _p);
		void drawBrowse(ui::Painter& _p);
		void drawMenu(ui::Painter& _p);
		void drawSelector(ui::Painter& _p);
		void drawButton(ui::Painter& _p, float _x, float _y, float _w, float _h, const juce::String& _text, bool _on,
			bool _enabled = true);
		// Segments from _enabled on are greyed
		void drawSegments(ui::Painter& _p, float _x, float _y, float _w, const juce::StringArray& _items, int _on,
			const ui::Hue* _hue = nullptr, int _enabled = 1 << 30);
		// A part of the lit plate drawn over the plate at rest, at _alpha (a dim state)
		void sprite(juce::Graphics& _g, const juce::Image& _plate, juce::Rectangle<float> _mm, float _alpha = 1) const;
		// A lit part of the deck by its name in deck_manifest.json, in the unit's mm
		juce::Rectangle<float> part(const juce::String& _name) const;

		// Values
		juce::RangedAudioParameter* trackParameter(const juce::String& _suffix, int _track = -1) const;
		int choiceOf(const juce::String& _id) const;
		static int choiceOf(const juce::RangedAudioParameter& _p) { return juce::roundToInt(_p.convertFrom0to1(_p.getValue())); }
		// The machine _track's Machine parameter chooses
		const Machine& trackMachine(int _track) const;
		// _track's Machine 9, the Sampler's GRAIN (edDrumsVintage.h); and what its page follows, the grain, MODE and GRID
		int trackGrain(int _track) const;
		vintage::SamplerPage samplerPage(int _track) const;
		float valueOf(const juce::String& _id) const;
		void setNormalised(juce::RangedAudioParameter& _p, float _value);
		void cellSet(const ui::Cell& _cell, float _normalised);
		// Ticket 29: a gesture on the master's compressor or drive turns Master on, which they need to be heard
		void wakeMaster(const juce::RangedAudioParameter& _p);
		bool lockOf(const ui::Cell& _cell, float& _normalised) const;
		void removeLocks(const ui::Cell& _cell);
		bool lockEdit() const { return !m_lockSteps.empty() && m_page == Page::Sound; }
		juce::String machineName(int _track) const;
		// What Seq names a Track's parameter: its name after "T01 ", Machine 1-24 as the Track's machine names them
		juce::String lockName(const juce::RangedAudioParameter& _parameter) const;

		// The sequencer, the pattern playing
		const Pattern& pattern() const;
		void editPattern(const std::function<void(Pattern&)>& _edit);
		void toggleTrig(int _track, int _step);
		int trackLength(int _track) const;
		std::vector<int> lockLineList() const;	// Detail's lines: the parameters the Track shown locks, then the added
		// The + LOCK menu: each parameter of the Track that takes a Lock (Machine 1-24 its machine uses), in its block's
		// column, its box, its block's hue and name, whether it has a lane already
		struct MenuEntry
		{
			int parameter;
			juce::Rectangle<float> r;
			const ui::Hue* hue;
			juce::String section, name;
			bool taken;
		};
		std::vector<MenuEntry> lockMenuEntries() const;
		void toast(const juce::String& _text);

		void openSelector(float _x, float _y, const juce::StringArray& _items, std::function<bool(int)> _current,
			std::function<void(int)> _choose, std::function<bool(int)> _disabled = {}, bool _stays = false,
			std::vector<juce::Colour> _swatches = {});
		// The colours' list for Track _track, opened at _x, _y as openSelector's
		void chooseColour(int _track, float _x, float _y);
		// _track a sample slot, as Processor's: a Track's, or its layer's (Processor::layerSlot)
		void loadSample(int _track, const juce::File& _file);
		void loadSample(int _track, const SampleLibrary::Entry& _entry);
		void sampleLoaded(int _track);
		void chooseSample(int _track);
		// Step _step of a SAMPLE lane (_line SampleLock or SampleLayerLock): Browse chosen for it (pickStep); the
		// sample of _entry locked there
		void pickSample(int _step, int _line);
		// The sample of _entry locked on step _step of the Track shown, _layer its layer's, told in a toast
		bool lockEntry(int _pattern, int _step, const SampleLibrary::Entry& _entry, bool _layer);
		// A Browse row dropped on step _step's strip (ticket 08): the Sampler's sample on a Sampler Track, else the
		// layer's
		void lockDropped(int _step, const SampleLibrary::Entry& _entry);
		void lockPicked(const SampleLibrary::Entry& _entry);
		// A Rytm sound's dump (ticket 21 of the v2 map) on the layer of _track: its SAMPLE page as the layer's
		// parameters, then Browse chosen for its sample (m_pickLayer), which the dump does not hold
		void importRytmSound(int _track, const juce::File& _file);
		void layerPicked(const SampleLibrary::Entry& _entry);
		// Browse's samples: the list shown, indices in the Locker's entries, then past them in FACTORY's, then past
		// those in IN THIS SET's (browseEntry), filtered by the segment and the search; for KITS the Slots that hold
		// one, for TRACK SOUNDS indices in their Library's entries, filtered by the search. LOCKER's segments: what
		// each stands for, ALL, a source's index, FACTORY, IN THIS SET, or + (ADD FOLDER)
		static constexpr int AllSegment = -1, FactorySegment = -2, SetSegment = -3;
		bool browseSamples() const { return m_browseTree == 2 || m_browseTree == 4; }
		std::vector<int> browseList() const;
		// The list's columns, each its title and its x in the mockup's pixels; its rows in the order shown, each its
		// entry, its texts, what it sorts by (NaN: its text) and the Track that plays it
		struct BrowseColumn
		{
			juce::String title;
			float x;
		};
		std::vector<BrowseColumn> browseColumns() const;
		struct BrowseRow
		{
			int entry = 0;
			juce::StringArray cells;
			std::vector<double> keys;
			int track = -1;
		};
		std::vector<BrowseRow> browseRows() const;
		std::vector<BrowseRow> m_rows;		// the rows shown, as the last layout built them
		bool m_scrolling = false;			// a layout for the wheel alone, which keeps m_rows
		float browseTitleY() const;
		int browseRowsShown() const;
		juce::Rectangle<float> browseRowBox(int _row) const;
		juce::Rectangle<float> listenBox() const;
		std::vector<juce::Rectangle<float>> categoryBoxes() const;
		std::vector<juce::Rectangle<float>> gestureBoxes() const;
		std::vector<juce::Rectangle<float>> familyBoxes() const;
		// What an entry does: plays (Track sounds and samples), and stops when it plays; whether it plays, whether the
		// audition holds its sound; goes on the Track shown; goes where a drag of it ended
		bool browsePlayable() const;
		// Whether _entry is one of the library shown's: a detail of one gone (a Slot emptied, a source removed) shows
		// the rows again
		bool browseValid(int _entry) const;
		bool browsePlaying(int _entry) const;
		// The sound drawn for an entry: a machine's rendered apart, another's as the audition played it; nullptr none
		const Sample* browseSound(int _entry) const;
		// The machines to render first (ticket 08): the one opened, the rows shown, then the rest
		std::vector<int> machinesWanted() const;
		void browsePlay(int _entry);
		void browsePut(int _entry);
		void browseDropped(int _entry);
		// A detail's words at its foot: 0 RENAME, 1 REMOVE SOURCE or KEEP IN LOCKER, 2 PUT ON TRACK
		struct BrowseWord
		{
			int action;
			juce::String label;
			juce::Rectangle<float> box;
		};
		std::vector<BrowseWord> browseWords() const;
		void drawBrowseDetail(ui::Painter& _p);
		// RENAME's field over a detail's large name
		void placeRename(juce::Rectangle<float> _mm);
		// Ticket 35: MACHINES' list, indices in machines(), by the type segment, the family and the source chosen; the
		// families in the list's order
		std::vector<int> machineList() const;
		std::vector<juce::String> machineFamilies() const;
		juce::StringArray browseFilters() const;
		std::vector<int> lockerSegments() const;
		int lockerSegment() const;
		const SampleLibrary::Entry& browseEntry(int _index) const;
		void audition(const juce::File& _file);
		void audition(const SampleLibrary::Entry& _entry);
		// Ticket 20, the LOCKER: ADD FOLDER (_copy false) or IMPORT PACK of a folder chosen, or dropped on Browse; the
		// toast of a walk ended; the card of the source chosen; RENAME's field opened on _text, _done given its text
		void chooseFolder(bool _copy);
		void startLocker(const juce::File& _folder, bool _copy);
		juce::String lockerSummary() const;
		void startRename(const juce::String& _text, std::function<void(const juce::String&)> _done);
		void endRename(bool _keep);
		void renameKit(int _slot);
		// Kits' detail: its words, each its action, its label, its box and its baseline
		struct KitWord
		{
			int action;
			juce::String label;
			juce::Rectangle<float> box;
			float baseline;
		};
		std::vector<KitWord> kitWords() const;
		// Ticket 19: a Track sound's name asked, then saved from the Track shown; one loaded on a Track; one auditioned;
		// a file chosen for a Kit's or a pattern's import (_save false) or export
		void saveTrackSound();
		void loadTrackSound(int _track, const juce::File& _file);
		void auditionSound(const juce::File& _file);
		void chooseFile(const juce::String& _title, const juce::String& _pattern, bool _save,
			std::function<void(const juce::File&)> _then);

		Processor& m_processor;
		Page m_page = Page::Sound;
		int m_track = 0;
		bool m_menu = false;
		int m_assign = -1;
		int m_machinePage = 0;
		int m_soundSection = -1, m_soundRows = 0;
		int m_fx = 0, m_fxPage = 0;		// the send effect shown, or last shown, and its detail's page
		bool m_fxDetail = false;
		juce::String m_focus = "f";
		int m_stepPage = 0;
		bool m_follow = false;
		std::set<int> m_lockSteps;			// the steps of the Track shown whose Locks a cell writes
		int m_seqStep = 0;					// Detail's step
		int m_seqMode = 0;					// VEL, ACCENT, SLIDE
		std::array<std::vector<int>, 16> m_lockLines;	// Detail's lines added without a Lock yet, parameter indices
		int m_lockScroll = 0;				// the first lane shown, a multiple of five
		bool m_lockMenu = false;			// + LOCK's menu open
		int m_pickStep = -1;				// pickStep()
		int m_pickPattern = 0;				// ... its pattern
		int m_pickLine = SampleLock;		// ... and its lane
		bool m_pickLayer = false;			// Browse chosen for the sample of the Track shown's layer
		Page m_pressPage = Page::Sound;		// the page the last press fell on
		int m_browseItem = 0, m_browseScroll = 0;	// the entry chosen (an index of the library's), the rows' scroll
		bool m_browseDetail = false;
		int m_browseSort = -1;				// the column the rows sort by, -1 the library's order
		bool m_browseSortUp = true;
		bool m_listenChoosing = true;		// LISTEN WHILE CHOOSING: a row opened plays
		int m_browseOpener = -1;			// the entry whose row's click opened its detail, until the next press
		int m_browseTree = 3, m_browseFilter = 0;	// LIBRARY's entry, the list's segment
		int m_machineFamily = -1, m_machineSource = 0;	// MACHINES': a family of machineFamilies or all; all, synthesis, samples
		juce::String m_browseSearch;
		int m_browseDrag = -1;				// the Library entry a list row's drag carries
		juce::File m_auditionFile;			// what the audition played last
		juce::String m_auditionRef;			// ... the fingerprint of a sample of no file (FACTORY, IN THIS SET)
		uint32_t m_importsSeen = 0;			// the Processor's imports this editor told
		int m_removeArmed = AllSegment;		// the LOCKER segment whose REMOVE SOURCE asks again
		juce::TextEditor m_search, m_rename;
		std::function<void(const juce::String&)> m_renameDone;
		int m_kitSel = 0;					// Kits' Slot shown, or last shown
		int m_kitPage = 0;					// the rows' page
		bool m_kitDetail = false;
		int m_kitArmed = -1;				// the word of the Slot shown that asks again
		juce::String m_toast;
		double m_toastUntil = 0;
		std::unique_ptr<Pattern> m_trackClipboard;
		// Seq's Overview and Patterns: the tab, Overview's page of 32 steps, the pattern chosen, the chain's page and
		// APPEND ON; the clipboards of a pattern and of a step with its Locks; what a Patterns drag carries (a pattern,
		// or a chain entry as -1 - its index)
		int m_seqTab = 1;
		bool m_masterDetail = false;
		int m_overviewPage = 0;
		int m_patternSel = 0;
		int m_chainPage = 0;
		std::unique_ptr<Pattern> m_patternClipboard;
		bool m_stepCopied = false;
		Step m_stepClipboard;
		std::vector<Lock> m_stepLocksClipboard;
		int m_patternDrag = -1000;
		// Overview: what the first click of a double-click took off, which the second puts back
		int m_undoTrack = -1, m_undoStep = -1;
		Step m_undo;
		std::vector<Lock> m_undoLocks;
		Selector m_selector;
		Press m_press;
		int m_sliceMark = -1;				// the slice mark the press in VOICE's picture holds, -1 for none

		// SLICE's editor in VOICE's picture (ticket 12 of the v2 map): the Track shown on the Sampler's CLEAN grain in
		// MODE SLICE with a sample; the mark within a mm of _x, -1 for none; the frame of the sample at _x, inside it
		bool slicing() const;
		int sliceMarkAt(float _x) const;
		uint32_t sliceFrameAt(float _x) const;
		void setEvenSlices(int _slices);
		juce::String m_key;
		// Each Track's parameters that layoutKey reads every frame, and NOTE, which laneSteps compares with
		struct KeyChoices
		{
			juce::RangedAudioParameter *machine, *lfo1Track, *lfo2Track, *fltType, *bandType, *ampMode, *lfo1Sync, *lfo2Sync,
				*note, *gapSync, *lfo1Target, *tune;
		};
		std::array<KeyChoices, 16> m_keyChoices{};
		// Seq's Detail, as layout() built it: its lines (lockLineList), refreshed by an edit of the pattern too; + LOCK's
		// entries while its menu is open
		std::vector<int> m_lines;
		std::vector<MenuEntry> m_menuEntries;
		GridGesture m_grid;
		int m_armedLine = -1;				// Detail's line whose X asks AGAIN
		bool m_stripDragOn = false;			// a drag over the strips adds steps, else takes them off
		int m_stripFrom = -1;
		std::vector<Block> m_blocks;
		std::vector<ui::Cell> m_cells;
		std::vector<ui::Hit> m_hits;
		std::vector<ui::Region> m_regions;
		std::array<float, 16> m_activity{};		// a Track's voice sounding, falling after
		// Master's meters, the 16 Tracks, the 4 returns and Main: each its peak caught, as a height, since when,
		// and the
		// line shown, which falls 20 dB a second from the peak once a second has passed
		struct Hold { float level = 0; uint32_t at = 0; float shown = 0; };
		std::array<Hold, 21> m_meterHold{};
		struct Plates;
		std::shared_ptr<Plates> m_plates;	// the deck at rest and lit, shared by the editors open
		std::map<juce::String, juce::Rectangle<float>> m_parts;	// its lit parts (deck_manifest.json)
		bool m_buildingUnit = false;	// buildHardware's hits and regions are in the unit's frame
		uint32_t m_hostNotes = 0;		// the Processor's count of the host's notes, as the timer last read it
		double m_midiAt = 0;			// when it last moved: MIDI lights a little while after
		std::unique_ptr<juce::FileChooser> m_chooser;
	};
}
