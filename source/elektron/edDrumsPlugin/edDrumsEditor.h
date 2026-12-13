#pragma once

#include <array>
#include <functional>
#include <memory>
#include <set>
#include <vector>

#include "edDrumsEditorBrowse.h"
#include "edDrumsEditorFx.h"
#include "edDrumsEditorKits.h"
#include "edDrumsEditorMaster.h"
#include "edDrumsEditorSeq.h"
#include "edDrumsEditorMix.h"
#include "edDrumsEditorPattern.h"
#include "edDrumsEditorTrack.h"
#include "edDrumsEditorPages.h"
#include "edDrumsProcessor.h"

// The instrument's editor in JUCE alone, after the Lockstep mockups (.scratch/elektron-drums/concepts: HANDOFF.md, the
// screen's v17 pages) and spec section 10: concept B's unit (ticket 10 of .scratch/lockstep-redesign), drawn flat in
// paint on a grid of millimetres scaled to the window since its plates went (ticket 01 of .scratch/lockstep-v25): the
// v25 mockup's top bar (four pages and the menu, the pattern, the tempo and HOST, Main), the screen under it, a column
// at its right (the old pages under the word shown, the step pages and FOLLOW), and 16 Tracks under the screen, each
// with its name's pane, its PLAY light, its step key and its Lock strip. Every value is a cell on the screen, set by a
// drag, the mouse alone, no right-click; Up and Down choose the Track.
//
// Every value change is one host gesture (beginChangeGesture, setValueNotifyingHost, endChangeGesture). Each frame of
// the display that shows the window (juce::VBlankAttachment, 165 times a second on a 165 Hz screen) reads the
// parameters and what the Processor reports, and repaints only the areas whose state changed. A sample file
// dropped on a Track's LCD or pad, or on the Sound page's Sample block, loads into that Track's Sampler. A folder
// dropped on Browse, or chosen by ADD FOLDER (linked) or IMPORT PACK (copied), joins the LOCKER, which Browse lists by
// source and by type: a click on a sample auditions it, a double-click loads it on the Track shown, a drag onto one of
// the 16 Tracks there; SEARCH and RENAME's field are TextEditors, the controls typed into.
//
// Lock edit: a click on a Track's strip selects its step and opens Sound, where a cell dragged writes a Lock on the
// steps selected (Processor's sequencer, the parameter's index and plain value) instead of the parameter.
namespace elektron::drums
{
	class Editor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, PageHost
	{
	public:
		enum class Page { Track, Seq, Master, Fx, Kits, Browse, Pattern, Mix };
		// Concept B's unit at 3 px/mm, and at 2 for the smaller window
		static constexpr int Width = 1920, Height = 1008, SmallWidth = 1280, SmallHeight = 672;

		explicit Editor(Processor& _processor);
		~Editor() override;

		void showPage(Page _page);
		Page page() const { return m_page; }
		void showTrack(int _track) override;
		int track() const override { return m_track; }
		void showMenu(bool _open);
		// Seq's views: 0 a Track's detail, 1 the tracks (the first shown), 2 the patterns; the page itself, what it
		// shows and its areas
		void showSeqTab(int _tab);
		const SeqPage& seqPage() const { return m_seq; }
		// Master's two views (the v17 grammar): its strips' rows, or the compressor and drive's detail
		void showMasterDetail(bool _detail);
		const MasterPage& masterPage() const { return m_master; }
		// Machine 1-24's page 0-2, eight a page, the voice focus' first pages: this opens it there; a page the
		// Track's machine does not use opens nothing
		void showMachinePage(int _page);
		// The Track page's views (ticket 02 of .scratch/lockstep-v25): a section's focus (TrackPage) at its page of
		// eight, or the tiles. The page itself: what it shows and its areas
		void showFocus(int _section, int _page = 0) override;
		void showTiles() override;
		const TrackPage& trackPage() const { return m_trackPage; }
		const PatternPage& patternPage() const { return m_pattern; }
		const MixPage& mixPage() const { return m_mix; }
		// FX's views (ticket 05 of .scratch/lockstep-redesign): -1 the four send effects' rows, else effect _effect's
		// detail (0 delay, 1 reverb, 2 chorus, 3 phaser) at its page of eight
		void showFx(int _effect, int _page = 0);
		// The page itself: what it shows and its areas
		const FxPage& fxPage() const { return m_fx; }
		// The LFO whose ASSIGN (TrackPage::assignArea) is armed, -1 for none: the next click on a cell that LFO can aim
		// at sets its TARGET and disarms; a click on a cell it cannot aim at says so and stays armed; any other click
		// disarms
		int assigning() const override { return m_assign; }
		// Whether Track _track's voice sounds: its pad's light, its PLAY
		bool sounding(const int _track) const override { return m_activity[static_cast<size_t>(_track)] > 0.5f; }
		// The steps' page shown (0-3); the steps chosen of the Track shown, whose Locks a value turned writes
		int stepPage() const override { return m_stepPage; }
		void showStepPage(int _page) override { m_stepPage = _page; }
		std::set<int> lockSteps() const;
		bool stepChosen(const int _track, const int _step) const override
		{
			return m_chosen.count(_track * SeqSteps + _step) != 0;
		}
		// The steps chosen on every Track, as (Track, step)
		std::vector<std::pair<int, int>> chosenSteps() const override;

		// For tests: the page shown's cells, hidden ones included (the LFO not shown, a source's set); a cell's and a step
		// key's area in pixels; a step page's word (0 for 1-16, 4 FOLLOW)
		const std::vector<ui::Cell>& cells() const { return m_cells; }
		juce::Rectangle<int> cellArea(const juce::String& _parameterId) const;
		juce::Rectangle<int> stepKeyArea(int _key) const;
		juce::Rectangle<int> stepPageArea(int _page) const;
		// The top bar of the v25 mockup (ticket 01 of .scratch/lockstep-v25): its four pages and the menu, the tempo's
		// value, HOST, Main's level; where the pointer takes each, in pixels
		enum class Bar { Track, Pattern, Mix, Library, Menu, Tempo, Host, Main };
		juce::Rectangle<int> barArea(Bar _item) const;
		// The column at the screen's right: the old page _i (0 or 1) under the word shown, in pixels
		juce::Rectangle<int> sidePageArea(int _i) const { return toPxUnit(sidePageBox(_i)); }
		// Kits' views (ticket 06 of .scratch/lockstep-redesign): -1 the Slots' rows at their page, else Slot _slot's
		// detail; the page itself, what it shows and its areas
		void showKits(int _slot);
		const KitsPage& kitsPage() const { return m_kits; }
		// For tests: where set, a Kit's or a pattern's IMPORT and EXPORT take the file it gives for the chooser's title,
		// no dialog opened; an empty File cancels
		static inline std::function<juce::File(const juce::String&)> chooseFileForTests;
		// Browse (ticket 07 of .scratch/lockstep-redesign): a library shown on its rows; the page itself, what it shows
		// and its areas; the search field, the field RENAME opens over a detail's name
		void showBrowseLibrary(int _tree);
		const BrowsePage& browsePage() const { return m_browse; }
		juce::TextEditor& searchField() { return m_search; }
		juce::TextEditor& renameField() { return m_rename; }
		juce::Rectangle<int> selectorItemArea(int _item) const;
		juce::Rectangle<int> menuSizeArea() const;	// the Menu's SIZE, its list's field
		// The step of the Track shown whose sample Lock Browse chooses, -1 for none: a click on a step of the SAMPLE
		// lane opens Browse on the Locker's samples, where the pointer over a row auditions it and a double-click or
		// LOCK ON STEP locks it there, then shows Seq again; another page, or another Track, gives it up
		int pickStep() const { return m_pickStep; }
		// A frame's work, once, _seconds after the last frame: what fades by time fades by them (a test's frame is a
		// 30th of a second, the rate frames had before they followed the display)
		void tick(double _seconds = 1.0 / 30);
		// The areas the last tick repainted, the whole window counting one; the same in the window's pixels (a bench's)
		int repainted() const { return m_repainted; }
		const juce::RectangleList<int>& repaintedPixels() const { return m_repaintedPixels; }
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
		// The window drawn within the Graphics' clip; _region, where given, is that clip in the window's pixels, which
		// the Painter culls by
		void paintArea(juce::Graphics& _g, const juce::RectangleList<int>* _region);
		void resized() override;
		void mouseDown(const juce::MouseEvent& _e) override;
		void mouseDrag(const juce::MouseEvent& _e) override;
		void mouseUp(const juce::MouseEvent& _e) override;
		void mouseMove(const juce::MouseEvent& _e) override;
		void mouseWheelMove(const juce::MouseEvent& _e, const juce::MouseWheelDetails& _wheel) override;
		// Up and down: the Track above or below (the v25 mockup), on every page
		bool keyPressed(const juce::KeyPress& _key) override;

		bool isInterestedInFileDrag(const juce::StringArray& _files) override;
		void filesDropped(const juce::StringArray& _files, int _x, int _y) override;

	private:
		// A list opened where it was clicked: up to eight entries a column (twelve in place); a choice closes it,
		// unless it stays (Chokes). A list in place takes the place of what it chooses: its name where the page writes
		// it, the entries under it from where the value starts, its black over the value. Any other: its current entry
		// over what was clicked
		struct Selector
		{
			bool open = false;
			juce::StringArray items;
			std::function<bool(int)> current;
			std::function<void(int)> choose;
			std::function<bool(int)> disabled;
			// Where the entries' text starts; a cell's: its name's baseline, else the current's top
			float x = 0, y = 0;
			bool stays = false;
			std::vector<juce::Colour> swatches;	// a swatch before each entry where given (COLOR)
			// A cell's list (ticket 40): the cell, its name, where the cell writes it and at which size
			juce::Rectangle<float> cell;
			juce::String title;
			float titleX = 0;
			int titlePx = 12;
		};
		// Where a list's entries go: their box, a column's width and its entries, the black under them all
		struct SelectorLayout
		{
			juce::Rectangle<float> box, back;
			float column = 0;
			int rows = 8;
			juce::Rectangle<float> entry(int _i) const;
		};
		SelectorLayout selectorLayout() const;

		// A block's title line: a rule in its hue, its name; rank 0 a block, 1 the page's first, 2 one that matters less
		struct Block
		{
			float x, y, w;
			juce::String title, section;
			const ui::Hue* hue;
			int rank;
		};

		// Pixels a unit: the unit whole in the window, in its proportions, whatever size the host gives it (Live
		// sizes a window out of them as its frame is dragged)
		float scale() const
		{
			return std::min(static_cast<float>(getWidth()) / ui::UnitWidth,
				static_cast<float>(getHeight()) / ui::UnitHeight);
		}
		juce::Point<float> toMm(juce::Point<float> _px) const { return _px / scale(); }
		// A page's mm in pixels (the pages' frame, ui::PageDX and PageDY in), and the unit's
		juce::Rectangle<int> toPx(juce::Rectangle<float> _mm) const override;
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
		int addCell(ui::Cell _cell) override;
		ui::Hit cellHit(int _index);	// a cell's drag, double-click and cursor
		// The hit under _unit (the unit's mm), -1 for none
		int hitAt(juce::Point<float> _unit) const;
		void addHit(ui::Hit _hit) override
		{
			_hit.unit = m_buildingUnit;
			m_hits.push_back(std::move(_hit));
		}
		void watch(juce::Rectangle<float> _r, std::function<uint64_t()> _state) override;
		// PageHost: a page's own tools
		Processor& drumsProcessor() const override { return m_processor; }
		void pageChanged() override;
		void redraw() override { repaint(); }
		const ui::Press& press() const override { return m_press; }
		bool following() const override { return m_follow; }
		void follow(bool _on) override { m_follow = _on; }
		void chooseStep(const int _track, const int _step, const bool _on) override
		{
			if(_on)
				m_chosen.insert(_track * SeqSteps + _step);
			else
				m_chosen.erase(_track * SeqSteps + _step);
		}
		int lockSection(const int _parameter) const override { return m_trackPage.lockSection(_parameter); }
		void openTrack(int _track) override;
		void exportPatternMidi(int _pattern) override;
		void dragFileOut(const juce::File& _file) override
		{
			juce::DragAndDropContainer::performExternalDragDropOfFiles({_file.getFullPathName()}, false, this);
		}
		// PageHost's: the sample chosen in Browse, or dropped from it, where the editor sends it
		int pickingStep() const override { return m_pickStep; }
		bool pickingLayer() const override { return m_pickLayer; }
		void putSample(const SampleLibrary::Entry& _entry) override;
		int dropTrack() const override { return trackAt(unitOf(m_press.last)); }
		void dropSample(int _track, const SampleLibrary::Entry& _entry) override;
		void assign(int _lfo) override { m_assign = _lfo; }
		// The top bar, the column at the right and the Tracks under the screen, in the unit's frame
		void buildHardware();
		// The bar's words: the old page word _word (0-3) opens, the one that stands for the page shown; the old pages
		// under that word (Master and FX, Browse and Kits) with their place in the column, each word's area in mm
		Page pageOfWord(int _word) const;
		int wordOfPage() const;
		std::vector<std::pair<Page, int>> sidePages() const;
		// An old page's word under the word shown: its place (x, baseline, in the unit's mm), its box
		juce::Point<float> sidePagePlace(int _i) const;
		juce::Rectangle<float> sidePageBox(int _i) const;
		static juce::Rectangle<float> stepPageBox(int _page);
		juce::Rectangle<float> barBox(Bar _item) const;
		// HOST lit ("tempo_host"); the tempo the bar shows, the host's played then, else "tempo"
		bool hostTempo() const;
		double shownTempo() const;
		void buildMenu();
		void buildSelector();
		// A block: its title line, and a press anywhere in its _h mm gives it the focus
		void block(float _x, float _y, float _w, const juce::String& _section, const juce::String& _title,
			const ui::Hue& _hue, float _h = 68, int _rank = 0);

		// A cell's gestures
		void cellDown(const ui::Cell& _cell);
		// Ticket 31: a knob or a list moves up and right, down and left; _fine (Shift) a tenth as fast
		void cellDrag(const ui::Cell& _cell, juce::Point<float> _delta, bool _fine = false);
		// The normalised range a drag or the wheel moves a cell in: PITCH within its machine's bound, else all
		static std::pair<float, float> cellRange(const ui::Cell& _cell);
		void cellUp(const ui::Cell& _cell);
		bool lockable(const ui::Cell& _cell) const;
		bool sectionOff(const juce::String& _section) const;
		// What an LFO aims at to move a cell's parameter, None where it cannot (a cell off, a parameter no LFO reaches)
		LfoTarget lfoTargetOf(const ui::Cell& _cell) const;

		// Drawing
		void drawFrame(ui::Painter& _p);
		void drawPage(ui::Painter& _p);
		// _right in place of the pattern's name at the right (Seq: CHAIN n/m while a chain plays)
		void drawHeader(ui::Painter& _p, const juce::String& _title, const juce::String& _sub,
			const juce::String& _right = {});
		// The header's CPU, its last 44 mm: the processor's load in whole percent of the block's time, 0-100
		static constexpr float CpuWidth = 44;
		int cpuPercent() const;
		// The redesign's top bar: the page's title, then the pattern, the host's state and the CPU at the right
		void drawTop(ui::Painter& _p, const juce::String& _title) override;
		bool redesigned() const;
		int m_repainted = 0, m_layouts = 0;
		std::vector<juce::Rectangle<float>> m_repaintedAreas;	// the watched areas the last tick repainted, in mm
		juce::RectangleList<int> m_repaintedPixels;
		juce::RectangleList<int> m_toPaint;	// what the frames repainted since the last paint, in pixels
		void drawCell(ui::Painter& _p, const ui::Cell& _cell);
		void drawBlockTitle(ui::Painter& _p, const Block& _block);
		// A value a page lays out (TrackPage's, Master's) as a cell
		using SoundItem = ui::SoundItem;
		int addSoundCell(const SoundItem& _item, ui::Cell::Look _look, juce::Rectangle<float> _r, juce::Colour _accent,
			int _px = 64) override;
		void drawMenu(ui::Painter& _p);
		void drawSelector(ui::Painter& _p);
		void drawButton(ui::Painter& _p, float _x, float _y, float _w, float _h, const juce::String& _text, bool _on,
			bool _enabled = true);
		// Segments from _enabled on are greyed
		void drawSegments(ui::Painter& _p, float _x, float _y, float _w, const juce::StringArray& _items, int _on,
			const ui::Hue* _hue = nullptr, int _enabled = 1 << 30);

		// Values
		juce::RangedAudioParameter* trackParameter(const juce::String& _suffix, int _track = -1) const override;
		int choiceOf(const juce::String& _id) const override;
		static int choiceOf(const juce::RangedAudioParameter& _p) { return juce::roundToInt(_p.convertFrom0to1(_p.getValue())); }
		// The machine _track's Machine parameter chooses
		const Machine& trackMachine(int _track) const override;
		// _track's Machine 9, the Sampler's GRAIN (edDrumsVintage.h); and what its page follows, the grain, MODE and GRID
		int trackGrain(int _track) const override;
		vintage::SamplerPage samplerPage(int _track) const override;
		float valueOf(const juce::String& _id) const override;
		void setNormalised(juce::RangedAudioParameter& _p, float _value) override;
		void cellSet(const ui::Cell& _cell, float _normalised);
		// Ticket 29: a gesture on the master's compressor or drive turns Master on, which they need to be heard
		void wakeMaster(const juce::RangedAudioParameter& _p) override;
		bool lockOf(const ui::Cell& _cell, float& _normalised) const;
		void removeLocks(const ui::Cell& _cell);
		bool lockEdit() const
		{
			const auto first = m_chosen.lower_bound(m_track * SeqSteps);
			return m_page == Page::Track && first != m_chosen.end() && *first < (m_track + 1) * SeqSteps;
		}
		juce::String machineName(int _track) const override;
		// What Seq names a Track's parameter: its name after "T01 ", Machine 1-24 as the Track's machine names them
		juce::String lockName(const juce::RangedAudioParameter& _parameter) const override;

		// The sequencer, the pattern playing
		const Pattern& pattern() const override;
		void editPattern(const std::function<void(Pattern&)>& _edit) override;
		void toggleTrig(int _track, int _step) override;
		int trackLength(int _track) const;
		void toast(const juce::String& _text, bool _error = false) override;
		// PageHost's list: openSelector's, without its options
		void select(float _x, float _y, const juce::StringArray& _items, std::function<bool(int)> _current,
			std::function<void(int)> _choose) override;

		void openSelector(float _x, float _y, const juce::StringArray& _items, std::function<bool(int)> _current,
			std::function<void(int)> _choose, std::function<bool(int)> _disabled = {}, bool _stays = false,
			std::vector<juce::Colour> _swatches = {});
		void selectInPlace(const juce::String& _title, float _x, float _baseline, int _px,
			juce::Rectangle<float> _area) override;
		// The colours' list for Track _track, opened at _x, _y as openSelector's
		void chooseColour(int _track, float _x, float _y) override;
		// _track a sample slot, as Processor's: a Track's, or its layer's (Processor::layerSlot)
		void loadSample(int _track, const juce::File& _file);
		void loadSample(int _track, const SampleLibrary::Entry& _entry);
		void sampleLoaded(int _track);
		void chooseSample(int _track) override;
		// Step _step of a SAMPLE lane (_line SampleLock or SampleLayerLock): Browse chosen for it (pickStep); the
		// sample of _entry locked there
		void pickSample(int _step, int _line) override;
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
		// RENAME's field over a detail's large name
		void placeRename(juce::Rectangle<float> _mm);
		// Ticket 20, the LOCKER: ADD FOLDER (_copy false) or IMPORT PACK of a folder chosen, or dropped on Browse; the
		// toast of a walk ended; the card of the source chosen; RENAME's field opened on _text, _done given its text
		void chooseFolder(bool _copy) override;
		void startLocker(const juce::File& _folder, bool _copy);
		juce::String lockerSummary() const;
		void startRename(const juce::String& _text, std::function<void(const juce::String&)> _done);
		// PageHost's: the field placed over _mm, then opened
		void rename(juce::Rectangle<float> _mm, const juce::String& _text,
			std::function<void(const juce::String&)> _done) override;
		bool renaming() const override { return m_rename.isVisible(); }
		void endRename(bool _keep);
		// Ticket 19: a Track sound's name asked, then saved from the Track shown; one loaded on a Track; a file chosen
		// for a Kit's or a pattern's import (_save false) or export
		void saveTrackSound() override;
		void loadTrackSound(int _track, const juce::File& _file) override;
		void chooseFile(const juce::String& _title, const juce::String& _pattern, bool _save,
			std::function<void(const juce::File&)> _then) override;

		Processor& m_processor;
		// The bar's parameters, read every frame
		juce::RangedAudioParameter* const m_tempo = m_processor.parameter("tempo");
		juce::RangedAudioParameter* const m_tempoHost = m_processor.parameter("tempo_host");
		juce::RangedAudioParameter* const m_volume = m_processor.parameter("master_volume");
		Page m_page = Page::Track;
		int m_track = 0;
		bool m_menu = false;
		int m_assign = -1;
		TrackPage m_trackPage{*this};
		FxPage m_fx{*this};
		juce::String m_focus = "f";
		int m_stepPage = 0;
		bool m_follow = false;
		std::set<int> m_chosen;				// the steps chosen, Track * SeqSteps + step (stepChosen)
		int m_pickStep = -1;				// pickStep()
		int m_pickPattern = 0;				// ... its pattern
		int m_pickLine = SampleLock;		// ... and its lane
		bool m_pickLayer = false;			// Browse chosen for the sample of the Track shown's layer
		Page m_pressPage = Page::Track;		// the page the last press fell on
		uint32_t m_importsSeen = 0;			// the Processor's imports this editor told
		juce::TextEditor m_search, m_rename;
		std::function<void(const juce::String&)> m_renameDone;
		KitsPage m_kits{*this};
		BrowsePage m_browse{*this};
		juce::String m_toast;
		double m_toastUntil = 0;
		bool m_toastError = false;
		MasterPage m_master{*this};
		SeqPage m_seq{*this};
		// The eight in Page's order: the one shown is m_pages[m_page]
		PatternPage m_pattern{*this};
		MixPage m_mix{*this};
		const std::array<ScreenPage*, 8> m_pages{&m_trackPage, &m_seq, &m_master, &m_fx, &m_kits, &m_browse,
			&m_pattern, &m_mix};
		Selector m_selector;
		ui::Press m_press;
		juce::String m_key;
		// Each Track's parameters that layoutKey reads every frame, and NOTE, which laneSteps compares with
		struct KeyChoices
		{
			juce::RangedAudioParameter *machine, *lfo1Track, *lfo2Track, *fltType, *bandType, *ampMode, *lfo1Sync, *lfo2Sync,
				*note, *gapSync, *lfo1Target, *tune;
		};
		std::array<KeyChoices, 16> m_keyChoices{};
		bool m_stripDragOn = false;			// a drag over the strips adds steps, else takes them off
		int m_stripFrom = -1;
		std::vector<Block> m_blocks;
		std::vector<ui::Cell> m_cells;
		std::vector<ui::Hit> m_hits;
		std::vector<ui::Region> m_regions;
		std::array<float, 16> m_activity{};		// a Track's voice sounding, falling after
		bool m_buildingUnit = false;	// buildHardware's hits and regions are in the unit's frame
		std::unique_ptr<juce::FileChooser> m_chooser;
		// The display's frames tick the editor while it shows, at the display's rate; last, so that it stops first
		double m_lastFrame = 0;			// ms, when the last one came
		juce::VBlankAttachment m_frames{this, [this] { frame(); }};
		void frame();
	};
}
