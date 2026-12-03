#pragma once

#include <functional>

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
			bool foot = false;			// a list in words at a detail's foot, not in its grid
			juce::StringArray labels;
			Cell::Format format = Cell::Format::Plain;
			int shift = 0;
		};
	}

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

		// The Track shown, and a Track's parameter by its ID's suffix (_track -1: the Track shown); a parameter set as
		// one host gesture; what _track's machine is called
		virtual int track() const = 0;
		virtual juce::RangedAudioParameter* trackParameter(const juce::String& _suffix, int _track) const = 0;
		virtual void setNormalised(juce::RangedAudioParameter& _p, float _value) = 0;
		virtual juce::String machineName(int _track) const = 0;

		// A sample chosen in Browse: the Lock of the step that asks for one (pickingStep, -1 none), the sample of the
		// layer that asks (pickingLayer), else the Track shown's; a sample dropped on Track _track, which dropTrack
		// gives where the drag ended (-1 none): a Lock where it ended on a step's strip, else the Track's sample
		virtual int pickingStep() const = 0;
		virtual bool pickingLayer() const = 0;
		virtual void putSample(const SampleLibrary::Entry& _entry) = 0;
		virtual int dropTrack() const = 0;
		virtual void dropSample(int _track, const SampleLibrary::Entry& _entry) = 0;
		// ADD FOLDER (_copy false) or IMPORT PACK: a folder chosen joins the Locker
		virtual void chooseFolder(bool _copy) = 0;

		// A message shown a moment at the foot
		virtual void toast(const juce::String& _text) = 0;
		// A file chosen to read, or to write (_save), given to _then; nothing where the chooser is cancelled
		virtual void chooseFile(const juce::String& _title, const juce::String& _pattern, bool _save,
			std::function<void(const juce::File&)> _then) = 0;
		// A list of _items opened at _x, _y, _current marking an item, _choose given the one clicked
		virtual void select(float _x, float _y, const juce::StringArray& _items, std::function<bool(int)> _current,
			std::function<void(int)> _choose) = 0;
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
