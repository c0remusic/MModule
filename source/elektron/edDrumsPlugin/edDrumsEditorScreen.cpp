#include "edDrumsEditor.h"

#include <cstring>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"

// The screen: what the pages share (a cell, a block, the top bar, the name field, the list), and the Menu panel and
// the selector over them; Sound, Seq, Master, FX, Kits and Browse each draw from a file of their own.
// Positions in mm from t_assets/t.js (menuPanel(), outMenu())
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	namespace
	{
		constexpr float SG = cx(2), SC = (22 * Col - 4 + 1.2f) / 16;	// Seq's 16 columns
		const juce::Colour beatA{0xff191B1D}, beatB{0xff111315};
		juce::Colour beat(const int _i) { return (_i / 4) % 2 == 0 ? beatA : beatB; }

		// _text cut to _width mm
		juce::String fitted(const Painter& _p, juce::String _text, const float _cap, const float _width,
			const int _weight = 500)
		{
			while(_text.isNotEmpty() && _p.textWidth(_text, _cap, _weight) > _width)
				_text = _text.dropLastCharacters(1);
			return _text;
		}

		// A cell's value at 4 mm, smaller down to 3 mm where it would run into the next cell ("BUCKET BRIGADE")
		float valueCap(const Painter& _p, const juce::String& _text, const float _cellWidth)
		{
			float cap = 4;
			while(cap > 3 && _p.textWidth(_text, cap, 600) > _cellWidth - 2)
				cap -= 0.2f;
			return cap;
		}

		// A level line dashed in steps of 1.2 mm, its dashes a list of rectangles: a dashed stroke or a path of them costs
		// some 0.6 ms a line, the list 0.02
		void dashed(const Painter& _p, const float _x0, const float _x1, const float _y, const juce::Colour _colour,
			const float _width)
		{
			juce::RectangleList<float> d;
			for(float x = _x0; x < _x1; x += 2.4f)
				d.addWithoutMerging({x, _y - _width / 2, std::min(1.2f, _x1 - x), _width});
			_p.g.setColour(_colour);
			_p.g.fillRectList(d);
		}

		// A selector's entry as the redesign writes it: a label in capitals (OFF, LOWPASS 4) in lower case; a name in
		// mixed case and a code of one letter (T1, a Choke's Track) as they are
		juce::String selectorText(const juce::String& _item)
		{
			int letters = 0;
			for(const auto c : _item)
				letters += juce::CharacterFunctions::isLetter(c) ? 1 : 0;
			return letters < 2 || _item != _item.toUpperCase() ? _item : _item.toLowerCase();
		}
	}

	// ---- shared pieces ----

	void Editor::block(const float _x, const float _y, const float _w, const juce::String& _section,
		const juce::String& _title, const Hue& _hue, const float _h, const int _rank)
	{
		m_blocks.push_back({_x, _y, _w, _title, _section, &_hue, _rank});
		Hit focus;
		focus.r = {_x, _y, _w - 1, _h};
		focus.press = [this, _section] { m_focus = _section; };
		focus.cursor = juce::MouseCursor::NormalCursor;
		addHit(std::move(focus));
	}

	void Editor::drawBlockTitle(Painter& _p, const Block& _b)
	{
		const bool focus = _b.section == m_focus;
		const bool off = sectionOff(_b.section);
		// Rank 1, the page's first block: a full rule, its name at 4.0 mm; rank 2, a block that matters less: a thin rule,
		// its name at 2.8 in grey (u.js blockTitle)
		const float rule = focus ? 1.0f : _b.rank == 1 ? 0.8f : _b.rank == 2 ? 0.25f : 0.4f;
		_p.rect(_b.x + 2, _b.y, _b.w - 6, rule, focus || _b.rank == 1 ? _b.hue->c[0] : off ? colour::faint : _b.hue->c[1]);
		_p.text(_b.x + 2, _b.y + 6.2f, _b.title, _b.rank == 1 ? 4.0f : _b.rank == 2 ? 2.8f : 3.2f, off ? colour::dim
			: _b.rank == 2 ? colour::mid : _b.hue->c[4], 600);
	}

	void Editor::drawHeader(Painter& _p, const juce::String& _title, const juce::String& _sub, const juce::String& _right)
	{
		const float x = ScreenX + 4, y = ScreenY + 7.4f;
		_p.text(x, y, _title, 4, colour::ink, 600);
		if(_sub.isNotEmpty())
			_p.text(x + static_cast<float>(_title.length()) * 2.6f + 6, y, _sub, 2.8f, colour::mid);
		_p.text(ScreenX + ScreenW - CpuWidth - 36, y, _right.isNotEmpty() ? _right : patternName(m_processor.currentPattern()),
			2.8f, colour::mid, 500, Align::Right);
		bool playing = false;
		for(int t = 0; t < 16; ++t)
			playing = playing || m_processor.playingStep(t) >= 0;
		// The host's state, then the CPU last, as t.js header() lays them out from bx
		const float bx = ScreenX + ScreenW - CpuWidth, bw = 30;
		_p.text(bx - 31, y, "HOST", 2.8f, playing ? hue::t.c[4] : colour::mid);
		_p.text(bx - 4, y, playing ? "PLAYING" : "STOPPED", 2.8f, playing ? hue::t.c[4] : colour::mid, 500, Align::Right);
		// A share of one core, its mark at 15 %, amber above it, red above 25 % (spec section 10)
		const int cpu = cpuPercent();
		const auto colour = cpu > 25 ? colour::meterRed : cpu > 15 ? colour::meterAmber : colour::meterGreen;
		_p.text(bx, y, "CPU", 2.8f, colour::mid);
		_p.rect(bx + 8, y - 2.6f, bw - 4, 2.4f, colour::button, 0.4f);
		if(cpu > 0)
			_p.rect(bx + 8, y - 2.6f, (bw - 4) * static_cast<float>(cpu) / 100, 2.4f, colour, 0.4f);
		_p.rect(bx + 8 + (bw - 4) * 0.15f - 0.15f, y - 3.4f, 0.3f, 4, colour::ink);
		_p.text(ScreenX + ScreenW - 4, y, juce::String(cpu) + " %", 2.8f, colour::ink, 600, Align::Right);
	}

	int Editor::cpuPercent() const
	{
		return juce::jlimit(0, 100, juce::roundToInt(100 * m_processor.cpuLoad()));
	}

	void Editor::drawButton(Painter& _p, const float _x, const float _y, const float _w, const float _h,
		const juce::String& _text, const bool _on, const bool _enabled)
	{
		_p.rect(_x, _y, _w, _h, _on ? hue::t.c[3] : colour::button, 0.8f);
		_p.text(_x + _w / 2, _y + _h / 2 + 1.5f, _text, 3, !_enabled ? juce::Colour(0xff4E4E4C) : _on ? hue::t.c[4]
			: colour::mid, _on ? 600 : 500, Align::Centre);
	}

	void Editor::drawSegments(Painter& _p, const float _x, const float _y, const float _w,
		const juce::StringArray& _items, const int _on, const Hue* _hue, const int _enabled)
	{
		const float h = 6;
		_p.rect(_x, _y, _w * static_cast<float>(_items.size()), h, colour::button, 0.8f);
		if(_on >= 0)
			_p.rect(_x + static_cast<float>(_on) * _w, _y, _w, h, _hue ? _hue->c[3] : hue::t.c[3], 0.8f);
		for(int i = 0; i < _items.size(); ++i)
			_p.text(_x + (static_cast<float>(i) + 0.5f) * _w, _y + h / 2 + 1.5f, _items[i], 3.2f,
				i == _on ? (_hue ? _hue->c[4] : hue::t.c[4]) : i >= _enabled ? colour::dim : colour::mid, i == _on ? 600 : 500,
				Align::Centre);
	}

	uint32_t screen::lockedSections(const Pattern& _p, const int _track, const int _step, const PageHost& _host)
	{
		const auto* locks = _p.locks(_track, _step);
		uint32_t sections = 0;
		for(int i = 0; locks && i < _p.step(_track, _step).lockCount; ++i)
			if(const int s = _host.lockSection(locks[i].parameter); s >= 0)
				sections |= 1u << s;
		return sections;
	}

	void Editor::drawCell(Painter& _p, const Cell& _c)
	{
		if(!_c.visible)
			return;
		const bool off = _c.off || !_c.parameter || sectionOff(_c.section);
		float value = _c.normalised();
		const bool locked = lockOf(_c, value);
		const auto& h = *_c.hue;
		const auto text = _c.valueText(value);
		// ASSIGN armed: the names its LFO can aim at in the LFO's colour
		const bool aim = m_assign >= 0 && m_page == Page::Track && lfoTargetOf(_c) != LfoTarget::None;
		switch(_c.look)
		{
		case Look::Field:
			_p.text(_c.x, _c.y, _c.name, 2.8f, colour::mid);
			_p.text(_c.x + _p.textWidth(_c.name, 2.8f) + 2, _c.y, text, 2.8f, off ? colour::dim : colour::ink, 600);
			return;
		case Look::Title:
			_p.text(_c.x, _c.y + 6.2f, text, 2.8f, h.c[4], 500, Align::Right);
			return;
		case Look::Button:
			drawButton(_p, _c.x, _c.y, _c.w, _c.h, _c.name, _c.index() != 0);
			return;
		case Look::Segments:
		{
			juce::StringArray items = _c.labels;
			int on = _c.index();
			if(_c.reversed)
			{
				items = {_c.labels[1], _c.labels[0]};
				on = 1 - on;
			}
			drawSegments(_p, _c.x, _c.y, _c.w / static_cast<float>(items.size()), items, on);
			return;
		}
		case Look::Fader:
		{
			// The level's tick across the meter, a short upright through its middle (the redesign's Master)
			const float y = _c.y + _c.h * (1 - value), m = _c.x + _c.w / 2;
			_p.rect(_c.x + _c.w * 0.12f, y - 0.5f, _c.w * 0.76f, 1, look::ink);
			_p.rect(m - 0.33f, y - 1.8f, 0.67f, 3.6f, look::ink);
			return;
		}
		case Look::Small:
			// An output: Main in grey, any other in ink
			_p.text(_c.x + _c.w / 2, _c.y + 4, text, Px{12}, _c.index() == 0 ? look::mid : look::ink,
				_c.index() == 0 ? 500 : 600, Align::Centre);
			return;
		case Look::Encoder:
		{
			// The value's unit under it: the text after its last space, where that holds no digit
			juce::String number = text, unit;
			const int space = text.lastIndexOfChar(' ');
			if(space > 0 && !text.substring(space + 1).containsAnyOf("0123456789"))
			{
				number = text.substring(0, space);
				unit = text.substring(space + 1);
			}
			const auto c = off ? look::low : locked ? colour::lock : _c.accent;
			const float cx = _c.x + _c.w / 2, cy = _c.y + look::Encoder / 2;
			const bool bipolar = _c.format == Format::Pan
				|| (_c.parameter && _c.parameter->getNormalisableRange().start < 0);
			_p.encoder(cx, cy, value, bipolar, number, unit, c);
			_p.text(cx, cy + look::Encoder / 2 + 1.2f + Painter::capOf(Px{12}),
				_c.name, Px{12}, look::mid, 500, Align::Centre);
			return;
		}
		case Look::Words:
			_p.words(_c.x, _c.y + Painter::capOf(Px{16}), wordsOf(_c), _c.index(), Px{16}, _c.accent, WordGap);
			return;
		case Look::Level:
			// The level's tick across the meter, upright (the v17 grammar's Master)
			_p.rect(_c.x + _c.w * value - 0.33f, _c.y, 0.67f, _c.h, look::ink);
			return;
		case Look::Thin:
		{
			juce::String number = text, unit;
			const int space = text.lastIndexOfChar(' ');
			if(space > 0 && !text.substring(space + 1).containsAnyOf("0123456789"))
			{
				number = text.substring(0, space);
				unit = text.substring(space + 1);
			}
			// A word in lower case (the redesign writes no capitals): OFF reads off
			if(!number.containsAnyOf("0123456789"))
				number = number.toLowerCase();
			const auto c = off ? look::low : locked ? colour::lock : _c.accent;
			const auto nameColour = aim ? (m_assign ? soundColour(7) : soundColour(6)) : look::mid;
			// With its drawing (a detail's grid of eight): the drawing 44 px, the name 14 px at 60, the numerals at 58;
			// without (a panel's values): the name 12 px, the numerals 1.25 of their size under it
			if(_c.icon != Icon::None)
			{
				_p.icon(_c.icon, _c.x, _c.y, 44.0f / 3, value, c);
				_p.text(_c.x + 20, _c.y + 16.0f / 3, _c.name, Px{14}, nameColour);
				_p.value(_c.x + 58.0f / 3, _c.y + static_cast<float>(28 + _c.px) / 3, number, unit, Px{_c.px}, c,
					Px{16});
			}
			else
			{
				_p.text(_c.x, _c.y + 4, _c.name, Px{12}, nameColour);
				_p.value(_c.x, _c.y + 4 + static_cast<float>(_c.px) * 1.25f / 3, number, unit, Px{_c.px}, c);
			}
			return;
		}
		case Look::Row:
		{
			// An overview row's value (v17-sound.html rows): its drawing 34 px, its name 12 px and its value 16 px at
			// 44; a word in lower case, its unit as it is
			auto shown = text;
			const int space = text.lastIndexOfChar(' ');
			const auto number = space > 0 && !text.substring(space + 1).containsAnyOf("0123456789")
				? text.substring(0, space) : text;
			if(!number.containsAnyOf("0123456789"))
				shown = number.toLowerCase() + text.substring(number.length());
			_p.icon(_c.icon, _c.x, _c.y, 34.0f / 3, value, off ? look::low : locked ? colour::lock : _c.accent);
			_p.text(_c.x + 44.0f / 3, _c.y + 14.0f / 3, _c.name, Px{12},
				aim ? (m_assign ? soundColour(7) : soundColour(6)) : look::mid);
			_p.text(_c.x + 44.0f / 3, _c.y + 36.0f / 3, shown, Px{16}, off ? look::low : locked ? colour::lock
				: look::ink);
			return;
		}
		case Look::Name:
			_p.text(_c.x, _c.y + Painter::capOf(Px{16}), sentence(text), Px{16}, look::ink, 600);
			return;
		case Look::Value:
		{
			// A tile's value (v25 valueCell): its name at 14 (in the LFO's colour where ASSIGN can aim it, red where
			// the steps edited lock it, light red where they could), its number at 26, a word in capitals in lower case
			// (not a note, a unit or 12 BIT); under it a gauge of its place in its range in the accent, from the middle
			// for a value either side of zero
			const float x = _c.x + v25(6);
			const bool edit = lockEdit() && lockable(_c) && !off;
			_p.textV25(x, _c.y + v25(18), _c.name, 14, locked ? colour::lock : aim ? look::violet
				: edit ? colour::lockLight : off ? look::low : look::mid);
			const bool word = !text.containsAnyOf("0123456789") && text == text.toUpperCase();
			_p.textV25(x, _c.y + v25(46), word ? text.toLowerCase() : text, 26,
				locked ? colour::lock : off ? look::low : look::ink);
			if(_c.isList() || !_c.parameter)
				return;
			const float w = v25(104), y = _c.y + v25(54);	// a column of 116 less 12
			const bool bipolar = _c.format == Format::Pan || _c.parameter->getNormalisableRange().start < 0;
			const float from = bipolar ? 0.5f : 0.0f, a = std::min(from, value), b = std::max(from, value);
			_p.rect(x, y, w, v25(2), juce::Colour(0xff1E1E1D));	// the gauge's ground
			_p.rect(x + a * w, y, std::max(v25(2), (b - a) * w), v25(2), locked ? colour::lock : off ? look::low
				: _c.accent);
			return;
		}
		case Look::Tick:
		{
			// A Mix row's level (v25 mixRows): its tick across the meter the page draws, its number after it
			const float x = _c.x + v25(6), w = _c.w - v25(72);
			_p.rect(x + value * w - v25(1), _c.y + v25(4), v25(2), v25(18), _c.dim ? juce::Colour(0xff5A5A58)
				: locked ? colour::lock : look::ink);
			_p.textV25(x + w + v25(12), _c.y + v25(18), text, 15, _c.dim ? look::mid : look::ink, 600);
			return;
		}
		case Look::Line:
		{
			// A value on a Mix row (v25 mixValue's row): its number at px, its gauge 5 px under it, from the middle
			// for a value either side of zero
			const float x = _c.x + v25(6), base = _c.y + v25(18), w = _c.w - v25(24);
			if(!_c.parameter)
				return;
			const bool bipolar = _c.format == Format::Pan || _c.parameter->getNormalisableRange().start < 0;
			// Grey where its Track does not sound, or at nothing (a send at 0)
			_p.textV25(x, base, text, static_cast<float>(_c.px), locked ? colour::lock : _c.dim || (!bipolar
				&& value <= 0) ? look::mid : look::ink, 600);
			const float from = bipolar ? 0.5f : 0.0f, a = std::min(from, value), b = std::max(from, value);
			_p.rect(x, base + v25(5), w, v25(2), juce::Colour(0xff1E1E1D));
			_p.rect(x + a * w, base + v25(5), std::max(v25(2), (b - a) * w), v25(2), locked ? colour::lock
				: _c.accent);
			return;
		}
		case Look::Choice:
		case Look::Kind:
		{
			// A list on a tile's line: its name, then its word in lower case; a kind's word alone, in the accent
			// (grey where it is off). Their text in the middle of their box
			const float px = static_cast<float>(_c.px), base = _c.y + _c.h / 2 + v25Cap(px) / 2;
			const auto word = text.toLowerCase();
			if(_c.look == Look::Kind)
			{
				_p.textV25(_c.x, base, word, px, locked ? colour::lock : word == "off" ? look::low : _c.accent);
				return;
			}
			_p.textV25(_c.x, base, _c.name, px, aim ? look::violet : off ? look::low : look::mid);
			_p.textV25(_c.x + Painter::widthV25(_c.name, px) + choiceGap(px), base, word, px,
				locked ? colour::lock : off ? look::low : look::ink, 600);
			return;
		}
		case Look::Cell:
		case Look::Plain:
			break;
		}
		const bool edit = lockEdit() && lockable(_c) && !off;
		_p.text(_c.x, _c.y + 3.3f, _c.name, 3.2f, locked ? colour::lock : aim ? (m_assign ? hue::m : hue::y).c[0]
			: edit ? colour::lockLight : off ? colour::dim : colour::mid);
		_p.text(_c.x, _c.y + 10, text, valueCap(_p, text, _c.w), locked ? colour::lock : off ? colour::dim : colour::ink, 600);
		if(_c.isList())
		{
			if(locked)
				_p.text(_c.x + _c.w - 2.5f, _c.y + 3.3f, _c.valueText(_c.normalised()), 2.6f, colour::base, 500,
					Align::Right);
			return;
		}
		if(_c.look == Look::Plain)
			return;
		const float w = _c.w - 4;
		_p.rect(_c.x, _c.y + 12, w, 0.55f, off ? colour::unlit : h.c[1]);
		_p.rect(_c.x, _c.y + 12, w * value, 0.55f, off ? colour::dim : locked ? juce::Colour(0xff8E2A22) : h.c[0]);
		if(locked)
		{
			_p.rect(_c.x + w * _c.normalised() - 0.2f, _c.y + 11.2f, 0.4f, 2.2f, colour::base);
			_p.text(_c.x + _c.w - 4, _c.y + 10, _c.valueText(_c.normalised()), 3.2f, colour::base, 500, Align::Right);
			_p.rect(_c.x + w * value - 0.45f, _c.y + 10.9f, 0.9f, 2.8f, colour::lock);
		}
		else if(_c.parameter)
			_p.rect(_c.x + w * value - 0.25f, _c.y + 11.3f, 0.5f, 2, off ? colour::dim : h.c[4]);
	}

	juce::Rectangle<float> screen::padBox(const int _track)
	{
		constexpr float PadY = 760, PadH = 68, PadW = (1568.0f - 15 * 8) / 16;
		return {v25(16 + static_cast<float>(_track) * (PadW + 8)) - PageDX, v25(PadY) - PageDY, v25(PadW), v25(PadH)};
	}

	int screen::padAt(const juce::Point<float> _page)
	{
		for(int k = 0; k < 16; ++k)
			if(padBox(k).contains(_page))
				return k;
		return -1;
	}

	juce::String screen::holdsOf(const PageHost& _host, const int _track)
	{
		const auto& machine = _host.trackMachine(_track);
		if(machine == Sampler)
			return _host.drumsProcessor().sampleName(_track);
		const char* family = names::family(machine);
		return family ? juce::String(family).toLowerCase() : juce::String();
	}

	void screen::drawPad(Painter& _p, const PageHost& _host, const int _track, const bool _aimed,
		const juce::String& _holds)
	{
		const auto b = padBox(_track);
		if(_p.misses(b))
			return;
		const juce::Colour off{0xff2A2A28}, dim{0xff767672};
		const bool selected = _track == _host.track();
		if(_aimed)
			_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, v25(3), v25(2));
		else
			_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), off, v25(3), v25(1));
		_p.rect(b.getX(), b.getY(), b.getWidth(), v25(3),
			trackHue(_host.drumsProcessor().trackColour(_track)).c[0].withAlpha(selected || _aimed ? 1.0f : 0.45f));
		_p.textV25(b.getX() + v25(8), b.getY() + v25(22), juce::String(_track + 1), 14,
			selected ? look::ink : look::mid, 600);
		_p.rect(b.getRight() - v25(15), b.getY() + v25(12), v25(7), v25(7), _host.sounding(_track) ? look::ink : off,
			v25(3.5f));
		const float w = b.getWidth() - v25(14);
		_p.textV25(b.getX() + v25(8), b.getY() + v25(42), fit(sentence(_host.machineName(_track)), 12, w), 12,
			selected ? look::ink : look::mid);
		const auto holds = _holds.isNotEmpty() ? _holds : holdsOf(_host, _track);
		_p.textV25(b.getX() + v25(8), b.getY() + v25(60), fit(holds, 12, w, _holds.isNotEmpty() ? 600 : 500), 12,
			_holds.isNotEmpty() ? look::ink : dim, _holds.isNotEmpty() ? 600 : 500);
	}

	int Editor::addSoundCell(const SoundItem& _item, const Look _look, const juce::Rectangle<float> _r,
		const juce::Colour _accent, const int _px)
	{
		Cell c = cellOf(_item.parameter, _item.name, _r.getX(), _r.getY(), _r.getWidth(), hue::k, _item.section);
		c.h = _r.getHeight();
		c.look = _look;
		c.accent = _accent;
		c.icon = _item.icon;
		c.px = _px;
		c.visible = _item.visible;
		c.off = _item.off;
		c.dim = _item.dim;
		c.labels = _item.labels;
		c.format = _item.format;
		c.shift = _item.shift;
		c.tune = _item.tune;
		c.tuneTo = _item.tuneTo;
		c.tuneReference = _item.tuneReference;
		c.bound = _item.bound;
		return addCell(c);
	}

	bool Editor::redesigned() const
	{
		// The pages moved to the redesign (.scratch/lockstep-redesign), drawn on a black screen; the v25 pages draw on
		// the window's black, which leaves the bar's words over it (tickets 07 and 08 of .scratch/lockstep-v25)
		return m_page == Page::Track || m_page == Page::Seq;
	}

	void Editor::drawPage(Painter& _p)
	{
		if(redesigned())
			_p.rect(ScreenX, ScreenY, ScreenW, ScreenH, look::black);
		for(const auto& b : m_blocks)
			drawBlockTitle(_p, b);
		m_pages[static_cast<size_t>(m_page)]->draw(_p);
		// The Menu panel's own cells after the panel, which covers the page's
		for(const auto& c : m_cells)
			if(c.section != "menu")
				drawCell(_p, c);
	}

	LfoTarget Editor::lfoTargetOf(const Cell& _cell) const
	{
		if(!_cell.parameter || _cell.off || sectionOff(_cell.section))
			return LfoTarget::None;
		// A Track's parameter: "tNN_" before its suffix
		const auto id = _cell.parameter->getParameterID();
		if(id.length() < 5 || id[0] != 't' || id[3] != '_')
			return LfoTarget::None;
		const int track = id.substring(1, 3).getIntValue() - 1;
		const auto s = id.substring(4);
		if(s[0] == 'm' && s.length() > 1 && s.substring(1).containsOnly("0123456789"))
		{
			const int n = s.substring(1).getIntValue();
			return n >= 1 && n <= 24 ? machineTarget(n - 1) : LfoTarget::None;
		}
		static const std::pair<const char*, LfoTarget> fixed[] = {{"level", LfoTarget::Level}, {"pan", LfoTarget::Pan},
			{"drv1_amount", LfoTarget::DriveA}, {"drv2_amount", LfoTarget::DriveB}, {"flt_freq", LfoTarget::Frequency},
			{"flt_res", LfoTarget::Resonance}, {"flt_width", LfoTarget::Width}, {"fenv_depth", LfoTarget::EnvelopeDepth}};
		for(const auto& [suffix, target] : fixed)
			if(s == suffix)
				return target;
		// The layer's values but ON and KEY TRACK, in LayerValue's order from TUNE
		for(int v = parameters::LayerTune; v <= parameters::LayerOffset; ++v)
			if(s == parameters::layerSpecs[static_cast<size_t>(v)].id)
				return static_cast<LfoTarget>(static_cast<int>(LfoTarget::LayerTune) + v - parameters::LayerTune);
		// The band's A and B as Chain::setBand reads them: BASE and WIDTH, EQF and EQG, 3 BAND's low and middle gains
		const int type = choiceOf(*trackParameter("band_type", track));
		const bool threeBand = type == static_cast<int>(BandType::ThreeBand);
		if(s == (threeBand ? "band_2" : "band_1"))
			return LfoTarget::BandA;
		if(s == (threeBand ? "band_4" : "band_2"))
			return LfoTarget::BandB;
		return LfoTarget::None;
	}

	// ---- the top bar, every page's ----

	void Editor::drawTop(Painter& _p, const juce::String& _title)
	{
		// The v17 header: the page's name at 20 px, the state at the right in 12 px
		const float base = sy(32);
		_p.text(sx(16), base, _title, Px{20}, look::ink, 600);
		bool playing = false;
		for(int t = 0; t < 16; ++t)
			playing = playing || m_processor.playingStep(t) >= 0;
		// From the right: CPU, the host's state, the pattern, each a grey label and its value in ink, each value in a
		// slot as wide as its widest so that a value changing never moves the others
		float x = sx(1398 - 16);
		const auto pair = [&](const juce::String& _label, const juce::String& _value, const juce::String& _widest)
		{
			x -= std::max(Painter::textWidth(_value, Px{12}, 600), Painter::textWidth(_widest, Px{12}, 600));
			_p.text(x, sy(31), _value, Px{12}, look::ink, 600);
			if(_label.isNotEmpty())
			{
				x -= Painter::textWidth(_label, Px{12}) + 1;
				_p.text(x, sy(31), _label, Px{12}, look::mid);
			}
			x -= 3;
		};
		pair("CPU", juce::String(cpuPercent()) + " %", "100 %");
		pair("Host", playing ? "playing" : "stopped", "stopped");
		pair({}, patternName(m_processor.currentPattern()), "H16");
	}

	// ---- what pages share: the name field, the list; the selector's areas for tests ----

	void Editor::rename(const juce::Rectangle<float> _mm, const juce::String& _text,
		std::function<void(const juce::String&)> _done)
	{
		placeRename(_mm);
		startRename(_text, std::move(_done));
	}

	void Editor::select(const float _x, const float _y, const juce::StringArray& _items,
		std::function<bool(int)> _current, std::function<void(int)> _choose)
	{
		openSelector(_x, _y, _items, std::move(_current), std::move(_choose));
	}

	void Editor::placeRename(const juce::Rectangle<float> _mm)
	{
		m_rename.setBounds(toPx(_mm));
		auto font = Painter::fontPx(Px{40}, 500);
		font.setHeight(font.getHeight() * scale());
		m_rename.applyFontToAllText(font, true);
	}

	juce::Rectangle<int> Editor::selectorItemArea(const int _item) const
	{
		return toPx(selectorLayout().entry(_item));
	}

	namespace
	{
		// The Menu's first row, and SIZE's field on it
		constexpr float MenuRow = 178.2f;
		const juce::Rectangle<float> MenuSize{cx(10) - 1, MenuRow - 0.5f, 2 * Col - 1, 13};
	}

	juce::Rectangle<int> Editor::menuSizeArea() const
	{
		return toPx(MenuSize);
	}


	// ---- the Menu panel, over the third row: WINDOW and AUDIO; the samples are Browse's LOCKER ----

	void Editor::buildMenu()
	{
		const float px = 204.5f, py = 165.2f;
		Hit outside;
		outside.r = {ScreenX, ScreenY, ScreenW, ScreenH};
		outside.click = [this] { showMenu(false); };
		outside.cursor = juce::MouseCursor::NormalCursor;
		addHit(std::move(outside));
		Hit panel;
		panel.r = {px, py, ScreenX + ScreenW - px, ScreenY + ScreenH - py};
		panel.cursor = juce::MouseCursor::NormalCursor;
		addHit(std::move(panel));
		const float r1 = MenuRow;
		Hit size;
		size.r = MenuSize;
		size.click = [this, r1]
		{
			openSelector(cx(10), r1 + 8.3f, {"1280 x 672", "1920 x 1008"},
				[this](const int _i) { return getWidth() == (_i ? Width : SmallWidth); },	// neither at a free size
				[this](const int _i)
				{
					if(_i)
						setSize(Width, Height);
					else
						setSize(SmallWidth, SmallHeight);
				});
			selectInPlace("size", cx(10), r1 + 3.3f, 12, MenuSize);
		};
		addHit(std::move(size));
		// The redesign's values (ticket 40): a name over thin numerals, the name's baseline where SIZE's is
		const auto thin = [this, r1](Cell _c)
		{
			_c.look = Look::Thin;
			_c.y = r1 - 0.7f;
			_c.h = 14;
			addCell(_c);
		};
		Cell os = cellOf(m_processor.parameter("oversampling"), "oversampling", cx(13), r1, 2 * Col, hue::k, "menu");
		os.labels = {"off", "2x", "4x"};
		thin(os);
	}

	void Editor::drawMenu(Painter& _p)
	{
		const float px = 204.5f, py = 165.2f, pw = ScreenX + ScreenW - px, ph = ScreenY + ScreenH - py, y = 169.2f,
			r1 = y + 9;
		// The redesign's grammar (ticket 40): the screen's black under a hairline, a block's name in its colour over a
		// thin rule of it, a value's name over its thin numerals
		_p.rect(px, py, pw, ph, look::black);
		_p.rect(px, py, pw, 0.33f, look::hair);
		_p.rect(px, py, 0.33f, ph, look::hair);
		const auto head = [&](const float _c, const float _span, const juce::String& _n, const Hue& _h)
		{
			_p.rect(cx(_c), y, _span * Col - 4, 0.33f, _h.c[4]);
			_p.text(cx(_c), y + 6.2f, _n, Px{12}, _h.c[4], 600);
		};
		const auto cell = [&](const float _c, const juce::String& _n, const juce::String& _v, const juce::String& _u,
			const juce::Colour _col)
		{
			_p.text(cx(_c), r1 + 3.3f, _n, Px{12}, look::mid);
			_p.value(cx(_c), r1 + 3.3f + 10, _v, _u, Px{24}, _col);
		};
		head(10, 3, "window", hue::w);
		cell(10, "size", juce::String(getWidth()) + " x " + juce::String(getHeight()), {}, look::ink);
		head(13, 5, "audio", hue::k);
		cell(15, "96 khz native", "off", {}, look::low);
		for(const auto& c : m_cells)
			if(c.section == "menu")
				drawCell(_p, c);
	}

	// ---- the selector: a cell's in the cell's place, any other over what was clicked ----

	namespace
	{
		// An entry's line: 6 mm, its text's baseline 4.5 mm under its top, at 14 px
		constexpr float EntryH = 6, EntryBase = 4.5f;
	}

	juce::Rectangle<float> Editor::SelectorLayout::entry(const int _i) const
	{
		return {box.getX() + static_cast<float>(_i / rows) * column,
			box.getY() + static_cast<float>(_i % rows) * EntryH, column, EntryH};
	}

	Editor::SelectorLayout Editor::selectorLayout() const
	{
		SelectorLayout l;
		const int n = m_selector.items.size();
		float longest = 0;
		for(const auto& s : m_selector.items)
			longest = std::max(longest, Painter::textWidth(selectorText(s), Px{14}, 600));
		const float swatch = m_selector.swatches.empty() ? 0.0f : 5.0f;
		l.column = std::max(10.0f, longest + 4) + swatch;
		// Above the pages' foot line (their words at 692 - 14 px), which a list would cut through
		const float text = 2 + swatch, bottom = sy(692 - 14) - Painter::capOf(Px{16}) - 2;
		const bool inPlace = !m_selector.cell.isEmpty();
		if(inPlace)
		{
			// Under the name, from where the value starts: inside what it chooses where four entries a row or more
			// fit there in four columns at most (a cell of Sound, SOPHIE's drawing); else as many as the screen has
			// room for under it, four to twelve (a column rather than a second over the next field), the whole moved
			// up only where four do not fit
			const float top = m_selector.y + 2.5f;
			const int inside = static_cast<int>((m_selector.cell.getBottom() - top) / EntryH);
			if(inside >= 4 && (n + inside - 1) / inside <= 4)
				l.rows = std::min(inside, n);
			else
			{
				const int room = juce::jlimit(4, 12, static_cast<int>((bottom - top) / EntryH));
				l.rows = juce::jlimit(1, std::max(1, n), room);
			}
		}
		else
			l.rows = std::max(1, std::min(8, n));
		const int cols = (n + l.rows - 1) / l.rows;
		const float wd = static_cast<float>(cols) * l.column, ht = static_cast<float>(l.rows) * EntryH;
		float a, b;
		if(inPlace)
		{
			a = m_selector.x - text;
			b = m_selector.y + 2.5f;
		}
		else
		{
			// The current entry (the first where several are, the first where none) over what was clicked
			int at = 0;
			for(int i = 0; m_selector.current && i < n; ++i)
				if(m_selector.current(i))
				{
					at = i;
					break;
				}
			a = m_selector.x - text - static_cast<float>(at / l.rows) * l.column;
			b = m_selector.y - static_cast<float>(at % l.rows) * EntryH;
		}
		// The name's line over the entries: from its capitals' top, 1.5 mm over them, to the entries 2.5 mm under it
		const float head = inPlace ? 2.5f + Painter::capOf(Px{m_selector.titlePx}) + 1.5f : 0.0f;
		a = juce::jlimit(ScreenX + 4, ScreenX + ScreenW - wd - 4, a);
		b = juce::jlimit(ScreenY + 4 + head, bottom - ht, b);
		l.box = {a, b, wd, ht};
		l.back = l.box.expanded(2);
		if(inPlace)
		{
			// The black from the name's line to the cell's foot and its right edge: the value under it hidden whole,
			// the cell's drawing left of the name kept
			const float left = std::min(a, m_selector.titleX) - 2;
			l.back = l.back.getUnion(juce::Rectangle<float>::leftTopRightBottom(left, b - head,
				m_selector.cell.getRight() + 2, m_selector.cell.getBottom() + 2));
		}
		return l;
	}

	void Editor::buildSelector()
	{
		Hit outside;
		outside.r = {ScreenX, ScreenY, ScreenW, ScreenH};
		outside.click = [this] { m_selector.open = false; };
		outside.cursor = juce::MouseCursor::NormalCursor;
		outside.keepsLocks = true;
		addHit(std::move(outside));
		const auto l = selectorLayout();
		for(int i = 0; i < m_selector.items.size(); ++i)
		{
			Hit item;
			item.r = l.entry(i);
			item.keepsLocks = true;
			item.click = [this, i]
			{
				if(m_selector.disabled && m_selector.disabled(i))
					return;
				m_selector.choose(i);
				if(!m_selector.stays)
					m_selector.open = false;
				repaint();
			};
			addHit(std::move(item));
		}
	}

	void Editor::drawSelector(Painter& _p)
	{
		// The redesign's grammar (ticket 40): the screen's black, a hairline round it, words without boxes; the
		// current one in ink and underlined, as a row of words underlines its choice; one that cannot be chosen low.
		// A cell's list keeps the cell's name where the cell writes it, in ink: what the list chooses
		const auto l = selectorLayout();
		_p.rect(l.back.getX(), l.back.getY(), l.back.getWidth(), l.back.getHeight(), look::black, 1);
		_p.frame(l.back.getX(), l.back.getY(), l.back.getWidth(), l.back.getHeight(), look::hair, 1, 0.33f);
		if(!m_selector.cell.isEmpty())
		{
			const float nameBase = l.box.getY() - 2.5f;
			_p.text(m_selector.titleX, nameBase, m_selector.title, Px{m_selector.titlePx}, look::ink, 600);
		}
		for(int i = 0; i < m_selector.items.size(); ++i)
		{
			const auto e = l.entry(i);
			const bool on = m_selector.current && m_selector.current(i);
			const bool dis = m_selector.disabled && m_selector.disabled(i);
			float tx = e.getX() + 2;
			const float baseline = e.getY() + EntryBase;
			if(static_cast<size_t>(i) < m_selector.swatches.size())
			{
				_p.rect(tx, baseline - 3, 3, 3, m_selector.swatches[static_cast<size_t>(i)], 0.4f);
				tx += 5;
			}
			const auto text = selectorText(m_selector.items[i]);
			_p.text(tx, baseline, text, Px{14}, dis ? look::low : on ? look::ink : look::mid, on ? 600 : 500);
			if(on)
				_p.rect(tx, baseline + 1, Painter::textWidth(text, Px{14}, 600), 0.6f, look::ink);
		}
	}
	std::vector<SoundItem> screen::effectValues(const PageHost& _host, const int _effect)
	{
		std::vector<SoundItem> items;
		const auto add = [&](const char* _id, const juce::String& _name, const Icon _icon, const bool _visible)
			-> SoundItem&
		{
			SoundItem i;
			i.parameter = _host.drumsProcessor().parameter(_id);
			i.name = _name;
			i.icon = _icon;
			i.section = "fx";
			i.visible = _visible;
			items.push_back(i);
			return items.back();
		};
		const juce::StringArray sync{"hz", "sync"};
		switch(_effect)
		{
		case 0:
		{
			// TIME a note length with SYNC on, else the source's own TIME, and RATE after the eight (TIME plays while
			// RATE is off)
			const bool echo = _host.choiceOf("delay_source") == 0, synced = _host.choiceOf("delay_sync") != 0;
			add("delay_note", "time", Icon::Tune, synced);
			add("echo_time", "time", Icon::Tune, echo && !synced);
			add("delay_time", "time", Icon::Tune, !echo && !synced);
			add("echo_fb", "feedback", Icon::Echo, echo);
			add("echo_mod", "mod depth", Icon::Depth, echo);
			add("echo_mfrq", "mod rate", Icon::Tune, echo);
			add("echo_fltf", "hpf", Icon::HighPass, echo);
			add("echo_fltw", "bandwidth", Icon::Width, echo);
			add("echo_mono", "mono", Icon::Choice, echo);
			add("echo_lev", "level", Icon::Level, echo);
			add("delay_fdbk", "feedback", Icon::Echo, !echo);
			add("delay_cross", "ping-pong", Icon::Pan, !echo);
			add("delay_width", "width", Icon::Width, !echo);
			add("delay_hp", "hpf", Icon::HighPass, !echo);
			add("delay_lp", "lpf", Icon::Cutoff, !echo);
			add("delay_rev", "to reverb", Icon::Verb, !echo);
			add("delay_vol", "level", Icon::Level, !echo);
			add("delay_free", "rate", Icon::Tune, !synced);
			add("delay_sync", "sync", Icon::Choice, true).labels = sync;
			break;
		}
		case 1:
		{
			const int source = _host.choiceOf("reverb_source");
			const bool gate = source == 0, lush = source == 1, dense = source == 2;
			add("gate_pred", "pre-delay", Icon::Delay, gate);
			add("gate_dec", "decay", Icon::Decay, gate);
			add("gate_damp", "damping", Icon::Cutoff, gate);
			add("gate_dvol", "dry level", Icon::Level, gate);
			add("gate_hp", "hpf", Icon::HighPass, gate);
			add("gate_lp", "lpf", Icon::Cutoff, gate);
			add("gate_gate", "gate", Icon::Hold, gate);
			add("gate_lev", "level", Icon::Level, gate);
			add("reverb_pre", "pre-delay", Icon::Delay, lush);
			add("reverb_dec", "decay", Icon::Decay, lush);
			add("reverb_freq", "shelf freq", Icon::Cutoff, lush);
			add("reverb_gain", "shelf gain", Icon::Band, lush);
			add("reverb_hp", "hpf", Icon::HighPass, lush);
			add("reverb_lp", "lpf", Icon::Cutoff, lush);
			add("reverb_dt2_pre", "pre-delay", Icon::Delay, dense);
			add("reverb_dt2_dec", "decay", Icon::Decay, dense);
			add("reverb_dt2_freq", "shelf freq", Icon::Cutoff, dense);
			add("reverb_dt2_gain", "shelf gain", Icon::Band, dense);
			add("reverb_dt2_hpf", "hpf", Icon::HighPass, dense);
			add("reverb_dt2_lpf", "lpf", Icon::Cutoff, dense);
			add("reverb_dt2_vol", "level", Icon::Level, dense);
			break;
		}
		case 2:
		{
			// Wide has its own seven and no sync; X-OVER is Bucket Brigade's
			const int type = _host.choiceOf("chorus_type");
			const bool wide = type == 5, synced = _host.choiceOf("chorus_sync") != 0;
			add("chorus_depth", "depth", Icon::Depth, !wide);
			add("chorus_rate", "rate", Icon::Tune, !wide && !synced);
			add("chorus_speed", "rate", Icon::Tune, !wide && synced);
			add("chorus_delay", "delay", Icon::Delay, !wide);
			add("chorus_fdbk", "feedback", Icon::Echo, !wide);
			add("chorus_level", "level", Icon::Level, !wide);
			add("chorus_xover", "x-over", Icon::HighPass, type == 3);
			add("chorus_shape", "wave", Icon::Shape, !wide);
			add("chorus_sync", "sync", Icon::Choice, !wide).labels = sync;
			add("chorus_dt2_depth", "depth", Icon::Depth, wide);
			add("chorus_dt2_speed", "speed", Icon::Tune, wide);
			add("chorus_dt2_hpf", "hpf", Icon::HighPass, wide);
			add("chorus_dt2_width", "width", Icon::Width, wide);
			add("chorus_dt2_vol", "level", Icon::Level, wide);
			add("chorus_dt2_del", "to delay", Icon::Echo, wide);
			add("chorus_dt2_rev", "to reverb", Icon::Verb, wide);
			break;
		}
		default:
		{
			// The 90s rack's own five on it alone
			const bool rack = _host.choiceOf("phaser_mode") == 2, synced = _host.choiceOf("phaser_sync") != 0;
			add("phaser_stages", "stages", Icon::Bit, true);
			add("phaser_rate", "rate", Icon::Tune, !synced);
			add("phaser_speed", "rate", Icon::Tune, synced);
			add("phaser_depth", "depth", Icon::Depth, true);
			add("phaser_freq", "freq", Icon::Cutoff, true);
			add("phaser_spread", "spread", Icon::Width, true);
			add("phaser_fdbk", "feedback", Icon::Echo, true);
			add("phaser_level", "level", Icon::Level, true);
			add("phaser_sync", "sync", Icon::Choice, true).labels = sync;
			add("phaser_dp4_phase", "wet phase", Icon::Choice, rack);
			add("phaser_dp4_left", "delay l", Icon::Delay, rack);
			add("phaser_dp4_right", "delay r", Icon::Delay, rack);
			add("phaser_dp4_fdbk", "delay fdbk", Icon::Echo, rack);
			add("phaser_dp4_sh", "s&h rate", Icon::Tune, rack);
			break;
		}
		}
		return items;
	}
}
