#pragma once

#include <cstdint>
#include <vector>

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
	// A parameter's cell at _x, _y, _w wide, its hue and its section; the rest the cell's defaults
	inline ui::Cell cellOf(juce::RangedAudioParameter* _p, const juce::String& _name, const float _x, const float _y,
		const float _w, const ui::Hue& _hue, const juce::String& _section)
	{
		ui::Cell c;
		c.parameter = _p;
		c.name = _name;
		c.x = _x;
		c.y = _y;
		c.w = _w;
		c.hue = &_hue;
		c.section = _section;
		return c;
	}
	// What a region of parameters shows: their values, mixed
	inline uint64_t hashOf(const std::vector<juce::RangedAudioParameter*>& _ps)
	{
		uint64_t h = 0;
		for(const auto* p : _ps)
			if(p)
				h = ui::mixFloat(h, p->getValue());
		return h;
	}
	// A parameter's choice, its plain value rounded
	inline int choiceOf(const juce::RangedAudioParameter& _p)
	{
		return juce::roundToInt(_p.convertFrom0to1(_p.getValue()));
	}
	// A pattern's name, A01 to H16
	inline juce::String patternName(const int _index)
	{
		return juce::String::charToString(static_cast<juce::juce_wchar>('A' + _index / 16))
			+ juce::String(_index % 16 + 1).paddedLeft('0', 2);
	}
	// A section of Sound's colour (voice, layer, filter, amp, eq, drive, lfo 1, lfo 2, sends), which Seq's lanes take
	inline juce::Colour soundColour(const int _section)
	{
		static const juce::Colour c[]{ui::look::sky, ui::look::cyan, ui::look::orange, ui::look::red, ui::look::yellow,
			ui::look::magenta, ui::look::violet, juce::Colour(0xffFF6FB0), ui::look::green};
		return c[juce::jlimit(0, 8, _section)];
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
