#pragma once

#include <functional>

#include "edDrumsEditorPages.h"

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
		virtual int addSoundCell(const ui::SoundItem& _item, ui::Cell::Look _look, juce::Rectangle<float> _r,
			juce::Colour _accent, int _px = 64) = 0;
		virtual void watch(juce::Rectangle<float> _r, std::function<uint64_t()> _state) = 0;
		// A page's state changed by a click: the editor lays out again and repaints
		virtual void pageChanged() = 0;

		// The top bar with the page's title
		virtual void drawTop(ui::Painter& _p, const juce::String& _title) = 0;
		// An area in mm as the window's pixels, for tests
		virtual juce::Rectangle<int> toPx(juce::Rectangle<float> _mm) const = 0;
	};
}
