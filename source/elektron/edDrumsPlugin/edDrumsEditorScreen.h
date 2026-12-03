#pragma once

#include <juce_graphics/juce_graphics.h>

#include "edDrumsEditorPages.h"

// What the screen's pages share, for the files that draw them (edDrumsEditorScreen.cpp and a page's own file):
// geometry and colours in the mockups' pixels. The editor's alone; nothing outside it includes this
namespace elektron::drums::screen
{
	// The foot's baseline, where a detail's words and its pages' dots sit
	inline constexpr float FootBase = 692 - 18;
	// Page _page of _pages' dot at the foot's right
	inline juce::Rectangle<float> pageDot(const int _page, const int _pages)
	{
		return {ui::sx(1382 - static_cast<float>(_pages - _page) * 22 + 4), ui::sy(FootBase - 14), 18.0f / 3,
			18.0f / 3};
	}
	// A word in sentence case: the host's names are in capitals, the redesign writes none
	inline juce::String sentence(const juce::String& _s)
	{
		const auto l = _s.toLowerCase();
		return l.isEmpty() ? l : l.substring(0, 1).toUpperCase() + l.substring(1);
	}
	// A Bank Slot's number as the pages write it, 01 to 64
	inline juce::String slotNumber(const int _slot)
	{
		return juce::String(_slot + 1).paddedLeft('0', 2);
	}
	// The outputs a Track or a send goes to
	inline juce::StringArray outputs()
	{
		juce::StringArray o{"MAIN"};
		for(int i = 1; i < 16; ++i)
			o.add("OUT " + juce::String(i));
		return o;
	}
	// The four returns' colours, Delay, Reverb, Chorus, Phaser: each file its own, as ui::look's
	static const juce::Colour ReturnColours[]{ui::look::blue, ui::look::green, ui::look::ink, ui::look::orange};
}
