#include "edDrumsEditorPattern.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsProcessor.h"

namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Align = Painter::Align;

	namespace
	{
		// The mockup's pixels in the pages' mm (the unit's mm less ui::PageDX and PageDY)
		float vx(const float _px) { return v25(_px) - PageDX; }
		float vy(const float _px) { return v25(_px) - PageDY; }
		// Its grid: twelve columns of 116 from 16, 16 apart
		constexpr float M = 16, C = 116, G = 16;
		constexpr float colX(const int _i) { return M + static_cast<float>(_i) * (C + G); }
		constexpr float span(const int _n) { return static_cast<float>(_n) * C + static_cast<float>(_n - 1) * G; }

		// The rows (patternRows()): a step PW wide every PW + 6 from the second column, a row 26 high every 32 from
		// 136; the numbers on their bands at 111; each row's length and scale in the last column
		constexpr float PW = (span(10) - 15 * 6) / 16, RowH = 26, RowsY = 136, RowPitch = 32, HeadBase = 77;
		constexpr float pstepX(const int _i) { return colX(1) + static_cast<float>(_i) * (PW + 6); }
		constexpr float rowY(const int _t) { return RowsY + static_cast<float>(_t) * RowPitch; }
		juce::Rectangle<float> cellBox(const int _t, const int _i)
		{
			return {vx(pstepX(_i)), vy(rowY(_t)), v25(PW), v25(RowH)};
		}
		juce::Rectangle<float> rowStepsBox(const int _t)
		{
			return {vx(pstepX(0)), vy(rowY(_t)), v25(pstepX(15) + PW - pstepX(0)), v25(RowH)};
		}
		juce::Rectangle<float> numberBox(const int _t) { return {vx(M + 6), vy(rowY(_t)), v25(24), v25(RowH)}; }
		// A row's left: its colour, number and name
		juce::Rectangle<float> rowHeadBox(const int _t)
		{
			return {vx(M), vy(rowY(_t)), v25(colX(1) - 8 - M), v25(RowH)};
		}
		juce::Rectangle<float> nameBox(const int _t)
		{
			return {vx(M + 30), vy(rowY(_t)), v25(colX(1) - M - 38), v25(RowH)};
		}
		juce::Rectangle<float> lengthBox(const int _t) { return {vx(colX(11) - 4), vy(rowY(_t)), v25(26), v25(RowH)}; }
		juce::Rectangle<float> doubleBox(const int _t)
		{
			return wordHitV25(vx(colX(11) + 24), vy(rowY(_t) + 17), Painter::widthV25("double", 13, 600), 13);
		}
		juce::Rectangle<float> scaleBox(const int _t) { return {vx(colX(11) + 72), vy(rowY(_t)), v25(44), v25(RowH)}; }
		const char* const ScaleNames[]{"1/8x", "1/4x", "1/2x", "3/4x", "1x", "1.5x", "2x"};

		// The head: SWING's value, the steps' pages, the common length, DOUBLE ALL
		juce::Rectangle<float> swingBox()
		{
			return wordHitV25(vx(colX(5) + 42), vy(HeadBase), Painter::widthV25("80 %", 13, 600), 13);
		}
		juce::String pageLabel(const int _page)
		{
			return juce::String(_page * 16 + 1) + "-" + juce::String(_page * 16 + 16);
		}
		juce::Rectangle<float> pageBox(const int _page)
		{
			float x = vx(colX(7)) + Painter::widthV25("steps", 13, 500) + v25(12);
			for(int pg = 0; pg < _page; ++pg)
				x += Painter::widthV25(pageLabel(pg), 13, 600) + v25(14);
			return wordHitV25(x, vy(HeadBase), Painter::widthV25(pageLabel(_page), 13, 600), 13);
		}
		juce::Rectangle<float> lengthWordBox()
		{
			return wordHitV25(vx(colX(10) + 86), vy(HeadBase), Painter::widthV25("auto 512", 13, 600), 13);
		}
		juce::Rectangle<float> doubleAllBox()
		{
			return wordHitV25(vx(colX(11) + 20), vy(HeadBase), Painter::widthV25("double all", 13, 600), 13);
		}

		// The head's pattern (renderPattern()): its bank's box, its arrows, its name (the list), what can be done to it
		juce::Rectangle<float> bankBox() { return {vx(M), vy(64), v25(24), v25(18)}; }
		juce::Rectangle<float> arrowBox(const int _step)
		{
			return wordHitV25(vx(_step < 0 ? M + 36 : M + 54), vy(79), Painter::widthV25("<", 22, 500), 22);
		}
		juce::Rectangle<float> patternBox(const int _index)
		{
			return wordHitV25(vx(M + 76), vy(78), Painter::widthV25(patternName(_index), 18, 600), 18);
		}
		const char* const ActionNames[]{"copy", "paste", "duplicate", "midi"};
		juce::Rectangle<float> actionBox(const int _index, const int _action)
		{
			float x = M + 76 + Painter::widthV25(patternName(_index), 18, 600) / 0.4f + 24;
			for(int a = 0; a < _action; ++a)
				x += Painter::widthV25(ActionNames[a], 13, 600) / 0.4f + 16;
			return wordHitV25(vx(x), vy(77), Painter::widthV25(ActionNames[_action], 13, 600), 13);
		}

		// The list (patternList()): a bank a row every 64 from 124, its 16 patterns on the steps' columns
		constexpr float ListY = 104;
		juce::Rectangle<float> listBox(const int _index)
		{
			return {vx(pstepX(_index % 16)), vy(ListY + 20 + 64 * static_cast<float>(_index / 16)), v25(PW), v25(52)};
		}

		// The chain (renderPattern()'s foot): its entries a box over two steps' columns from 792, seven shown, its +
		constexpr float ChainY = 792, ChainH = 26, ChainBase = 812, EntryW = 2 * PW + 6;
		constexpr int ChainShown = 7, MaxRepeats = 8;
		juce::Rectangle<float> chainSwitchBox()
		{
			return wordHitV25(vx(M + 44), vy(ChainBase), Painter::widthV25("ends", 13, 600), 13);
		}
		juce::Rectangle<float> entryBox(const int _i)
		{
			return {vx(pstepX(2 * _i)), vy(ChainY), v25(EntryW), v25(ChainH)};
		}
		juce::Rectangle<float> entryWord(const int _i, const float _dx, const float _w)
		{
			return {vx(pstepX(2 * _i) + _dx - 4), vy(ChainY), v25(_w + 8), v25(ChainH)};
		}
		juce::Rectangle<float> repeatsBox(const int _i) { return entryWord(_i, 44, 30); }
		juce::Rectangle<float> fillBox(const int _i) { return entryWord(_i, 82, 22); }
		juce::Rectangle<float> removeBox(const int _i) { return entryWord(_i, EntryW - 18, 10); }
		juce::Rectangle<float> plusBox(const int _entries)
		{
			const int at = std::min(_entries, ChainShown) * 2 + (_entries > ChainShown ? 1 : 0);
			return {vx(pstepX(at)), vy(ChainY), v25(PW), v25(ChainH)};
		}

		// STEP (stepValueCell()): its rule at 664, its title at 686, the steps chosen at 706; its values a column each
		// from 712, as the Track page's: the name at 18, the value at 46, the gauge at 54
		constexpr float StepY = 664, StepValuesY = StepY + 48;
		juce::Rectangle<float> stepValueBox(const int _v)
		{
			return {vx(colX(_v) - 6), vy(StepValuesY), v25(C + 12), v25(54)};
		}
		static_assert(PatternPage::StepValues == 10);
		const char* const StepValueNames[]{"velocity", "note", "length", "micro", "ratchets", "rate", "ratchet vel",
			"condition", "accent", "slide"};
		struct Range
		{
			int low, high;
			bool bipolar;
		};
		const Range StepRanges[]{{1, 127, false}, {-1, 127, false}, {0, SeqSteps * GateUnits, false}, {-23, 23, true},
			{1, 8, false},
			{0, 16, false}, {-64, 63, true}, {0, 0, false}, {0, 1, false}, {0, 1, false}};
		constexpr int VCondition = 7, VAccent = 8, VSlide = 9;
		bool isWord(const int _v) { return _v >= VCondition; }
		int highOf(const int _v)
		{
			return _v == VCondition ? static_cast<int>(conditionList().conditions.size()) - 1 : StepRanges[_v].high;
		}

		juce::String noteName(const int _n)
		{
			static const char* const names[]{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
			return juce::String(names[_n % 12]) + juce::String(_n / 12 - 1);
		}
		juce::String signedText(const int _v) { return (_v > 0 ? "+" : "") + juce::String(_v); }
		// A step's marks on its trig (patternRows()): its condition, its ratchets, accent, slide, micro
		juce::String marksOf(const Step& _s)
		{
			juce::StringArray m;
			const auto& c = _s.condition;
			switch(c.kind)
			{
			case ConditionKind::Always: break;
			case ConditionKind::Probability: m.add(juce::String(c.a) + "%"); break;
			case ConditionKind::Ratio: m.add(juce::String(c.a) + ":" + juce::String(c.b)); break;
			case ConditionKind::Fill: m.add("fill"); break;
			case ConditionKind::NotFill: m.add("!fill"); break;
			case ConditionKind::Pre: m.add("pre"); break;
			case ConditionKind::NotPre: m.add("!pre"); break;
			case ConditionKind::Nei: m.add("nei"); break;
			case ConditionKind::NotNei: m.add("!nei"); break;
			case ConditionKind::First: m.add("1st"); break;
			case ConditionKind::NotFirst: m.add("!1st"); break;
			}
			if(_s.ratchets > 1)
				m.add("x" + juce::String(_s.ratchets));
			if(_s.accent)
				m.add(">");
			if(_s.slide)
				m.add("~");
			if(_s.timing)
				m.add(juce::String::fromUTF8(_s.timing > 0 ? "\xe2\x80\xba" : "\xe2\x80\xb9"));
			return m.joinIntoString(" ");
		}
		uint64_t hashStep(uint64_t _h, const Step& _s)
		{
			_h = mix(_h, static_cast<uint64_t>(_s.trig) | static_cast<uint64_t>(_s.accent) << 1
				| static_cast<uint64_t>(_s.slide) << 2 | static_cast<uint64_t>(_s.ratchets) << 3
				| static_cast<uint64_t>(_s.velocity) << 8 | static_cast<uint64_t>(_s.note) << 16
				| static_cast<uint64_t>(_s.gate) << 24 | static_cast<uint64_t>(static_cast<uint8_t>(_s.timing)) << 40
				| static_cast<uint64_t>(_s.ratchetRate) << 48);
			return mix(_h, static_cast<uint64_t>(_s.condition.kind) | static_cast<uint64_t>(_s.condition.a) << 8
				| static_cast<uint64_t>(_s.condition.b) << 16
				| static_cast<uint64_t>(static_cast<uint8_t>(_s.ratchetVelocity)) << 24);
		}
	}

	juce::Rectangle<int> PatternPage::numberArea(const int _track) const { return m_host.toPx(numberBox(_track)); }
	juce::Rectangle<int> PatternPage::nameArea(const int _track) const { return m_host.toPx(nameBox(_track)); }
	juce::Rectangle<int> PatternPage::stepArea(const int _track, const int _i) const
	{
		return m_host.toPx(cellBox(_track, _i));
	}
	juce::Rectangle<int> PatternPage::lengthArea(const int _track) const { return m_host.toPx(lengthBox(_track)); }
	juce::Rectangle<int> PatternPage::doubleArea(const int _track) const { return m_host.toPx(doubleBox(_track)); }
	juce::Rectangle<int> PatternPage::scaleArea(const int _track) const { return m_host.toPx(scaleBox(_track)); }
	juce::Rectangle<int> PatternPage::swingArea() const { return m_host.toPx(swingBox()); }
	juce::Rectangle<int> PatternPage::patternLengthArea() const { return m_host.toPx(lengthWordBox()); }
	juce::Rectangle<int> PatternPage::doubleAllArea() const { return m_host.toPx(doubleAllBox()); }
	juce::Rectangle<int> PatternPage::stepValueArea(const int _v) const { return m_host.toPx(stepValueBox(_v)); }
	juce::Rectangle<int> PatternPage::patternArea() const
	{
		return m_host.toPx(patternBox(processor().currentPattern()));
	}
	juce::Rectangle<int> PatternPage::arrowArea(const int _step) const { return m_host.toPx(arrowBox(_step)); }
	juce::Rectangle<int> PatternPage::actionArea(const int _action) const
	{
		return m_host.toPx(actionBox(processor().currentPattern(), _action));
	}
	juce::Rectangle<int> PatternPage::listArea(const int _index) const { return m_host.toPx(listBox(_index)); }
	juce::Rectangle<int> PatternPage::chainSwitchArea() const { return m_host.toPx(chainSwitchBox()); }
	juce::Rectangle<int> PatternPage::chainEntryArea(const int _i) const { return m_host.toPx(entryBox(_i)); }
	juce::Rectangle<int> PatternPage::chainRepeatsArea(const int _i) const { return m_host.toPx(repeatsBox(_i)); }
	juce::Rectangle<int> PatternPage::chainFillArea(const int _i) const { return m_host.toPx(fillBox(_i)); }
	juce::Rectangle<int> PatternPage::chainRemoveArea(const int _i) const { return m_host.toPx(removeBox(_i)); }
	juce::Rectangle<int> PatternPage::chainPlusArea() const
	{
		return m_host.toPx(plusBox(processor().sequencer().chainLength()));
	}

	int PatternPage::asked() const
	{
		return processor().askedPattern();
	}

	int PatternPage::nextSlot() const
	{
		// The audio thread's slot may still name an entry the editor just removed
		const auto& s = processor().sequencer();
		const int slot = processor().chainSlot();
		if(asked() >= 0 || slot < 0 || slot >= s.chainLength())
			return -1;
		return processor().chainPass() + 1 < s.chainEntry(slot).repeats ? slot : (slot + 1) % s.chainLength();
	}

	int PatternPage::nextPattern() const
	{
		if(const int a = asked(); a >= 0)
			return a;
		const int next = nextSlot();
		return next >= 0 ? processor().sequencer().chainEntry(next).pattern : -1;
	}

	void PatternPage::ask(const int _index)
	{
		m_confirm = -1;
		if(auto* p = processor().parameter("pattern"))
			m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(_index + 1)));
		processor().askPattern(_index);
	}

	void PatternPage::copyPattern(const int _index)
	{
		m_confirm = -1;
		m_clip = std::make_unique<Pattern>(processor().sequencer().pattern(_index));
		m_clipFrom = _index;
	}

	void PatternPage::pastePattern(const int _index)
	{
		m_confirm = -1;
		if(!m_clip)
			return;
		const Pattern from = *m_clip;
		processor().editSequencer([&](Sequencer& _s) { _s.editPattern(_index) = from; });
	}

	void PatternPage::duplicatePattern(const int _index)
	{
		// The next slot holding nothing after it, round the banks
		const auto& s = processor().sequencer();
		for(int k = 1; k < SeqPatterns; ++k)
			if(const int to = (_index + k) % SeqPatterns; !patternUsed(s.pattern(to)))
			{
				processor().editSequencer([&](Sequencer& _s) { _s.copyPattern(_index, to); });
				ask(to);
				return;
			}
		m_host.toast("No empty pattern to duplicate into", true);
	}

	void PatternPage::trackMenu(const int _track, const juce::Rectangle<float> _r)
	{
		// The pattern playing's Track _track: COPY; PASTE the Track copied over it, with its steps and Locks; CLEAR;
		// SHIFT, each step one later, the last first, inside the Track's length, Locks with their step
		juce::StringArray items{"copy track"};
		std::vector<std::function<void()>> acts{[this, _track]
		{
			m_trackClip = std::make_unique<Pattern>(m_host.pattern());
			m_trackClipFrom = _track;
			m_host.toast("Track " + juce::String(_track + 1) + " copied");
		}};
		if(m_trackClip)
		{
			items.add("paste track " + juce::String(m_trackClipFrom + 1));
			acts.emplace_back([this, _track]
			{
				const Pattern from = *m_trackClip;
				m_host.editPattern([&](Pattern& _p) { _p.copyTrackFrom(from, m_trackClipFrom, _track); });
			});
		}
		items.add("clear track");
		acts.emplace_back([this, _track] { m_host.editPattern([_track](Pattern& _p) { _p.clearTrack(_track); }); });
		items.add(juce::String::fromUTF8("shift âº"));
		acts.emplace_back([this, _track]
		{
			const Pattern from = m_host.pattern();
			const int len = from.trackLength[static_cast<size_t>(_track)];
			m_host.editPattern([&](Pattern& _p)
			{
				for(int s = 0; s < len; ++s)
				{
					const int src = (s + len - 1) % len;
					auto& to = _p.step(_track, s);
					const auto& o = from.step(_track, src);
					const auto* locks = from.locks(_track, src);
					std::vector<Lock> copy(locks, locks + (locks ? o.lockCount : 0));
					to = o;
					to.lockCount = 0;
					for(const auto& l : copy)
						_p.setLock(_track, s, l);
					to.trig = o.trig;
				}
			});
		});
		m_host.select(_r.getX(), _r.getBottom(), items, [](int) { return false; },
			[acts](const int _i) { acts[static_cast<size_t>(_i)](); });
	}

	void PatternPage::setChain(const std::vector<ChainEntry>& _chain)
	{
		processor().editSequencer([&](Sequencer& _s) { _s.setChain(_chain); });
	}

	void PatternPage::addToChain(const int _index)
	{
		auto c = chainOf(processor().sequencer());
		if(static_cast<int>(c.size()) >= MaxChain)
		{
			m_host.toast("The chain is full: " + juce::String(MaxChain) + " entries", true);
			return;
		}
		c.push_back({static_cast<uint8_t>(_index), 1, false});
		setChain(c);
	}

	void PatternPage::changeEntry(const int _i, const std::function<void(ChainEntry&)>& _change)
	{
		auto c = chainOf(processor().sequencer());
		if(_i >= static_cast<int>(c.size()))
			return;
		_change(c[static_cast<size_t>(_i)]);
		setChain(c);
	}

	juce::String PatternPage::key() const
	{
		// The head's actions follow the name of the pattern playing
		return juce::String(static_cast<int>(m_list)) + "/" + juce::String(processor().sequencer().chainLength()) + "/"
			+ juce::String(processor().currentPattern());
	}

	void PatternPage::build()
	{
		// PASTE's question is about the pattern playing: another one starting forgets it
		if(m_confirm != processor().currentPattern())
			m_confirm = -1;
		buildHead();
		buildPattern();
		if(m_list == List::Shut)
			buildRows();
		else
			buildList();
		buildStep();
		buildChain();
	}

	void PatternPage::dragNumber(Hit& _hit, std::function<int()> _get, std::function<void(int)> _set, const int _low,
		const int _high)
	{
		// Written only when it changes, each write an edit of the pattern
		const auto change = [_get, _set, _low, _high](const int _v)
		{
			if(const int v = juce::jlimit(_low, _high, _v); v != _get())
				_set(v);
		};
		_hit.cursor = juce::MouseCursor::UpDownResizeCursor;
		_hit.keepsLocks = true;
		_hit.press = [this, _get] { m_dragFrom = _get(); };
		_hit.drag = [this, change](float, float)
		{
			const auto& press = m_host.press();
			change(m_dragFrom + juce::roundToInt((press.down.y - press.last.y) / v25(8)));
		};
		_hit.wheel = [_get, change](const int _n) { change(_get() + _n); };
	}

	void PatternPage::buildHead()
	{
		// SWING, dragged or stepped by the wheel, 50 to 80 %
		{
			Hit swing;
			swing.r = swingBox();
			dragNumber(swing, [this] { return m_host.pattern().swing; },
				[this](const int _v) { m_host.editPattern([_v](Pattern& _p) { _p.swing = _v; }); }, 50, 80);
			m_host.addHit(std::move(swing));
		}
		// The steps' pages, shown on every row; the common length: a click between AUTO and fixed at the length played,
		// a drag or the wheel moving a fixed one; DOUBLE ALL, every Track that can doubled
		for(int pg = 0; pg < 4; ++pg)
		{
			Hit page;
			page.r = pageBox(pg);
			page.keepsLocks = true;
			page.click = [this, pg]
			{
				m_host.showStepPage(pg);
			};
			m_host.addHit(std::move(page));
		}
		{
			Hit length;
			length.r = lengthWordBox();
			length.keepsLocks = true;
			dragNumber(length, [this] { return m_host.pattern().length(); }, [this](const int _v)
			{
				if(m_host.pattern().masterLength != Pattern::AutoLength)
					m_host.editPattern([_v](Pattern& _p) { _p.masterLength = _v; });
			}, 1, SeqMaxLength);
			length.click = [this]
			{
				m_host.editPattern([](Pattern& _p)
				{
					_p.masterLength = _p.masterLength == Pattern::AutoLength ? _p.length() : Pattern::AutoLength;
				});
			};
			m_host.addHit(std::move(length));
		}
		{
			Hit all;
			all.r = doubleAllBox();
			all.keepsLocks = true;
			all.click = [this]
			{
				m_host.editPattern([](Pattern& _p)
				{
					for(int t = 0; t < SeqTracks; ++t)
						_p.doubleTrack(t);
				});
			};
			m_host.addHit(std::move(all));
		}
		m_host.watch({vx(colX(5)), vy(HeadBase - 16), vx(1584) - vx(colX(5)), v25(24)}, [this]
		{
			const auto& p = m_host.pattern();
			uint64_t h = mix(static_cast<uint64_t>(p.swing), static_cast<uint64_t>(p.masterLength));
			h = mix(h, static_cast<uint64_t>(p.length()));
			for(const int n : p.trackLength)
				h = mix(h, static_cast<uint64_t>(n));
			return h;
		});
	}

	std::pair<int, int> PatternPage::cellAt(const juce::Point<float> _mm) const
	{
		const int t = juce::jlimit(0, 15, static_cast<int>(std::floor((_mm.y - vy(RowsY)) / v25(RowPitch))));
		const int i = juce::jlimit(0, 15, static_cast<int>(std::floor((_mm.x - vx(pstepX(0))) / v25(PW + 6))));
		return {t, i};
	}

	void PatternPage::paint(const int _track, const int _step)
	{
		if(m_paint.choose)
			m_host.chooseStep(_track, _step, m_paint.to);
		else if(m_host.pattern().step(_track, _step).trig != m_paint.to)
			m_host.editPattern([&](Pattern& _p) { _p.setTrig(_track, _step, m_paint.to, 127); });
	}

	void PatternPage::buildRows()
	{
		// The steps of every row, one press: as the Track page's, a press sets or clears the trig and a drag paints
		// the same, the right button chooses steps (on any Tracks) and a drag several, or releases them
		{
			Hit rows;
			rows.r = rowStepsBox(0).getUnion(rowStepsBox(15));
			rows.keepsLocks = true;
			rows.right = true;
			rows.press = [this]
			{
				const auto [t, i] = cellAt(m_host.press().down);
				const int n = m_host.stepPage() * 16 + i;
				const bool choose = m_host.press().mods.isPopupMenu();
				m_paint = {choose, choose ? !m_host.stepChosen(t, n) : !m_host.pattern().step(t, n).trig, t, i};
				paint(t, n);
			};
			rows.drag = [this](float, float)
			{
				const auto [t, i] = cellAt(m_host.press().last);
				const int from = t == m_paint.track ? m_paint.step : i;
				for(int j = std::min(i, from); j <= std::max(i, from); ++j)
					paint(t, m_host.stepPage() * 16 + j);
				m_paint.track = t;
				m_paint.step = i;
			};
			m_host.addHit(std::move(rows));
		}
		for(int t = 0; t < SeqTracks; ++t)
		{
			// Its number shows it on the Track page, its name selects it; its length dragged, DOUBLE on the Track
			// selected, its scale a click to the next
			Hit number;
			number.r = numberBox(t);
			number.keepsLocks = true;
			number.right = true;
			number.press = [this, t, r = number.r]
			{
				if(m_host.press().mods.isPopupMenu())
					trackMenu(t, r);
			};
			number.click = [this, t]
			{
				if(!m_host.press().mods.isPopupMenu())
					m_host.openTrack(t);
			};
			m_host.addHit(std::move(number));
			Hit name;
			name.r = nameBox(t);
			name.keepsLocks = true;
			name.click = [this, t] { m_host.showTrack(t); };
			m_host.addHit(std::move(name));
			Hit length;
			length.r = lengthBox(t);
			dragNumber(length, [this, t] { return m_host.pattern().trackLength[static_cast<size_t>(t)]; },
				[this, t](const int _v)
				{
					m_host.editPattern([t, _v](Pattern& _p) { _p.trackLength[static_cast<size_t>(t)] = _v; });
				}, 1, SeqSteps);
			m_host.addHit(std::move(length));
			if(t == m_host.track())
			{
				Hit twice;
				twice.r = doubleBox(t);
				twice.keepsLocks = true;
				twice.click = [this, t]
				{
					m_host.editPattern([t](Pattern& _p) { _p.doubleTrack(t); });
				};
				m_host.addHit(std::move(twice));
			}
			Hit scale;
			scale.r = scaleBox(t);
			scale.keepsLocks = true;
			scale.click = [this, t]
			{
				m_host.editPattern([t](Pattern& _p)
				{
					auto& s = _p.trackScale[static_cast<size_t>(t)];
					s = static_cast<StepScale>((static_cast<int>(s) + 1) % static_cast<int>(StepScale::Count));
				});
			};
			m_host.addHit(std::move(scale));

			// What a row shows that changes without a layout: its colour and machine; its steps, their marks and
			// Locks, the step playing (its green line under the row); its length and scale
			m_host.watch(rowHeadBox(t),
				[this, t, machine = m_host.trackParameter("machine", t)]
				{
					return mix(static_cast<uint64_t>(processor().trackColour(t)),
						static_cast<uint64_t>(choiceOf(*machine)));
				});
			m_host.watch(rowStepsBox(t).withHeight(v25(RowH + 4)).expanded(v25(1), 0), [this, t]
			{
				const auto& p = m_host.pattern();
				const int page = m_host.stepPage(), length = p.trackLength[static_cast<size_t>(t)];
				uint64_t h = mix(static_cast<uint64_t>(length), static_cast<uint64_t>(processor().playingStep(t) + 1));
				for(int i = 0; i < 16; ++i)
				{
					const int n = page * 16 + i;
					h = hashStep(h, p.step(t, n));
					h = mix(h, (m_host.stepChosen(t, n) ? 1u : 0u) | lockedSections(p, t, n, m_host) << 1);
				}
				return h;
			});
			m_host.watch(lengthBox(t).getUnion(scaleBox(t)).getUnion(doubleBox(t)), [this, t]
			{
				const auto& p = m_host.pattern();
				return mix(static_cast<uint64_t>(p.trackLength[static_cast<size_t>(t)]),
					static_cast<uint64_t>(p.trackScale[static_cast<size_t>(t)]));
			});
		}
	}

	int PatternPage::stepValue(const int _v, const Step& _s) const
	{
		switch(_v)
		{
		case 0: return _s.velocity;
		case 1: return _s.note == NoNote ? -1 : _s.note;
		case 2: return _s.gate;
		case 3: return _s.timing;
		case 4: return _s.ratchets;
		case 5: return _s.ratchetRate;
		case 6: return _s.ratchetVelocity;
		case VCondition: return conditionList().indexOf(_s.condition);
		case VAccent: return _s.accent ? 1 : 0;
		default: return _s.slide ? 1 : 0;
		}
	}

	void PatternPage::setStepValue(const int _v, const int _value)
	{
		const auto chosen = m_host.chosenSteps();
		m_host.editPattern([&](Pattern& _p)
		{
			for(const auto& [t, n] : chosen)
			{
				auto& s = _p.step(t, n);
				switch(_v)
				{
				case 0: s.velocity = static_cast<uint8_t>(_value); break;
				case 1: s.note = _value < 0 ? NoNote : static_cast<uint8_t>(_value); break;
				case 2: s.gate = static_cast<uint16_t>(_value); break;
				case 3: s.timing = static_cast<int8_t>(_value); break;
				case 4: s.ratchets = static_cast<uint8_t>(_value); break;
				case 5: s.ratchetRate = static_cast<uint8_t>(_value); break;
				case 6: s.ratchetVelocity = static_cast<int8_t>(_value); break;
				case VCondition: s.condition = conditionList().conditions[static_cast<size_t>(_value)]; break;
				case VAccent: s.accent = _value != 0; break;
				default: s.slide = _value != 0; break;
				}
			}
		});
	}

	juce::String PatternPage::stepText(const int _v, const int _value) const
	{
		switch(_v)
		{
		case 1: return _value < 0 ? juce::String("track") : noteName(_value);
		case 2:
		{
			if(_value == 0)
				return "inf";
			auto steps = juce::String(_value / static_cast<double>(GateUnits), 3);
			while(steps.containsChar('.') && (steps.endsWithChar('0') || steps.endsWithChar('.')))
				steps = steps.dropLastCharacters(1);
			return steps + (_value == GateUnits ? " step" : " steps");
		}
		case 3: return _value == 0 ? juce::String("0") : signedText(_value) + "/24";
		case 5: return _value == 0 ? juce::String("spread") : juce::String(_value) + " /step";
		case 6: return _value == 0 ? juce::String("0") : signedText(_value);
		case VCondition: return conditionList().names[_value].toLowerCase();
		case VAccent:
		case VSlide: return _value ? "on" : "off";
		default: return juce::String(_value);
		}
	}

	void PatternPage::buildStep()
	{
		// STEP's values, live while steps are chosen: the first's shown, an edit written to every one. A number
		// dragged up (240 px its range's square root's share of 127, Shift five times finer), the wheel a unit, a
		// double-click a new step's; a word: CONDITION its list, ACCENT and SLIDE a click
		if(m_host.chosenSteps().empty())
			return;
		for(int v = 0; v < StepValues; ++v)
		{
			Hit hit;
			hit.r = stepValueBox(v);
			hit.keepsLocks = true;
			const int low = StepRanges[v].low, high = highOf(v);
			const auto current = [this, v]
			{
				const auto chosen = m_host.chosenSteps();
				if(chosen.empty())
					return 0;
				return stepValue(v, m_host.pattern().step(chosen.front().first, chosen.front().second));
			};
			if(v == VCondition)
				hit.click = [this, current, r = hit.r]
				{
					m_host.select(r.getX() + v25(6), r.getBottom(), conditionList().names,
						[current](const int _i) { return _i == current(); },
						[this](const int _i) { setStepValue(VCondition, _i); });
				};
			else if(isWord(v))
				hit.click = [this, v, current] { setStepValue(v, current() ? 0 : 1); };
			else
			{
				hit.cursor = juce::MouseCursor::UpDownResizeCursor;
				hit.press = [this, current, low, high] { m_dragFrom = juce::jlimit(low, high, current()); };
				hit.drag = [this, v, low, high, current](float, float)
				{
					const auto& press = m_host.press();
					const float range = static_cast<float>(high - low);
					const float from = static_cast<float>(m_dragFrom - low) / range;
					const float move = (press.down.y - press.last.y) / v25(press.mods.isShiftDown() ? 1200.0f : 240.0f)
						* std::sqrt(127 / range);
					const int to = juce::jlimit(low, high,
						juce::roundToInt(static_cast<float>(low) + juce::jlimit(0.0f, 1.0f, from + move) * range));
					if(to != current())
						setStepValue(v, to);
				};
				hit.wheel = [this, v, low, high, current](const int _n)
				{
					if(const int to = juce::jlimit(low, high, current() + _n); to != current())
						setStepValue(v, to);
				};
				hit.doubleClick = [this, v] { setStepValue(v, stepValue(v, Step{})); };
			}
			m_host.addHit(std::move(hit));
		}
		// A press elsewhere may empty the steps chosen before the next layout
		m_host.watch(stepValueBox(0).getUnion(stepValueBox(StepValues - 1)), [this]
		{
			const auto chosen = m_host.chosenSteps();
			return chosen.empty() ? 0 : hashStep(1, m_host.pattern().step(chosen.front().first, chosen.front().second));
		});
	}

	void PatternPage::draw(Painter& _p)
	{
		drawHead(_p);
		drawPattern(_p);
		if(m_list == List::Shut)
			drawRows(_p);
		else
			drawList(_p);
		drawStep(_p);
		drawChain(_p);
	}

	void PatternPage::buildPattern()
	{
		// The pattern playing's name opens and shuts the list; its arrows ask for the pattern holding something before
		// or after the one asked for (any pattern where no other holds anything); COPY, PASTE (a second click, its
		// question under it) and DUPLICATE take the pattern playing
		Hit name;
		name.r = patternBox(processor().currentPattern()).getUnion(bankBox());
		name.click = [this] { m_list = m_list == List::Open ? List::Shut : List::Open; };
		m_host.addHit(std::move(name));
		for(const int step : {-1, 1})
		{
			Hit arrow;
			arrow.r = arrowBox(step);
			arrow.click = [this, step]
			{
				const auto& s = processor().sequencer();
				const int current = processor().currentPattern(), from = asked() >= 0 ? asked() : current;
				for(int k = 1; k < SeqPatterns; ++k)
					if(const int i = (from + step * k + SeqPatterns) % SeqPatterns;
						i == current || patternUsed(s.pattern(i)))
					{
						ask(i);
						return;
					}
				ask((from + step + SeqPatterns) % SeqPatterns);
			};
			m_host.addHit(std::move(arrow));
		}
		const std::function<void()> actions[]{[this] { copyPattern(processor().currentPattern()); },
			[this]
			{
				const int current = processor().currentPattern();
				if(m_confirm == current)
					pastePattern(current);
				else if(m_clip)
					m_confirm = current;
			},
			[this] { duplicatePattern(processor().currentPattern()); },
			[this] { m_host.exportPatternMidi(processor().currentPattern()); }};
		for(int a = 0; a < 4; ++a)
		{
			Hit action;
			action.r = actionBox(processor().currentPattern(), a);
			action.keepsLocks = true;
			action.click = actions[static_cast<size_t>(a)];
			// MIDI dragged: the pattern's MIDI file, written first into the instrument's temporary folder, dragged to
			// the host (spec 7); the drag starts once per press
			if(a == 3)
			{
				auto started = std::make_shared<bool>(false);
				action.press = [started] { *started = false; };
				action.drag = [this, started](float, float)
				{
					if(*started)
						return;
					*started = true;
					const int current = processor().currentPattern();
					const auto file = processor().patternMidiForDrag(current, "Pattern " + patternName(current));
					if(file == juce::File())
						m_host.toast("Could not write the pattern's MIDI file", true);
					else
						m_host.dragFileOut(file);
				};
				action.cursor = juce::MouseCursor::DraggingHandCursor;
			}
			m_host.addHit(std::move(action));
		}
		// The bank, the name and the actions follow the pattern playing; what is asked next, the copy, PASTE's question
		m_host.watch({vx(M), vy(60), vx(colX(5) - 8) - vx(M), v25(46)}, [this]
		{
			return mix(mix(static_cast<uint64_t>(processor().currentPattern()), static_cast<uint64_t>(m_clipFrom + 1)),
				static_cast<uint64_t>(m_confirm + 1));
		});
		m_host.watch({vx(colX(6)), vy(60), v25(C), v25(24)}, [this]
		{
			return static_cast<uint64_t>(nextPattern() + 1);
		});
	}

	void PatternPage::buildList()
	{
		// A click asks for a pattern and shuts the list, or from the chain's + adds it to the chain and leaves the list
		// open; a right click lists what can be done to it
		for(int index = 0; index < SeqPatterns; ++index)
		{
			Hit cell;
			cell.r = listBox(index);
			cell.right = true;
			cell.press = [this, index, r = cell.r]
			{
				if(!m_host.press().mods.isPopupMenu())
					return;
				juce::StringArray items;
				std::vector<std::function<void()>> acts;
				const auto add = [&](const juce::String& _item, std::function<void()> _act)
				{
					items.add(_item);
					acts.push_back(std::move(_act));
				};
				add("play next", [this, index] { ask(index); m_list = List::Shut; });
				add("copy", [this, index] { copyPattern(index); });
				if(m_clip)
					add("paste " + patternName(m_clipFrom), [this, index] { pastePattern(index); });
				add("duplicate", [this, index] { duplicatePattern(index); });
				add("add to chain", [this, index] { addToChain(index); });
				add("import...", [this, index]
				{
					m_host.chooseFile("Import into pattern " + patternName(index), "*.edpattern", false,
						[this, index](const juce::File& _f)
						{
							if(processor().importPattern(index, _f))
								m_host.toast("Imported " + _f.getFileNameWithoutExtension() + " in "
									+ patternName(index));
							else
								m_host.toast(_f.getFileName() + " is not a pattern", true);
						});
				});
				add("export...", [this, index]
				{
					m_host.chooseFile("Export pattern " + patternName(index), "*.edpattern", true,
						[this, index](const juce::File& _f)
						{
							const auto file = _f.withFileExtension(".edpattern");
							if(processor().exportPattern(index, file))
								m_host.toast("Exported to " + file.getFileName());
							else
								m_host.toast(file.getFileName() + " could not be written", true);
						});
				});
				m_host.select(r.getX(), r.getBottom(), items, [](int) { return false; },
					[acts](const int _i) { acts[static_cast<size_t>(_i)](); });
			};
			cell.click = [this, index]
			{
				if(m_host.press().mods.isPopupMenu())
					return;
				if(m_list == List::Chain)
				{
					addToChain(index);
					return;
				}
				ask(index);
				m_list = List::Shut;
			};
			m_host.addHit(std::move(cell));
		}
		m_host.watch({vx(M), vy(ListY), v25(1568), v25(20 + 8 * 64)}, [this]
		{
			const auto& s = processor().sequencer();
			uint64_t h = mix(mix(static_cast<uint64_t>(processor().currentPattern()), static_cast<uint64_t>(asked())),
				static_cast<uint64_t>(m_clipFrom + 1));
			for(int i = 0; i < SeqPatterns; ++i)
				h = mix(h, static_cast<uint64_t>(patternUsed(s.pattern(i)) ? 1 + tracksPlaying(s.pattern(i)) : 0));
			return h;
		});
	}

	void PatternPage::buildChain()
	{
		// CHAIN on or off: on, the chain takes over at the end of the pattern playing; off, that pattern plays on
		{
			Hit on;
			on.r = chainSwitchBox();
			on.keepsLocks = true;
			on.right = true;
			on.press = [this, r = on.r]
			{
				if(m_host.press().mods.isPopupMenu())
					m_host.select(r.getX(), r.getBottom(), {"empty"}, [](int) { return false; },
						[this](int) { setChain({}); });
			};
			on.click = [this]
			{
				if(m_host.press().mods.isPopupMenu())
					return;
				// Ending (the pattern playing asked for while the chain plays), a click keeps the chain instead
				const bool playing = processor().chainSlot() >= 0;
				if(playing && asked() != processor().currentPattern())
					processor().endChain();
				else if(processor().sequencer().chainLength() > 0)
					processor().requestChain();
			};
			m_host.addHit(std::move(on));
		}
		// Each entry shown: dragged onto another it moves there, out of the chain's line it leaves the chain (Seq's,
		// ticket 08 of .scratch/lockstep-v25); its repeats (a click one more, back to 1 after 8, the wheel a step),
		// FILL, x removing it, over it
		const int entries = processor().sequencer().chainLength();
		for(int i = 0; i < std::min(entries, ChainShown); ++i)
		{
			Hit entry;
			entry.r = entryBox(i);
			entry.keepsLocks = true;
			entry.drag = [](float, float) {};
			entry.end = [this, i]
			{
				const auto at = m_host.press().last;
				auto c = chainOf(processor().sequencer());
				if(i >= static_cast<int>(c.size()))
					return;
				const auto moved = c[static_cast<size_t>(i)];
				if(at.y < vy(ChainY) - v25(ChainH) || at.y > vy(ChainY) + 2 * v25(ChainH))
				{
					c.erase(c.begin() + i);
					setChain(c);
					return;
				}
				for(int j = 0; j < std::min(static_cast<int>(c.size()), ChainShown); ++j)
				{
					if(j == i || !entryBox(j).contains(at))
						continue;
					c.erase(c.begin() + i);
					c.insert(c.begin() + j, moved);
					setChain(c);
					return;
				}
			};
			m_host.addHit(std::move(entry));
			Hit repeats;
			repeats.r = repeatsBox(i);
			repeats.keepsLocks = true;
			repeats.click = [this, i]
			{
				changeEntry(i, [](ChainEntry& _e) { _e.repeats = static_cast<uint8_t>(_e.repeats % MaxRepeats + 1); });
			};
			repeats.wheel = [this, i](const int _n)
			{
				changeEntry(i, [_n](ChainEntry& _e)
				{
					_e.repeats = static_cast<uint8_t>(juce::jlimit(1, MaxRepeats, _e.repeats + _n));
				});
			};
			m_host.addHit(std::move(repeats));
			Hit fill;
			fill.r = fillBox(i);
			fill.keepsLocks = true;
			fill.click = [this, i] { changeEntry(i, [](ChainEntry& _e) { _e.fill = !_e.fill; }); };
			m_host.addHit(std::move(fill));
			Hit remove;
			remove.r = removeBox(i);
			remove.keepsLocks = true;
			remove.click = [this, i]
			{
				auto c = chainOf(processor().sequencer());
				c.erase(c.begin() + i);
				setChain(c);
			};
			m_host.addHit(std::move(remove));
		}
		// +: the list opened to add patterns to the chain, shut again by a second click
		{
			Hit plus;
			plus.r = plusBox(entries);
			plus.keepsLocks = true;
			plus.click = [this] { m_list = m_list == List::Chain ? List::Shut : List::Chain; };
			m_host.addHit(std::move(plus));
		}
		m_host.watch({vx(M), vy(ChainY - 8), v25(1568), v25(ChainH + 14)}, [this]
		{
			const auto& s = processor().sequencer();
			uint64_t h = mix(mix(static_cast<uint64_t>(processor().chainSlot() + 1),
				static_cast<uint64_t>(processor().chainPass())), static_cast<uint64_t>(processor().currentPattern()));
			h = mix(mix(h, static_cast<uint64_t>(asked())), static_cast<uint64_t>(m_list));
			for(int i = 0; i < s.chainLength(); ++i)
				h = mix(h, static_cast<uint64_t>(s.chainEntry(i).pattern | s.chainEntry(i).repeats << 8
					| (s.chainEntry(i).fill ? 1 << 16 : 0)));
			return mix(h, static_cast<uint64_t>(s.chainLength()));
		});
	}

	void PatternPage::drawPattern(Painter& _p)
	{
		// The bank's letter in its box, the arrows, the pattern playing (underlined while the list is open), COPY,
		// PASTE (dim while nothing is copied) and its question, DUPLICATE; NEXT and the pattern that plays next, framed
		const int current = processor().currentPattern();
		const auto bank = bankBox();
		_p.rect(bank.getX(), bank.getY(), bank.getWidth(), bank.getHeight(), look::ink, v25(2));
		_p.textV25(bank.getCentreX(), vy(78), juce::String::charToString(static_cast<juce::juce_wchar>('A'
			+ current / 16)), 13, look::black, 600, Align::Centre);
		_p.textV25(vx(M + 36), vy(79), juce::String::fromUTF8("\xe2\x80\xb9"), 22, look::mid, 500);
		_p.textV25(vx(M + 54), vy(79), juce::String::fromUTF8("\xe2\x80\xba"), 22, look::mid, 500);
		const auto name = patternName(current);
		_p.textV25(vx(M + 76), vy(78), name, 18, look::ink, 600);
		if(m_list == List::Open)
			_p.rect(vx(M + 76), vy(81), Painter::widthV25(name, 18, 600), v25(1), look::ink);
		for(int a = 0; a < 4; ++a)
		{
			const auto b = actionBox(current, a);
			const bool live = a != 1 || m_clip != nullptr;
			_p.textV25(b.getX() + v25(2), vy(77), ActionNames[a], 13, live ? look::ink : look::low, 600);
			if(a == 1 && m_confirm == current)
				_p.textV25(b.getX() + v25(2), vy(98), "paste over " + name + "? click again", 13, look::ink, 500);
		}
		if(const int next = nextPattern(); next >= 0)
		{
			_p.textV25(vx(colX(6)), vy(HeadBase), "next", 13, look::mid);
			const auto w = Painter::widthV25(patternName(next), 13, 600);
			_p.textV25(vx(colX(6) + 38), vy(HeadBase), patternName(next), 13, look::ink, 600);
			_p.frame(vx(colX(6) + 35), vy(HeadBase - 13), w + v25(6), v25(17), look::ink, 0, v25(1));
		}
	}

	void PatternPage::drawList(Painter& _p)
	{
		// The banks a row each, their patterns: the one playing underlined, the one asked for framed, the one copied
		// marked, one holding nothing dim and "empty", one holding steps the Tracks it plays
		const auto& s = processor().sequencer();
		const int current = processor().currentPattern(), want = asked();
		_p.rect(vx(M), vy(ListY), v25(1568), v25(2), look::ink);
		for(int b = 0; b < 8; ++b)
		{
			const float y = ListY + 20 + 64 * static_cast<float>(b);
			_p.textV25(vx(M), vy(y + 28), juce::String::charToString(static_cast<juce::juce_wchar>('A' + b)), 22,
				look::mid, 600);
			for(int i = 0; i < 16; ++i)
			{
				const int index = b * 16 + i;
				const auto& p = s.pattern(index);
				const bool used = patternUsed(p);
				const auto name = patternName(index);
				const float x = vx(pstepX(i)), w = Painter::widthV25(name, 14, 600);
				_p.textV25(x, vy(y + 22), name, 14, used || index == current ? look::ink : look::low, 600);
				if(index == current)
					_p.rect(x, vy(y + 25), w, v25(1), look::ink);
				if(index == want && index != current)
					_p.frame(x - v25(3), vy(y + 6), w + v25(6), v25(20), look::ink, 0, v25(1));
				if(index == m_clipFrom && m_clip)
					_p.textV25(x + w + v25(8), vy(y + 22), "copied", 12, look::mid, 500);
				const int tracks = used ? tracksPlaying(p) : 0;
				_p.textV25(x, vy(y + 42), !used ? juce::String("empty") : tracks == 1 ? juce::String("1 track")
					: juce::String(tracks) + " tracks", 12, used ? look::mid : look::low, 500);
			}
		}
	}

	void PatternPage::drawChain(Painter& _p)
	{
		// CHAIN on or off; its entries in order, the one playing filled with its pass (1/2) and a green line under it,
		// the next framed, seven shown and the rest counted; +, lit while it adds
		const auto& s = processor().sequencer();
		const int slot = processor().chainSlot(), entries = s.chainLength();
		const bool on = slot >= 0, ending = on && asked() == processor().currentPattern();
		_p.rect(vx(M), vy(784), v25(1568), v25(1), look::hair);
		_p.textV25(vx(M), vy(ChainBase), "chain", 13, look::mid);
		_p.textV25(vx(M + 44), vy(ChainBase), ending ? "ends" : on ? "on" : "off", 13, on && !ending ? look::ink
			: look::mid, 600);
		const int nextAt = nextSlot();
		const juce::Colour off{0xff8C8C88}, dim{0xff767672}, edge{0xff5A5A58};
		for(int i = 0; i < std::min(entries, ChainShown); ++i)
		{
			const auto& e = s.chainEntry(i);
			const auto b = entryBox(i);
			const bool playing = i == slot && e.pattern == processor().currentPattern();
			const auto ink = playing ? look::black : on ? look::ink : off;
			if(playing)
			{
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, v25(3));
				_p.rect(b.getX(), b.getBottom() + v25(2), b.getWidth(), v25(2), look::green);
			}
			else
			{
				const bool next = i == nextAt;
				const float line = v25(next ? 2.0f : 1.0f);
				const auto r = b.reduced(line / 2);
				_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(), next ? look::ink : edge, v25(3), line);
			}
			const float x = b.getX(), base = vy(ChainY + 18);
			_p.textV25(x + v25(8), base, patternName(e.pattern), 13, ink, 600);
			_p.textV25(x + v25(44), base, playing ? juce::String(processor().chainPass() + 1) + "/"
				+ juce::String(e.repeats) : juce::String::fromUTF8("\xc3\x97") + juce::String(e.repeats), 13,
				e.repeats > 1 || playing ? ink : dim, 600);
			_p.textV25(x + v25(82), base, "fill", 13, e.fill ? ink : playing ? edge : dim, 600);
			_p.textV25(x + v25(EntryW - 18), base, juce::String::fromUTF8("\xc3\x97"), 15, playing ? look::black : off,
				600);
		}
		if(entries > ChainShown)
			_p.textV25(vx(pstepX(14) + 8), vy(ChainY + 18), "+" + juce::String(entries - ChainShown) + " more", 13,
				look::mid, 600);
		const auto plus = plusBox(entries);
		const bool adding = m_list == List::Chain;
		if(adding)
			_p.rect(plus.getX(), plus.getY(), plus.getWidth(), plus.getHeight(), look::ink, v25(3));
		else
		{
			const auto r = plus.reduced(v25(0.5f));
			_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(), edge, v25(3), v25(1));
		}
		_p.textV25(plus.getCentreX(), vy(ChainY + 19), "+", 15, adding ? look::black : entries < MaxChain ? look::ink
			: look::low, 600, Align::Centre);
	}

	void PatternPage::drawHead(Painter& _p)
	{
		// SWING; the steps' pages, the one shown underlined, those no Track reaches dim; the common length, AUTO or
		// fixed; DOUBLE ALL, dim where no Track can
		const auto& p = m_host.pattern();
		_p.textV25(vx(colX(5)), vy(HeadBase), "swing", 13, look::mid);
		_p.textV25(vx(colX(5) + 42), vy(HeadBase), juce::String(p.swing) + " %", 13, look::ink, 600);
		_p.textV25(vx(colX(7)), vy(HeadBase), "steps", 13, look::mid);
		int longest = 0, shortest = SeqSteps;
		for(const int n : p.trackLength)
		{
			longest = std::max(longest, n);
			shortest = std::min(shortest, n);
		}
		for(int pg = 0; pg < 4; ++pg)
		{
			const auto label = pageLabel(pg);
			const bool on = pg == m_host.stepPage(), used = pg * 16 < longest;
			const float x = pageBox(pg).getX();
			_p.textV25(x, vy(HeadBase), label, 13, on || used ? look::ink : look::low, on ? 600 : 500);
			if(on)
				_p.rect(x, vy(HeadBase + 3), Painter::widthV25(label, 13, 600), v25(1), look::ink);
		}
		_p.textV25(vx(colX(10) + 40), vy(HeadBase), "length", 13, look::mid);
		_p.textV25(vx(colX(10) + 86), vy(HeadBase), (p.masterLength == Pattern::AutoLength ? "auto " : "")
			+ juce::String(p.length()), 13, look::ink, 600);
		_p.textV25(vx(colX(11) + 20), vy(HeadBase), "double all", 13, 2 * shortest <= SeqSteps ? look::mid : look::low,
			600);

		// The steps' numbers on a band per beat of four, centred over their column; the last column's titles: the rows'
		if(m_list != List::Shut)
			return;
		for(int i = 0; i < 16; ++i)
		{
			if(i % 4 == 0)
				_p.rect(vx(pstepX(i)), vy(111), v25(4 * PW + 3 * 6), v25(17), look::hair, v25(2));
			_p.textV25(vx(pstepX(i) + PW / 2), vy(124), juce::String(m_host.stepPage() * 16 + i + 1), 13, look::mid,
				600, Align::Centre);
		}
		_p.textV25(vx(colX(11)), vy(124), "length", 12, look::mid);
		_p.textV25(vx(colX(11) + 76), vy(124), "scale", 12, look::mid);
	}

	void PatternPage::drawRows(Painter& _p)
	{
		// Each Track: its colour, full for the Track selected, its number and name; its steps as the Track page's (a
		// trig filled with its marks in black, an empty step outlined, past its length dim, chosen a red bar on top, a
		// mark a section it locks, the step playing half lit and a green line under it); its length, DOUBLE on the
		// Track selected, its scale
		const auto& p = m_host.pattern();
		const juce::Colour filled{0xffF2F2EE}, filledPast{0xff5A5A58}, edge{0xff5A5A58}, edgePast{0xff1E1E1D};
		const juce::Colour lit{0xff3A3A38};
		for(int t = 0; t < SeqTracks; ++t)
		{
			const float y = rowY(t);
			const bool selected = t == m_host.track();
			const int length = p.trackLength[static_cast<size_t>(t)], playing = processor().playingStep(t);
			if(!_p.misses(rowHeadBox(t)))
			{
				_p.rect(vx(M), vy(y), v25(3), v25(RowH),
					trackHue(processor().trackColour(t)).c[0].withAlpha(selected ? 1.0f : 0.45f));
				_p.textV25(vx(M + 10), vy(y + 18), juce::String(t + 1), 14, selected ? look::ink : look::mid, 600);
				_p.textV25(vx(M + 32), vy(y + 18), fit(sentence(m_host.machineName(t)), 12, nameBox(t).getWidth()), 12,
					selected ? look::ink : look::mid);
			}
			for(int i = 0; i < 16; ++i)
			{
				const int n = m_host.stepPage() * 16 + i;
				const auto b = cellBox(t, i);
				if(_p.misses(b.withHeight(v25(RowH + 4))))
					continue;
				const auto& s = p.step(t, n);
				const bool past = n >= length;
				if(s.trig)
				{
					_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), past ? filledPast : filled, v25(3));
					if(const auto marks = marksOf(s); marks.isNotEmpty())
						_p.textV25(b.getX() + v25(5), b.getY() + v25(15), marks, 11, look::black, 600);
				}
				else
				{
					if(n == playing)
						_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), lit, v25(3));
					const auto r = b.reduced(v25(0.5f));
					_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(), past ? edgePast : edge, v25(3), v25(1));
				}
				if(m_host.stepChosen(t, n))
					_p.rect(b.getX(), b.getY(), b.getWidth(), v25(4), colour::lock, v25(1.5f));
				const auto sections = lockedSections(p, t, n, m_host);
				for(int sec = 0, k = 0; sec < 9; ++sec)
					if(sections & 1u << sec)
						_p.rect(b.getX() + v25(5 + 12 * static_cast<float>(k++)), b.getBottom() - v25(6), v25(9),
							v25(3), familyColour(sec));
				if(n == playing)
					_p.rect(b.getX(), b.getBottom() + v25(1), b.getWidth(), v25(2), look::green);
			}
			_p.textV25(vx(colX(11)), vy(y + 18), juce::String(length), 15, look::ink, 600);
			if(selected)
				_p.textV25(vx(colX(11) + 24), vy(y + 17), "double", 13, 2 * length <= SeqSteps ? look::mid : look::low,
					600);
			const auto scale = ScaleNames[static_cast<int>(p.trackScale[static_cast<size_t>(t)])];
			_p.textV25(vx(colX(11) + 76), vy(y + 18), scale, 15, look::ink, 600);
		}
	}

	void PatternPage::drawStep(Painter& _p)
	{
		// STEP: its rule and title lit while steps are chosen; which Tracks and steps; its values, the first step's,
		// dim and waiting while none is chosen
		const auto chosen = m_host.chosenSteps();
		const bool any = !chosen.empty();
		_p.rect(vx(M), vy(StepY), v25(1568), v25(2), any ? look::ink : juce::Colour(0xff2A2A28));
		_p.textV25(vx(M), vy(StepY + 22), "STEP", 14, any ? look::ink : look::mid, 600);
		if(any)
		{
			std::set<int> tracks;
			for(const auto& c : chosen)
				tracks.insert(c.first);
			juce::StringArray trackWords, stepWords;
			for(const int t : tracks)
				trackWords.add(juce::String(t + 1));
			for(const auto& [t, n] : chosen)
				stepWords.add((tracks.size() > 1 ? juce::String(t + 1) + "." : juce::String()) + juce::String(n + 1));
			float x = vx(M);
			const std::pair<juce::String, juce::String> lines[]{
				{tracks.size() > 1 ? "tracks" : "track", trackWords.joinIntoString(", ")},
				{chosen.size() > 1 ? "steps" : "step", stepWords.joinIntoString(", ")}};
			for(const auto& [label, words] : lines)
			{
				_p.textV25(x, vy(StepY + 42), label, 13, look::mid);
				x += Painter::widthV25(label, 13, 500) + v25(4);
				_p.textV25(x, vy(StepY + 42), words, 13, look::ink, 600);
				x += Painter::widthV25(words, 13, 600) + v25(16);
			}
		}
		const Step shown = any ? m_host.pattern().step(chosen.front().first, chosen.front().second) : Step{};
		for(int v = 0; v < StepValues; ++v)
		{
			const float x = vx(colX(v));
			const int value = stepValue(v, shown);
			_p.textV25(x, vy(StepValuesY + 18), StepValueNames[v], 14, any ? look::mid : look::low);
			_p.textV25(x, vy(StepValuesY + 46), stepText(v, value), 26, any ? look::ink : look::low, 400);
			if(isWord(v))
				continue;
			const float w = v25(C - 12), gy = vy(StepValuesY + 54);
			const auto& range = StepRanges[v];
			const float at = static_cast<float>(juce::jlimit(range.low, range.high, value) - range.low)
				/ static_cast<float>(range.high - range.low);
			const float from = range.bipolar ? 0.5f : 0.0f;
			const float a = std::min(from, at), b = std::max(from, at);
			_p.rect(x, gy, w, v25(2), juce::Colour(0xff1E1E1D));
			_p.rect(x + a * w, gy, std::max(v25(2), (b - a) * w), v25(2), any ? look::mid : juce::Colour(0xff2A2A28));
		}
	}
}
