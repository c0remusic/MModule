#include "edDrumsEditor.h"

#include <cstring>

#include "edDrumsEditorScreen.h"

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

	void Editor::drawCell(Painter& _p, const Cell& _c)
	{
		if(!_c.visible)
			return;
		const bool off = _c.off || !_c.parameter || sectionOff(_c.section);
		float value = _c.normalised();
		const bool locked = lockOf(_c, value);
		const auto& h = *_c.hue;
		const auto text = _c.valueText(value);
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
			// ASSIGN armed: the names its LFO can aim at in the LFO's colour
			const bool aim = m_assign >= 0 && m_page == Page::Sound && lfoTargetOf(_c) != LfoTarget::None;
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
			const bool aim = m_assign >= 0 && m_page == Page::Sound && lfoTargetOf(_c) != LfoTarget::None;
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
		case Look::Cell:
		case Look::Plain:
			break;
		}
		const bool edit = lockEdit() && lockable(_c) && !off;
		// ASSIGN armed: the names its LFO can aim at in the LFO's hue
		const bool aim = m_assign >= 0 && m_page == Page::Sound && lfoTargetOf(_c) != LfoTarget::None;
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
		c.labels = _item.labels;
		c.format = _item.format;
		c.shift = _item.shift;
		return addCell(c);
	}

	bool Editor::redesigned() const
	{
		// The pages moved to the redesign (.scratch/lockstep-redesign), drawn on a black screen
		return m_page == Page::Master || m_page == Page::Sound || m_page == Page::Seq || m_page == Page::Fx
			|| m_page == Page::Kits || m_page == Page::Browse;
	}

	void Editor::drawPage(Painter& _p)
	{
		if(redesigned())
			_p.rect(ScreenX, ScreenY, ScreenW, ScreenH, look::black);
		for(const auto& b : m_blocks)
			drawBlockTitle(_p, b);
		switch(m_page)
		{
		case Page::Sound: m_sound.draw(_p); break;
		case Page::Seq: m_seq.draw(_p); break;
		case Page::Master: m_master.draw(_p); break;
		case Page::Fx: m_fx.draw(_p); break;
		case Page::Kits: m_kits.draw(_p); break;
		case Page::Browse: m_browse.draw(_p); break;
		}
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
		float cw = 0;
		const auto box = selectorBox(cw);
		return toPx({box.getX() + static_cast<float>(_item / 8) * cw, box.getY() + static_cast<float>(_item % 8) * 7.6f, cw,
			7.6f});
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
		const float r1 = 178.2f;
		Hit size;
		size.r = {cx(10) - 1, r1 - 0.5f, 2 * Col - 1, 13};
		size.click = [this, r1]
		{
			openSelector(cx(10) - 1, r1 - 4, {"1280 X 672", "1920 X 1008"},
				[this](const int _i) { return (getWidth() == Width) == (_i == 1); },
				[this](const int _i)
				{
					if(_i)
						setSize(Width, Height);
					else
						setSize(SmallWidth, SmallHeight);
				});
		};
		addHit(std::move(size));
		Cell os = cellOf(m_processor.parameter("oversampling"), "OVERSAMPLING", cx(13), r1, 2 * Col, hue::k, "menu");
		os.labels = {"OFF", "2X", "4X"};
		addCell(os);
		// The sequencer's tempo where the host gives none (Processor: the playhead's wins)
		Cell tempo = cellOf(m_processor.parameter("tempo"), "TEMPO", cx(18), r1, 2 * Col, hue::t, "menu");
		tempo.format = Format::Bpm;
		addCell(tempo);
	}

	void Editor::drawMenu(Painter& _p)
	{
		const float px = 204.5f, py = 165.2f, pw = ScreenX + ScreenW - px, ph = ScreenY + ScreenH - py, y = 169.2f,
			r1 = y + 9;
		_p.rect(px, py, pw, ph, colour::panel);
		_p.rect(px, py, pw, 0.3f, colour::panelLine);
		_p.rect(px, py, 0.3f, ph, colour::panelLine);
		const auto head = [&](const float _c, const float _span, const juce::String& _n, const Hue& _h)
		{
			_p.rect(cx(_c), y, _span * Col - 4, 0.4f, _h.c[1]);
			_p.text(cx(_c), y + 6.2f, _n, 3.2f, _h.c[4], 600);
		};
		const auto cell = [&](const float _c, const juce::String& _n, const juce::String& _v, const juce::Colour _col)
		{
			_p.text(cx(_c), r1 + 3.3f, _n, 3.2f, colour::mid);
			_p.text(cx(_c), r1 + 10, _v, 4, _col, 600);
		};
		head(10, 3, "WINDOW", hue::w);
		cell(10, "SIZE", getWidth() == Width ? "1920 X 1008" : "1280 X 672", colour::ink);
		head(13, 5, "AUDIO", hue::k);
		cell(15, "96 KHZ NATIVE", "OFF", colour::dim);
		head(18, 3, "WITHOUT HOST", hue::t);
		for(const auto& c : m_cells)
			if(c.section == "menu")
				drawCell(_p, c);
	}

	// ---- the selector: eight entries a column, under the cell or above it ----

	juce::Rectangle<float> Editor::selectorBox(float& _columnWidth) const
	{
		const int n = m_selector.items.size();
		const int rows = std::min(8, n), cols = (n + 7) / 8;
		int longest = 0;
		for(const auto& s : m_selector.items)
			longest = std::max(longest, s.length());
		_columnWidth = std::max(17.0f, static_cast<float>(longest) * 2 + 4) + (m_selector.swatches.empty() ? 0.0f : 5.0f);
		const float h = 7.6f, wd = static_cast<float>(cols) * _columnWidth, ht = static_cast<float>(rows) * h;
		const float a = juce::jlimit(ScreenX + 4, ScreenX + ScreenW - wd - 4, m_selector.x);
		const float b = std::max(ScreenY + 4, m_selector.y + 16 + ht <= ScreenY + ScreenH - 4 ? m_selector.y + 16
			: m_selector.y - ht - 1);
		return {a, b, wd, ht};
	}

	void Editor::buildSelector()
	{
		Hit outside;
		outside.r = {ScreenX, ScreenY, ScreenW, ScreenH};
		outside.click = [this] { m_selector.open = false; };
		outside.cursor = juce::MouseCursor::NormalCursor;
		outside.keepsLocks = true;
		addHit(std::move(outside));
		float cw = 0;
		const auto box = selectorBox(cw);
		for(int i = 0; i < m_selector.items.size(); ++i)
		{
			Hit item;
			item.r = {box.getX() + static_cast<float>(i / 8) * cw, box.getY() + static_cast<float>(i % 8) * 7.6f, cw, 7.6f};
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
		float cw = 0;
		const auto box = selectorBox(cw);
		_p.rect(box.getX() - 1, box.getY() - 1, box.getWidth() + 2, box.getHeight() + 2, colour::panel, 1);
		_p.frame(box.getX() - 1, box.getY() - 1, box.getWidth() + 2, box.getHeight() + 2, colour::panelLine, 1, 0.3f);
		for(int i = 0; i < m_selector.items.size(); ++i)
		{
			const float x = box.getX() + static_cast<float>(i / 8) * cw, y = box.getY() + static_cast<float>(i % 8) * 7.6f;
			const bool on = m_selector.current && m_selector.current(i);
			const bool dis = m_selector.disabled && m_selector.disabled(i);
			_p.rect(x + 0.3f, y + 0.3f, cw - 0.6f, 7, on ? hue::t.c[3] : colour::cellBack, 0.6f);
			if(static_cast<size_t>(i) < m_selector.swatches.size())
				_p.rect(x + 1.4f, y + 1.6f, 3, 4.4f, m_selector.swatches[static_cast<size_t>(i)], 0.4f);
			_p.text(x + cw / 2, y + 3.8f + 1.2f, m_selector.items[i], 2.8f, dis ? juce::Colour(0xff4E4E4C) : on
				? hue::t.c[4] : colour::mid, on ? 600 : 500, Align::Centre);
		}
	}
}
