#pragma once

#include <functional>
#include <set>
#include <utility>
#include <vector>

#include "edDrumsEditorPages.h"
#include "edDrumsSampleLibrary.h"

// What a page of the screen is given by the editor that shows it (ticket 05 of .scratch/lockstep-archi): its tools, not
// the editor. A page keeps its own state, builds its cells and areas through these, and draws itself
namespace elektron::drums
{
	class Processor;

	namespace ui
	{
		// A value a page lays out: its parameter, its name, its drawing, whether shown and greyed
		struct SoundItem
		{
			juce::RangedAudioParameter* parameter = nullptr;
			juce::String name;
			Icon icon = Icon::Level;
			juce::String section;		// the cell's section: what greys it
			bool visible = true, off = false;
			bool dim = false;			// Tick and Line: in grey
			juce::StringArray labels;
			Cell::Format format = Cell::Format::Plain;
			int shift = 0;
			juce::RangedAudioParameter* tune = nullptr;	// PITCH's TUNE, which takes tuneTo as PITCH is touched
			int tuneTo = 0, tuneReference = 0;
			int bound = 0;				// PITCH: the semitones from C4 the machine plays at most, 0 none
		};

		// The press under way, in the page's mm: the hit pressed, where it went down and is now, whether it moved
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
	}

	struct Machine;
	class Pattern;
	namespace vintage
	{
		struct SamplerPage;
	}

	// What the editor asks of the page it shows, each of the six alike: what of its state the layout depends on
	// (always), what of the instrument it shows (while shown), its cells and areas, its drawing
	class ScreenPage
	{
	public:
		virtual ~ScreenPage() = default;

		virtual juce::String key() const = 0;
		virtual juce::String contentKey() const { return {}; }
		virtual void build() = 0;
		virtual void draw(ui::Painter& _p) = 0;
	};

	class PageHost
	{
	public:
		virtual ~PageHost() = default;

		virtual Processor& drumsProcessor() const = 0;
		// A parameter's choice by its ID, and its value from 0 to 1
		virtual int choiceOf(const juce::String& _id) const = 0;
		virtual float valueOf(const juce::String& _id) const = 0;

		// While a page builds: a click's area, a value's cell (its index), a region repainted when _state changes
		virtual void addHit(ui::Hit _hit) = 0;
		virtual int addCell(ui::Cell _cell) = 0;
		virtual int addSoundCell(const ui::SoundItem& _item, ui::Cell::Look _look, juce::Rectangle<float> _r,
			juce::Colour _accent, int _px = 64) = 0;
		virtual void watch(juce::Rectangle<float> _r, std::function<uint64_t()> _state) = 0;
		// A page's state changed by a click: the editor lays out again and repaints; what it draws changed alone
		virtual void pageChanged() = 0;
		virtual void redraw() = 0;
		// The press under way, which a drag reads
		virtual const ui::Press& press() const = 0;

		// The pattern playing, and an edit of it; a trig toggled; the steps' page shown under the screen (0 to 3),
		// whether it follows the step playing; a pattern written as a MIDI file the user chooses
		virtual const Pattern& pattern() const = 0;
		virtual void editPattern(const std::function<void(Pattern&)>& _edit) = 0;
		virtual void toggleTrig(int _track, int _step) = 0;
		virtual int stepPage() const = 0;
		virtual void showStepPage(int _page) = 0;
		virtual bool following() const = 0;
		virtual void follow(bool _on) = 0;
		// The steps chosen (GLOSSARY.md's pas choisis), one set for every page: the Track page locks its Track's share,
		// the Pattern page's STEP sets them all. Whether _track's step _step is one; one chosen or released
		virtual bool stepChosen(int _track, int _step) const = 0;
		virtual void chooseStep(int _track, int _step, bool _on) = 0;
		// Every step chosen, as (Track, step), in order
		virtual std::vector<std::pair<int, int>> chosenSteps() const = 0;
		// The section of the Track page a Track's parameter (by index) is a value of, -1 for none (TrackPage)
		virtual int lockSection(int _parameter) const = 0;
		// Track _track shown on the Track page
		virtual void openTrack(int _track) = 0;
		virtual void exportPatternMidi(int _pattern) = 0;
		// Drags _file out of the window, to the host or the desktop
		virtual void dragFileOut(const juce::File& _file) = 0;

		// The Track shown, and a Track's parameter by its ID's suffix (_track -1: the Track shown); a parameter set as
		// one host gesture; what _track's machine is called
		virtual int track() const = 0;
		virtual juce::RangedAudioParameter* trackParameter(const juce::String& _suffix, int _track) const = 0;
		virtual void setNormalised(juce::RangedAudioParameter& _p, float _value) = 0;
		virtual juce::String machineName(int _track) const = 0;
		// The machine _track plays; what Seq names a Track's parameter; the colours' list for _track at _x, _y
		virtual const Machine& trackMachine(int _track) const = 0;
		virtual juce::String lockName(const juce::RangedAudioParameter& _parameter) const = 0;
		virtual void chooseColour(int _track, float _x, float _y) = 0;
		// _track's Sampler grain (Machine 9) and what its page follows; a sample file chosen for slot _slot (a Track's,
		// or its layer's)
		virtual int trackGrain(int _track) const = 0;
		virtual vintage::SamplerPage samplerPage(int _track) const = 0;
		virtual void chooseSample(int _slot) = 0;
		// The Track page's view shown: a section's focus at its page, or the tiles
		virtual void showFocus(int _section, int _page) = 0;
		virtual void showTiles() = 0;
		// Whether _track's voice sounds, the light of its pad
		virtual bool sounding(int _track) const = 0;
		// The LFO whose ASSIGN is armed, -1 for none (Editor::assigning); armed or disarmed
		virtual int assigning() const = 0;
		virtual void assign(int _lfo) = 0;

		// A sample chosen in Browse: the Lock of the step that asks for one (pickingStep, -1 none), the sample of the
		// layer that asks (pickingLayer), else the Track shown's; a sample dropped on Track _track, which dropTrack
		// gives where the drag ended (-1 none): a Lock where it ended on a step's strip, else the Track's sample
		virtual void pickSample(int _step, int _line) = 0;
		virtual int pickingStep() const = 0;
		virtual bool pickingLayer() const = 0;
		virtual void putSample(const SampleLibrary::Entry& _entry) = 0;
		virtual int dropTrack() const = 0;
		virtual void dropSample(int _track, const SampleLibrary::Entry& _entry) = 0;
		// ADD FOLDER (_copy false) or IMPORT PACK: a folder chosen joins the Locker
		virtual void chooseFolder(bool _copy) = 0;

		// A message shown a moment in the screen's foot line, in red where something failed (ticket 40)
		virtual void toast(const juce::String& _text, bool _error = false) = 0;
		// A file chosen to read, or to write (_save), given to _then; nothing where the chooser is cancelled
		virtual void chooseFile(const juce::String& _title, const juce::String& _pattern, bool _save,
			std::function<void(const juce::File&)> _then) = 0;
		// A list of _items opened at _x, _y, _current marking an item, _choose given the one clicked
		virtual void select(float _x, float _y, const juce::StringArray& _items, std::function<bool(int)> _current,
			std::function<void(int)> _choose) = 0;
		// The list just opened takes the place of what it chooses (ticket 40): _title written in ink at _x, _baseline
		// as the page writes it, the entries under it from where the list was opened, the black over _area whole
		virtual void selectInPlace(const juce::String& _title, float _x, float _baseline, int _px,
			juce::Rectangle<float> _area) = 0;
		// The name field opened over _mm on _text, _done given the text kept; whether it shows
		virtual void rename(juce::Rectangle<float> _mm, const juce::String& _text,
			std::function<void(const juce::String&)> _done) = 0;
		virtual bool renaming() const = 0;
		// The Track shown's sound saved in the Library (its name asked); a sound of the Library loaded on _track
		virtual void saveTrackSound() = 0;
		virtual void loadTrackSound(int _track, const juce::File& _file) = 0;

		// Track _track shown; a gesture on the master's compressor or drive turns Master on, which they need to be
		// heard
		virtual void showTrack(int _track) = 0;
		virtual void wakeMaster(const juce::RangedAudioParameter& _p) = 0;

		// The top bar with the page's title
		virtual void drawTop(ui::Painter& _p, const juce::String& _title) = 0;
		// An area in mm as the window's pixels, for tests
		virtual juce::Rectangle<int> toPx(juce::Rectangle<float> _mm) const = 0;
	};
}
