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

	void PatternPage::build()
	{
		buildHead();
		buildRows();
		buildStep();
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
				m_host.follow(false);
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
			number.click = [this, t] { m_host.openTrack(t); };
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
		drawRows(_p);
		drawStep(_p);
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

		// The steps' numbers on a band per beat of four, centred over their column; the last column's titles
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
