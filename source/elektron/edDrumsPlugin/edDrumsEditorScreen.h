#pragma once

#include <cstdint>
#include <vector>

#include <juce_graphics/juce_graphics.h>

#include "edDrumsEditorPages.h"
#include "edDrumsEditorPageHost.h"
#include "edDrumsSequencer.h"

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
	// Whether a pattern holds anything: a trig or a Lock
	inline bool patternUsed(const Pattern& _p)
	{
		for(int t = 0; t < SeqTracks; ++t)
			for(int s = 0; s < SeqSteps; ++s)
				if(_p.step(t, s).trig || _p.step(t, s).lockCount)
					return true;
		return false;
	}
	// How many Tracks of a pattern hold a trig
	inline int tracksPlaying(const Pattern& _p)
	{
		int tracks = 0;
		for(int t = 0; t < SeqTracks; ++t)
			for(int s = 0; s < SeqSteps; ++s)
				if(_p.step(t, s).trig)
				{
					++tracks;
					break;
				}
		return tracks;
	}
	// The sequencer's chain, its entries in order
	inline std::vector<ChainEntry> chainOf(const Sequencer& _s)
	{
		std::vector<ChainEntry> c;
		for(int i = 0; i < _s.chainLength(); ++i)
			c.push_back(_s.chainEntry(i));
		return c;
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
	// The 65 conditions of spec 7 as the sequencer has them: Always, 22 probabilities, the 8 states, the A:B cycles
	struct ConditionList
	{
		std::vector<Condition> conditions;
		juce::StringArray names;
		ConditionList()
		{
			conditions.push_back({});
			names.add("ALWAYS");
			for(const int p : {99, 98, 96, 94, 91, 87, 81, 75, 67, 59, 50, 41, 33, 25, 19, 13, 9, 6, 4, 3, 1})
			{
				conditions.push_back({ConditionKind::Probability, static_cast<uint8_t>(p), 0});
				names.add(juce::String(p) + " %");
			}
			const std::pair<ConditionKind, const char*> states[]{{ConditionKind::Fill, "FILL"},
				{ConditionKind::NotFill, "NOT FILL"}, {ConditionKind::Pre, "PRE"},
				{ConditionKind::NotPre, "NOT PRE"},
				{ConditionKind::Nei, "NEI"}, {ConditionKind::NotNei, "NOT NEI"}, {ConditionKind::First, "1ST"},
				{ConditionKind::NotFirst, "NOT 1ST"}};
			for(const auto& s : states)
			{
				conditions.push_back({s.first, 0, 0});
				names.add(s.second);
			}
			for(int b = 2; b <= 8; ++b)
				for(int a = 1; a <= b; ++a)
				{
					conditions.push_back({ConditionKind::Ratio, static_cast<uint8_t>(a), static_cast<uint8_t>(b)});
					names.add(juce::String(a) + ":" + juce::String(b));
				}
		}
		int indexOf(const Condition& _c) const
		{
			for(size_t i = 0; i < conditions.size(); ++i)
				if(conditions[i].kind == _c.kind && conditions[i].a == _c.a && conditions[i].b == _c.b)
					return static_cast<int>(i);
			return 0;
		}
	};
	inline const ConditionList& conditionList()
	{
		static const ConditionList list;
		return list;
	}
	// The 16 Tracks' pads (the v25 mockup's trackPad()), on the steps' columns: 68 high from 760, in the pages' mm.
	// The Track page's and the Library's
	juce::Rectangle<float> padBox(int _track);
	// The pad under _page (the pages' mm), -1 none
	int padAt(juce::Point<float> _page);
	// What Track _track holds, as its pad says it: its sample, else its machine's family
	juce::String holdsOf(const PageHost& _host, int _track);
	// Track _track's pad: a frame (in ink where _aimed); its colour on top, full for the Track selected; its number
	// and its light, lit while its voice sounds; its machine; what it holds (_holds in ink in its place where given)
	void drawPad(ui::Painter& _p, const PageHost& _host, int _track, bool _aimed, const juce::String& _holds = {});
	// A send effect's values in their order (0 delay, 1 reverb, 2 chorus, 3 phaser): its type's shown, the others
	// hidden (FX and Mix)
	std::vector<ui::SoundItem> effectValues(const PageHost& _host, int _effect);
	// The sections whose values _track's step _step of _p locks, a bit each (1 << section), as _host places them
	uint32_t lockedSections(const Pattern& _p, int _track, int _step, const PageHost& _host);
	// _text cut to _w mm at _px (the v25 mockup's pixels)
	inline juce::String fit(juce::String _text, const float _px, const float _w, const int _weight = 500)
	{
		while(_text.isNotEmpty() && ui::Painter::widthV25(_text, _px, _weight) > _w)
			_text = _text.dropLastCharacters(1);
		return _text;
	}
	// A section of the Track page's colour, its family's (v25's Family): the source (voice, layer), the shaping
	// (filter, amp, EQ), the colour (drive, sends), the movement (the LFOs)
	inline juce::Colour familyColour(const int _section)
	{
		switch(_section)
		{
		case 0: case 1: return ui::look::blue;
		case 2: case 3: case 4: return ui::look::orange;
		case 5: case 8: return ui::look::magenta;
		default: return ui::look::violet;
		}
	}
	// The four returns' colours, Delay, Reverb, Chorus, Phaser: each file its own, as ui::look's
	static const juce::Colour ReturnColours[]{ui::look::blue, ui::look::green, ui::look::ink, ui::look::orange};
}
