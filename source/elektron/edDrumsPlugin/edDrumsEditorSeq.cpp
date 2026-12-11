#include "edDrumsEditorSeq.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"

// The Seq page: a Track's Detail (its header, its trig row, its lanes, the step's values, + LOCK's menu), the tracks
// (every Track a row of steps) and the patterns (the 128, the chain): their geometry, their areas for tests, their
// lists, their cells and their drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	namespace
	{
		// Seq in the v17 grammar (ticket 03 of .scratch/lockstep-redesign, mockup concepts/v17-seq.html, in its
		// pixels). Its header: the page's name, the tabs (tracks, patterns) or the Track opened, the pattern's four
		// values from x 300 (400 on a Track), 120 apart, each its name in 12 px and its value 6.5 px a letter later;
		// the actions after
		const char* const SeqFields[]{"pattern", "length", "scale", "swing"};
		float seqFieldX(const bool _detail, const int _i)
		{
			return (_detail ? 400.0f : 300.0f) + static_cast<float>(_i) * 120;
		}
		float seqValueX(const bool _detail, const int _i)
		{
			return seqFieldX(_detail, _i) + static_cast<float>(std::strlen(SeqFields[_i])) * 6.5f + 8;
		}
		juce::Rectangle<float> seqFieldBox(const bool _detail, const int _i)
		{
			return {sx(seqFieldX(_detail, _i)), sy(17), 110.0f / 3, 6};
		}
		// LIVE (its ring), COPY, PASTE, CLEAR, SHIFT, FILL: from x 822 (920 on a Track)
		const char* const SeqActions[]{"live", "copy", "paste", "clear", "shift", "fill"};
		float seqActionX(const bool _detail, const int _i)
		{
			const float offsets[]{12, 62, 108, 158, 204, 248};
			return (_detail ? 920.0f : 822.0f) + offsets[_i];
		}
		juce::Rectangle<float> seqActionBox(const bool _detail, const int _i)
		{
			const float x = seqActionX(_detail, _i) - (_i == 0 ? 19 : 2);
			return {sx(x), sy(17), (_i == 0 ? 50.0f : 42.0f) / 3, 6};
		}
		const juce::Rectangle<float> SeqBackBox{sx(238), sy(19), 26, 5};
		std::vector<juce::Rectangle<float>> seqTabBoxes()
		{
			return Painter::wordBoxes(sx(80), sy(31), {"tracks", "patterns"}, Px{16}, WordGap);
		}

		// A Track's detail: its 16 steps of the page, 74 px wide, 8 apart and a group of four 8 more
		float trigX(const int _i)
		{
			return sx(16 + static_cast<float>(_i * 82 + _i / 4 * 8));
		}
		juce::Rectangle<float> trigBox(const int _i)
		{
			return {trigX(_i), sy(52), 74.0f / 3, 70.0f / 3};
		}
		const juce::Rectangle<float> TrigRow{sx(16), sy(52), (15 * 82 + 24 + 74) / 3.0f, 70.0f / 3};
		int trigAt(const float _x)
		{
			const float px = (_x - ScreenX) * 3 - 16;
			const int g = juce::jlimit(0, 3, static_cast<int>(std::floor(px / 336)));
			return g * 4 + juce::jlimit(0, 3, static_cast<int>(std::floor((px - static_cast<float>(g) * 336) / 82)));
		}
		// A step's number under it, a click on which chooses it
		juce::Rectangle<float> stepNumberBox(const int _i)
		{
			return {trigX(_i), sy(126), 74.0f / 3, 22.0f / 3};
		}
		// The lock lanes, three a page from y 158, 50 apart: the name, the X at 112, the lane from 130 to the right
		// edge (16 steps of its own), a hairline under it; and what the + LOCK menu lays out: ten columns of rows of
		// 8.6 mm
		constexpr int Lanes = 3, MenuRows = 13;
		constexpr float LaneY0 = 158, LanePitch = 50, MenuY = 86, MenuRow = 8.6f;
		float laneTop(const int _row)
		{
			return LaneY0 + static_cast<float>(_row) * LanePitch;
		}
		juce::Rectangle<float> laneBox(const int _row)
		{
			return {sx(130), sy(laneTop(_row) + 6), 1252.0f / 3, 12};
		}
		juce::Rectangle<float> laneDeleteBox(const int _row)
		{
			return {sx(106), sy(laneTop(_row) + 16), 6, 6.5f};
		}
		juce::Rectangle<float> addLockBox()
		{
			return {sx(14), sy(324) - Painter::capOf(Px{14}) - 1.5f, Painter::textWidth("+ lock", Px{14}, 600) + 1.5f,
				Painter::capOf(Px{14}) + 3};
		}
		const juce::Rectangle<float> LanesBox{sx(68), sy(312), 40, 5};
		// The step chosen: its line, COPY and PASTE, its eight values on two rows of four
		const juce::Rectangle<float> StepCopyBox{sx(218), sy(349), 14, 5.5f}, StepPasteBox{sx(262), sy(349), 14, 5.5f};
		juce::Rectangle<float> stepFieldBox(const int _i)
		{
			const float cw = 1366.0f / 4;
			return {sx(16 + static_cast<float>(_i % 4) * cw), sy(388 + static_cast<float>(_i / 4) * 126), (cw - 20) / 3,
				110.0f / 3};
		}
		const char* const StepFieldNames[]{"note", "length", "condition", "micro", "ratchet", "speed", "vel curve",
			"velocity"};
		// VEL, ACCENT, SLIDE at the foot: what the steps show and a click on them sets
		std::vector<juce::Rectangle<float>> seqModeBoxes()
		{
			return Painter::wordBoxes(sx(16), sy(692 - 14), {"vel", "accent", "slide"}, Px{16}, WordGap);
		}
		// A lane's colour: its section's, as Sound draws it
		juce::Colour laneColour(const juce::String& _section)
		{
			static const std::pair<const char*, int> sections[]{{"VOICE", 0}, {"SAMPLE LAYER", 1}, {"FILTER", 2},
				{"AMP", 3}, {"EQ", 4}, {"DRIVE 1", 5}, {"DRIVE 2", 5}, {"LFO 1", 6}, {"LFO 2", 7}, {"SENDS", 8}};
			for(const auto& [name, section] : sections)
				if(_section == name)
					return soundColour(section);
			return look::mid;
		}
		// _text cut to _width mm at a size in px
		juce::String fittedPx(juce::String _text, const Px _size, const float _width, const int _weight = 500)
		{
			while(_text.isNotEmpty() && Painter::textWidth(_text, _size, _weight) > _width)
				_text = _text.dropLastCharacters(1);
			return _text;
		}
		// A word in lower case, a value with a digit as it is
		juce::String lowerWord(const juce::String& _s)
		{
			return _s.containsAnyOf("0123456789") ? _s : _s.toLowerCase();
		}

		// A Track parameter's block, as Sound names it: its hue, its name, its column in the + LOCK menu (VOICE takes
		// two)
		struct LaneSection
		{
			const Hue* hue;
			const char* name;
			int column;
		};
		LaneSection laneSection(const juce::String& _id)
		{
			// The last that matches: "_amp_mode" holds "_m" too
			static const std::pair<const char*, LaneSection> sections[]{{"_m", {&hue::k, "VOICE", 0}},
				{"_note", {&hue::k, "VOICE", 0}}, {"_drv1", {&hue::a, "DRIVE 1", 2}},
				{"_drv2", {&hue::a, "DRIVE 2", 3}},
				{"_flt", {&hue::s, "FILTER", 4}}, {"_fenv", {&hue::s, "FILTER", 4}}, {"_band", {&hue::b, "EQ", 5}},
				{"_amp", {&hue::p, "AMP", 6}}, {"_vel", {&hue::p, "AMP", 6}}, {"_level", {&hue::p, "AMP", 6}},
				{"_pan", {&hue::p, "AMP", 6}}, {"_accent", {&hue::p, "AMP", 6}}, {"_lfo1", {&hue::y, "LFO 1", 7}},
				{"_lfo2", {&hue::m, "LFO 2", 8}}, {"_send", {&hue::w, "SENDS", 9}},
				{"_layer", {&hue::g, "SAMPLE LAYER", 2}}};
			LaneSection found{&hue::t, "", 0};
			for(const auto& s : sections)
				if(_id.contains(s.first))
					found = s.second;
			return found;
		}

		// A sample's name without its file's extension, as the SAMPLE lane shows it
		juce::String withoutExtension(const juce::String& _name)
		{
			return _name.containsChar('.') ? _name.upToLastOccurrenceOf(".", false, false) : _name;
		}

		const juce::StringArray scaleNames{"1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X"};
		// The pattern's length (t-ui-spec, common length)
		const juce::StringArray lengthChoices{"4", "8", "12", "16", "24", "32", "48", "64", "96", "128", "256", "512"};

		// A step's lists: a value each, its name in the same place
		struct StepList
		{
			std::vector<int> values;
			juce::StringArray names;
			int indexOf(const int _v) const
			{
				for(size_t i = 0; i < values.size(); ++i)
					if(values[i] == _v)
						return static_cast<int>(i);
				return 0;
			}
			int stepped(const int _v, const int _n) const
			{
				return values[static_cast<size_t>(juce::jlimit(0, static_cast<int>(values.size()) - 1,
					indexOf(_v) + _n))];
			}
		};
		// NOTE: the Track's own, then C1 to C7 (MIDI 24 to 96, C4 the Note's default of 60)
		const StepList& noteList()
		{
			static const StepList list = []
			{
				StepList l{{NoNote}, {"TRACK"}};
				const char* names[]{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
				for(int n = 24; n <= 96; ++n)
				{
					l.values.push_back(n);
					l.names.add(juce::String(names[n % 12]) + juce::String(n / 12 - 1));
				}
				return l;
			}();
			return list;
		}
		// DURATION in 8ths of a step, Elektron's lengths that fall on them, INF for none
		const StepList& gateList()
		{
			static const StepList list = []
			{
				StepList l{{0}, {"INF"}};
				for(const int g : {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512})
				{
					l.values.push_back(g);
					const juce::String steps = g % GateUnits == 0 ? juce::String(g / GateUnits)
						: g == 12 ? juce::String("1.5") : juce::String(g) + "/" + juce::String(GateUnits);
					l.names.add(g == 2 ? "1/4 STEP" : g == 4 ? "1/2 STEP" : g == 6 ? "3/4 STEP"
						: steps + (g == GateUnits ? " STEP" : g < GateUnits ? " STEP" : " STEPS"));
				}
				return l;
			}();
			return list;
		}
		const StepList& microList()
		{
			static const StepList list = []
			{
				StepList l;
				for(int m = -(TimingUnits - 1); m < TimingUnits; ++m)
				{
					l.values.push_back(m);
					l.names.add(m == 0 ? juce::String("0") : (m > 0 ? "+" : juce::String::fromUTF8("\xe2\x88\x92"))
						+ juce::String(std::abs(m)) + " / 24");
				}
				return l;
			}();
			return list;
		}
		const StepList& ratchetList()
		{
			static const StepList list{{1, 2, 3, 4, 5, 6, 7, 8}, {"1", "2", "3", "4", "5", "6", "7", "8"}};
			return list;
		}
		// SPEED: the ratchet's Hits spread over the step, or so many a step
		const StepList& speedList()
		{
			static const StepList list = []
			{
				StepList l{{0}, {"SPREAD"}};
				for(int r = 2; r <= 16; ++r)
				{
					l.values.push_back(r);
					l.names.add(juce::String(r) + " / STEP");
				}
				return l;
			}();
			return list;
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
		const ConditionList& conditionList()
		{
			static const ConditionList list;
			return list;
		}

		// The Lock of parameter _parameter on _track's step _step, nullptr for none (Pattern::setLock keeps one a
		// parameter)
		// The steps of _track's 64 that hold a Lock of _parameter
		int lockCount(const Pattern& _p, const int _track, const int _parameter)
		{
			int n = 0;
			for(int s = 0; s < SeqSteps; ++s)
				n += lockAt(_p, _track, s, _parameter) ? 1 : 0;
			return n;
		}
	}

	// ---- Seq, Detail ----

	std::vector<int> SeqPage::lockLineList() const
	{
		std::vector<int> lines;
		const auto& p = m_host.pattern();
		for(int s = 0; s < SeqSteps; ++s)
		{
			const auto* locks = p.locks(m_host.track(), s);
			for(int i = 0; locks && i < p.step(m_host.track(), s).lockCount; ++i)
				if(std::find(lines.begin(), lines.end(), locks[i].parameter) == lines.end())
					lines.push_back(locks[i].parameter);
		}
		for(const int l : m_lockLines[static_cast<size_t>(m_host.track())])
			if(std::find(lines.begin(), lines.end(), l) == lines.end())
				lines.push_back(l);
		return lines;
	}

	// What the Processor plays on each step, from the same rules (Locks::lane)
	std::vector<SeqPage::LaneStep> SeqPage::laneSteps(const int _line, int* _locks) const
	{
		if(isSampleLock(_line))
		{
			std::vector<LaneStep> steps(static_cast<size_t>(SeqSteps), {0.0f, 0.0f, false});
			int count = 0;
			for(int s = 0; s < SeqSteps; ++s)
				if(lockAt(m_host.pattern(), m_host.track(), s, _line))
				{
					steps[static_cast<size_t>(s)].locked = true;
					++count;
				}
			if(_locks)
				*_locks = count;
			return steps;
		}
		auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]);
		if(!rp)
		{
			if(_locks)
				*_locks = 0;
			return std::vector<LaneStep>(static_cast<size_t>(SeqSteps), {0.0f, 0.0f, false});
		}
		return processor().locks().lane(m_host.pattern(), m_host.track(), _line, rp->getValue(),
			[rp](const float _v) { return rp->convertTo0to1(_v); }, _locks);
	}

	// The header of Seq's three views (v17-seq.html): the tabs or the way back, PATTERN (the host's parameter), the
	// pattern's LENGTH, the Track's SCALE, SWING, then LIVE and the Track's COPY, PASTE, CLEAR, SHIFT, and FILL
	void SeqPage::buildSeqTop(const bool _detail)
	{
		if(_detail)
		{
			Hit back;
			back.r = SeqBackBox;
			back.click = [this] { m_seqTab = 1; };
			m_host.addHit(std::move(back));
		}
		else
		{
			const auto tabs = seqTabBoxes();
			for(int i = 0; i < 2; ++i)
			{
				Hit tab;
				tab.r = tabs[static_cast<size_t>(i)];
				tab.click = [this, i] { m_seqTab = i + 1; };
				m_host.addHit(std::move(tab));
			}
		}
		{
			Cell pat = cellOf(processor().parameter("pattern"), "", sx(seqValueX(_detail, 0)),
				sy(31) - Painter::capOf(Px{16}), 16, hue::t, "");
			pat.look = Look::Name;
			pat.format = Format::Pattern;
			pat.h = Painter::capOf(Px{16}) + 1;
			m_host.addCell(pat);
		}
		const auto field = [this, _detail](const int _i, std::function<void(int)> _steps, std::function<void()> _click,
			std::function<void()> _doubleClick = {})
		{
			Hit h;
			h.doubleClick = std::move(_doubleClick);
			h.r = seqFieldBox(_detail, _i);
			h.stepMm = 1.2f;
			h.steps = std::move(_steps);
			h.click = std::move(_click);
			h.cursor = juce::MouseCursor::LeftRightResizeCursor;
			m_host.addHit(std::move(h));
		};
		const float listY = sy(36);
		field(1, [this](const int _n)
		{
			m_host.editPattern([&](Pattern& _p) { _p.masterLength = juce::jlimit(1, SeqMaxLength, _p.length() + _n); });
		}, [this, _detail, listY]
		{
			m_host.select(sx(seqValueX(_detail, 1)), listY, lengthChoices,
				[this](const int _i) { return m_host.pattern().length() == lengthChoices[_i].getIntValue(); },
				[this](const int _i)
				{
					m_host.editPattern([&](Pattern& _p) { _p.masterLength = lengthChoices[_i].getIntValue(); });
				});
			// Dropped from the field: its name kept, the entries under its value
			m_host.selectInPlace(SeqFields[1], sx(seqFieldX(_detail, 1)), sy(31), 12, seqFieldBox(_detail, 1));
		},
		// Back to zero: the automatic length (t-ui-spec)
		[this] { m_host.editPattern([](Pattern& _p) { _p.masterLength = Pattern::AutoLength; }); });
		field(2, [this](const int _n)
		{
			m_host.editPattern([&](Pattern& _p)
			{
				auto& s = _p.trackScale[static_cast<size_t>(m_host.track())];
				s = static_cast<StepScale>(juce::jlimit(0, static_cast<int>(StepScale::Count) - 1, static_cast<int>(s)
					+ _n));
			});
		}, [this, _detail, listY]
		{
			m_host.select(sx(seqValueX(_detail, 2)), listY, scaleNames,
				[this](const int _i)
				{
					return static_cast<int>(m_host.pattern().trackScale[static_cast<size_t>(m_host.track())]) == _i;
				},
				[this](const int _i) { m_host.editPattern([&](Pattern& _p) {
					_p.trackScale[static_cast<size_t>(m_host.track())] = static_cast<StepScale>(_i); }); });
			m_host.selectInPlace(SeqFields[2], sx(seqFieldX(_detail, 2)), sy(31), 12, seqFieldBox(_detail, 2));
		});
		field(3, [this](const int _n) { m_host.editPattern([&](Pattern& _p) { _p.swing = juce::jlimit(50, 80, _p.swing
			+ _n); }); },
			{});

		// LIVE (spec 7): the host's notes and the gestures recorded on the steps while the transport plays; COPY,
		// PASTE, CLEAR, SHIFT: the Track shown in the pattern playing, COPY and PASTE in Detail its page of 16 steps
		// shown (ticket 40: a pattern grown by a page copied); FILL: the pattern's fill conditions while it is on
		const std::array<std::function<void()>, 6> actions{
			[this] { processor().setLive(!processor().live()); },
			[this, _detail]
			{
				if(_detail)
				{
					m_pageClipboard = std::make_unique<Pattern>(m_host.pattern());
					m_pageTrack = m_host.track();
					m_pageCopied = m_host.stepPage();
					m_host.toast("Steps " + juce::String(m_pageCopied * 16 + 1) + "-"
						+ juce::String(m_pageCopied * 16 + 16) + " of Track " + juce::String(m_pageTrack + 1)
						+ " copied");
					return;
				}
				m_trackClipboard = std::make_unique<Pattern>(m_host.pattern());
				m_host.toast("Track " + juce::String(m_host.track() + 1) + " copied");
			},
			[this, _detail]
			{
				if(_detail)
				{
					if(!m_pageClipboard)
						return;
					const Pattern from = *m_pageClipboard;
					const int track = m_host.track(), to = m_host.stepPage() * 16, at = m_pageCopied * 16;
					// Each step with its Locks, as SHIFT moves them
					m_host.editPattern([&](Pattern& _p) { _p.copyStepsFrom(from, m_pageTrack, at, track, to, 16); });
					return;
				}
				if(!m_trackClipboard)
					return;
				const Pattern from = *m_trackClipboard;
				m_host.editPattern([&](Pattern& _p) { _p.copyTrackFrom(from, m_host.track(), m_host.track()); });
			},
			[this] { m_host.editPattern([&](Pattern& _p) { _p.clearTrack(m_host.track()); }); },
			[this]
			{
				// Each step one later, the last first, inside the Track's length, Locks with their step
				const Pattern from = m_host.pattern();
				const int len = from.trackLength[static_cast<size_t>(m_host.track())];
				m_host.editPattern([&](Pattern& _p)
				{
					for(int s = 0; s < len; ++s)
					{
						const int src = (s + len - 1) % len;
						auto& d = _p.step(m_host.track(), s);
						const auto& o = from.step(m_host.track(), src);
						const auto* locks = from.locks(m_host.track(), src);
						std::vector<Lock> copy(locks, locks + (locks ? o.lockCount : 0));
						d = o;
						d.lockCount = 0;
						for(const auto& l : copy)
							_p.setLock(m_host.track(), s, l);
						d.trig = o.trig;
					}
				});
			},
			[this]
			{
				const bool on = !processor().sequencer().fill();
				processor().editSequencer([on](Sequencer& _s) { _s.setFill(on); });
			}};
		// On the patterns tab COPY, PASTE and CLEAR take the pattern chosen, and SHIFT is not there
		const std::array<std::function<void()>, 3> patternActions{
			[this]
			{
				m_patternClipboard = std::make_unique<Pattern>(processor().sequencer().pattern(m_patternSel));
				m_host.toast("Pattern " + patternName(m_patternSel) + " copied");
			},
			[this]
			{
				if(!m_patternClipboard)
					return;
				const Pattern from = *m_patternClipboard;
				processor().editSequencer([&](Sequencer& _s) { _s.editPattern(m_patternSel) = from; });
			},
			[this] { processor().editSequencer([this](Sequencer& _s) { _s.clearPattern(m_patternSel); }); }};
		const bool patterns = m_seqTab == 2;
		for(int i = 0; i < 6; ++i)
		{
			if(patterns && i == 4)
				continue;
			Hit b;
			b.r = seqActionBox(_detail, i);
			b.click = patterns && i >= 1 && i <= 3 ? patternActions[static_cast<size_t>(i - 1)]
				: actions[static_cast<size_t>(i)];
			m_host.addHit(std::move(b));
		}
		// What the header draws but PATTERN, which its cell watches
		m_host.watch({ScreenX, ScreenY, ScreenW, sy(36) - ScreenY}, [this, _detail]
		{
			const auto& p = m_host.pattern();
			uint64_t h = mix(mix(static_cast<uint64_t>(p.length()), static_cast<uint64_t>(p.swing)),
				static_cast<uint64_t>(p.trackScale[static_cast<size_t>(m_host.track())]));
			const bool copied = _detail ? m_pageClipboard != nullptr : m_trackClipboard != nullptr;
			return mix(h, (processor().live() ? 1u : 0u) | (copied ? 2u : 0u)
				| (processor().fillPlaying() ? 4u : 0u) | (m_patternClipboard ? 8u : 0u));
		});
	}

	void SeqPage::build()
	{
		m_menuEntries.clear();
		refreshLines();
		buildSeqTop(m_seqTab == 0);
		if(m_seqTab == 1)
		{
			buildOverview();
			return;
		}
		if(m_seqTab == 2)
		{
			buildPatterns();
			return;
		}
		const int o0 = m_host.stepPage() * 16;
		{
			const auto modes = seqModeBoxes();
			for(int i = 0; i < 3; ++i)
			{
				Hit b;
				b.r = modes[static_cast<size_t>(i)];
				b.click = [this, i] { m_seqMode = i; };
				m_host.addHit(std::move(b));
			}
		}

		// The steps and the lock lanes: a click toggles, a drag paints or sets the value. The steps in their groups,
		// each lane its sixteen equal parts
		const std::function<int(float)> trigStep = [o0](const float _x) { return o0 + trigAt(_x); };
		const std::function<int(float)> laneStep = [o0](const float _x)
		{
			const auto b = laneBox(0);
			return o0 + juce::jlimit(0, 15, static_cast<int>((_x - b.getX()) / (b.getWidth() / 16)));
		};
		const auto grid = [this](const juce::Rectangle<float> _r, const int _line,
			const std::function<int(float)>& _stepAt)
		{
			// _line -1: the trigs, in the mode chosen; else a parameter's Locks
			const auto stepAt = _stepAt;
			const auto on = [this, _line](const int _n)
			{
				const auto& s = m_host.pattern().step(m_host.track(), _n);
				if(_line < 0)
					return m_seqMode == 0 ? s.trig : m_seqMode == 1 ? s.accent : s.slide;
				return lockAt(m_host.pattern(), m_host.track(), _n, _line) != nullptr;
			};
			const auto set = [this, _line](const int _n, const bool _to)
			{
				// The SAMPLE lane writes its Locks from Browse alone
				if(isSampleLock(_line) && _to)
					return;
				auto* p = _line >= 0 ? processor().getParameters()[_line] : nullptr;
				auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p);
				m_host.editPattern([&](Pattern& _p)
				{
					if(_line < 0)
					{
						auto& s = _p.step(m_host.track(), _n);
						if(m_seqMode == 1)
							s.accent = _to;
						else if(m_seqMode == 2)
							s.slide = _to;
						else
							_p.setTrig(m_host.track(), _n, _to, _to ? 127 : 100);
					}
					else if(!_to)
						_p.removeLock(m_host.track(), _n, static_cast<uint16_t>(_line));
					else if(rp)
						_p.setLock(m_host.track(), _n, static_cast<uint16_t>(_line),
							rp->convertFrom0to1(rp->getValue()));
				});
			};
			// Ticket 36: a lock lane of a value or a list is drawn on. The press locks its step at the height pointed
			// (the top the parameter's end, as the lane draws it), a drag locks each step it crosses at the pointer's
			// height; Alt takes the Locks crossed off; Shift moves the pressed step's Lock finely, a tenth of the trig
			// row's rate
			const bool drawn = _line >= 0 && !isSampleLock(_line);
			const auto lockAtHeight = [this, _line, _r](const int _n, const float _y)
			{
				auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]);
				if(!rp)
					return;
				const float v = juce::jlimit(0.0f, 1.0f, 1 - (_y - _r.getY() - 0.6f) / (_r.getHeight() - 1.2f));
				const float plain = rp->getNormalisableRange().snapToLegalValue(rp->convertFrom0to1(v));
				m_host.editPattern([&](Pattern& _p) { _p.setLock(m_host.track(), _n, static_cast<uint16_t>(_line),
					plain); });
			};
			const auto across = [this, stepAt](const std::function<void(int)>& _each)
			{
				const int q = stepAt(m_host.press().last.x);
				for(int j = std::min(q, m_grid.last); j <= std::max(q, m_grid.last); ++j)
					_each(j);
				m_grid.last = q;
			};
			Hit h;
			h.r = _r;
			h.cursor = juce::MouseCursor::CrosshairCursor;
			h.press = [this, stepAt, on, set, drawn, lockAtHeight, _line]
			{
				m_grid = {};
				m_grid.line = _line;
				m_grid.step = m_grid.last = stepAt(m_host.press().down.x);
				m_grid.was = on(m_grid.step);
				if(!drawn)
					return;
				m_seqStep = m_grid.step;
				if(m_host.press().mods.isAltDown())
				{
					m_grid.direction = 'e';
					set(m_grid.step, false);
				}
				else if(m_host.press().mods.isShiftDown())
				{
					m_grid.direction = 'f';
					auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]);
					const auto* lock = lockAt(m_host.pattern(), m_host.track(), m_grid.step, _line);
					m_grid.start = !rp ? 0 : lock ? rp->convertTo0to1(lock->value) : rp->getValue();
				}
				else
				{
					m_grid.direction = 'd';
					lockAtHeight(m_grid.step, m_host.press().down.y);
				}
			};
			h.drag = [this, stepAt, set, lockAtHeight, across, _line](const float _dx, const float _dy)
			{
				m_grid.travel += {_dx, _dy};
				if(m_grid.direction == 'd')
				{
					const float y = m_host.press().last.y;
					across([&](const int _j) { lockAtHeight(_j, y); });
					return;
				}
				if(m_grid.direction == 'e')
				{
					across([&](const int _j) { set(_j, false); });
					return;
				}
				if(m_grid.direction == 'f')
				{
					auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]);
					if(!rp)
						return;
					const float v = juce::jlimit(0.0f, 1.0f, m_grid.start - m_grid.travel.y / 320);
					const float plain = rp->getNormalisableRange().snapToLegalValue(rp->convertFrom0to1(v));
					const int n = m_grid.step;
					m_host.editPattern([&](Pattern& _p) { _p.setLock(m_host.track(), n, static_cast<uint16_t>(_line),
						plain); });
					return;
				}
				if(!m_grid.direction)
				{
					if(m_grid.travel.getDistanceFromOrigin() < 2)
						return;
					const bool vertical = std::abs(m_grid.travel.y) > std::abs(m_grid.travel.x);
					const bool hasValue = _line >= 0 ? m_grid.was : m_seqMode == 0 && m_grid.was;
					m_grid.direction = !vertical ? 'h' : hasValue ? 'v' : 'x';
					if(m_grid.direction == 'h')
					{
						m_grid.to = !m_grid.was;
						set(m_grid.step, m_grid.to);
					}
					if(m_grid.direction == 'v')
					{
						if(_line < 0)
							m_grid.start = static_cast<float>(m_host.pattern().step(m_host.track(),
								m_grid.step).velocity) / 127;
						else
						{
							auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]);
							if(const auto* lock = lockAt(m_host.pattern(), m_host.track(), m_grid.step, _line);
								lock && rp)
								m_grid.start = rp->convertTo0to1(lock->value);
						}
					}
				}
				if(m_grid.direction == 'h')
				{
					const int q = stepAt(m_host.press().last.x);
					for(int j = std::min(q, m_grid.last); j <= std::max(q, m_grid.last); ++j)
						set(j, m_grid.to);
					m_grid.last = q;
				}
				else if(m_grid.direction == 'v')
				{
					// 1/32 of the range per mm
					const float v = juce::jlimit(0.0f, 1.0f, m_grid.start - m_grid.travel.y / 32);
					const int n = m_grid.step;
					if(_line < 0)
						m_host.editPattern([&](Pattern& _p) { _p.step(m_host.track(), n).velocity =
							static_cast<uint8_t>(std::max(1, juce::roundToInt(v * 127))); });
					else if(auto* rp = dynamic_cast<juce::RangedAudioParameter*>(processor().getParameters()[_line]))
					{
						const float plain = rp->convertFrom0to1(v);
						m_host.editPattern([&](Pattern& _p) { _p.setLock(m_host.track(), n,
							static_cast<uint16_t>(_line), plain); });
					}
				}
			};
			h.click = [this, set, _line]
			{
				m_seqStep = m_grid.step;
				// The SAMPLE lane: Browse chooses the step's sample; a drag across its Locks takes them off. A lane
				// drawn on wrote at its press
				if(isSampleLock(_line))
					m_host.pickSample(m_grid.step, _line);
				else if(_line < 0 && m_seqMode == 0)
					m_host.toggleTrig(m_host.track(), m_grid.step);
				else if(_line < 0)
					set(m_grid.step, !m_grid.was);
			};
			// A double-click toggles once: the trig row leaves the first click's; a lock cell takes the Lock off (the
			// SAMPLE lane's first click has shown Browse)
			h.doubleClick = [this, stepAt, set, _line]
			{
				if(_line >= 0 && !isSampleLock(_line))
					set(stepAt(m_host.press().down.x), false);
			};
			m_host.addHit(std::move(h));
		};
		grid(TrigRow, -1, trigStep);
		for(int i = 0; i < 16; ++i)
		{
			Hit n;
			n.r = stepNumberBox(i);
			n.click = [this, o0, i] { m_seqStep = o0 + i; };
			m_host.addHit(std::move(n));
		}

		// LOCKS (u.html, variant 2): + LOCK opens the menu of the Track's parameters over the page; three lanes a page,
		// LANES turns it past three; with none, three empty lanes open the menu too. A lane's X takes it off, asking
		// again first where it holds Locks
		{
			Hit add;
			add.r = addLockBox();
			add.click = [this] { m_lockMenu = !m_lockMenu; };
			m_host.addHit(std::move(add));
			const auto& lines = m_lines;
			const int count = static_cast<int>(lines.size());
			m_lockScroll = count > Lanes ? juce::jlimit(0, (count - 1) / Lanes * Lanes, m_lockScroll / Lanes * Lanes)
				: 0;
			if(count > Lanes)
			{
				Hit page;
				page.r = LanesBox;
				page.click = [this, count] { m_lockScroll = m_lockScroll + Lanes < count ? m_lockScroll + Lanes : 0; };
				m_host.addHit(std::move(page));
			}
			for(int r = 0; lines.empty() && r < 3; ++r)
			{
				Hit empty;
				empty.r = laneBox(r);
				empty.click = [this] { m_lockMenu = true; };
				m_host.addHit(std::move(empty));
			}
			for(int r = 0; r < Lanes && m_lockScroll + r < count; ++r)
			{
				const int line = lines[static_cast<size_t>(m_lockScroll + r)];
				grid(laneBox(r), line, laneStep);
				Hit x;
				x.r = laneDeleteBox(r);
				// An X's press keeps the line armed (another X's click then arms its own)
				x.press = [this] { m_armedLine = m_host.press().armed; };
				x.click = [this, line]
				{
					const bool has = lockCount(m_host.pattern(), m_host.track(), line) > 0;
					if(has && m_armedLine != line)
					{
						m_armedLine = line;
						return;
					}
					m_host.editPattern([&](Pattern& _p)
					{
						for(int s = 0; s < SeqSteps; ++s)
							_p.removeLock(m_host.track(), s, static_cast<uint16_t>(line));
					});
					auto& added = m_lockLines[static_cast<size_t>(m_host.track())];
					added.erase(std::remove(added.begin(), added.end(), line), added.end());
					m_armedLine = -1;
				};
				m_host.addHit(std::move(x));
			}
		}

		// The step chosen: its eight values, a drag steps each, a click opens a list's (t-ui-spec, the step's fields)
		{
			const auto stepField = [this](const int _i, const float _mm, std::function<void(Step&, int)> _steps,
				std::function<void()> _click)
			{
				Hit h;
				h.r = stepFieldBox(_i);
				h.stepMm = _mm;
				h.steps = [this, _steps](const int _n)
				{
					m_host.editPattern([&](Pattern& _p) { _steps(_p.step(m_host.track(), m_seqStep), _n); });
				};
				h.click = std::move(_click);
				h.cursor = juce::MouseCursor::LeftRightResizeCursor;
				m_host.addHit(std::move(h));
			};
			// A field's list in the field's place: its name kept where the page writes it, the entries under it from
			// where its value starts (ticket 40)
			const auto fieldInPlace = [this](const int _i)
			{
				const auto r = stepFieldBox(_i);
				m_host.selectInPlace(StepFieldNames[_i], r.getX() + 20, r.getY() + 16.0f / 3, 14, r);
			};
			const auto listField = [this, stepField, fieldInPlace](const int _i, const StepList& _list,
				std::function<int(const Step&)> _get, std::function<void(Step&, int)> _put)
			{
				stepField(_i, 4, [&_list, _get, _put](Step& _s, const int _n)
					{ _put(_s, _list.stepped(_get(_s), _n)); },
					[this, _i, &_list, _get, _put, fieldInPlace]
					{
						m_host.select(stepFieldBox(_i).getX() + 58.0f / 3, 0, _list.names,
							[this, &_list, _get](const int _k)
							{ return _list.indexOf(_get(m_host.pattern().step(m_host.track(), m_seqStep))) == _k; },
							[this, &_list, _put](const int _k) { m_host.editPattern([&](Pattern& _p) {
								_put(_p.step(m_host.track(), m_seqStep), _list.values[static_cast<size_t>(_k)]); }); });
						fieldInPlace(_i);
					});
			};
			listField(0, noteList(), [](const Step& _s) { return static_cast<int>(_s.note); },
				[](Step& _s, const int _v) { _s.note = static_cast<uint8_t>(_v); });
			listField(1, gateList(), [](const Step& _s) { return static_cast<int>(_s.gate); },
				[](Step& _s, const int _v) { _s.gate = static_cast<uint16_t>(_v); });
			stepField(2, 4, [](Step& _s, const int _n)
			{
				const auto& list = conditionList();
				_s.condition = list.conditions[static_cast<size_t>(juce::jlimit(0,
					static_cast<int>(list.conditions.size()) - 1, list.indexOf(_s.condition) + _n))];
			}, [this, fieldInPlace]
			{
				m_host.select(stepFieldBox(2).getX() + 58.0f / 3, 0, conditionList().names,
					[this](const int _i)
					{ return conditionList().indexOf(m_host.pattern().step(m_host.track(),
						m_seqStep).condition) == _i; },
					[this](const int _i) { m_host.editPattern([&](Pattern& _p) {
						_p.step(m_host.track(), m_seqStep).condition
							= conditionList().conditions[static_cast<size_t>(_i)];
					}); });
				fieldInPlace(2);
			});
			listField(3, microList(), [](const Step& _s) { return static_cast<int>(_s.timing); },
				[](Step& _s, const int _v) { _s.timing = static_cast<int8_t>(_v); });
			listField(4, ratchetList(), [](const Step& _s) { return static_cast<int>(_s.ratchets); },
				[](Step& _s, const int _v) { _s.ratchets = static_cast<uint8_t>(_v); });
			listField(5, speedList(), [](const Step& _s) { return static_cast<int>(_s.ratchetRate); },
				[](Step& _s, const int _v) { _s.ratchetRate = static_cast<uint8_t>(_v); });
			stepField(6, 1.2f, [](Step& _s, const int _n)
			{
				_s.ratchetVelocity = static_cast<int8_t>(juce::jlimit(-64, 64, _s.ratchetVelocity + _n));
			}, {});
			stepField(7, 1.2f, [](Step& _s, const int _n)
			{
				_s.velocity = static_cast<uint8_t>(juce::jlimit(1, 127, _s.velocity + _n));
			}, {});

			// COPY and PASTE the step chosen, its Locks with it
			Hit copy;
			copy.r = StepCopyBox;
			copy.click = [this]
			{
				const auto& p = m_host.pattern();
				m_stepClipboard = p.step(m_host.track(), m_seqStep);
				const auto* l = p.locks(m_host.track(), m_seqStep);
				m_stepLocksClipboard.assign(l, l + (l ? m_stepClipboard.lockCount : 0));
				m_stepCopied = true;
				m_host.toast("Step " + juce::String(m_seqStep + 1) + " copied");
			};
			m_host.addHit(std::move(copy));
			Hit paste;
			paste.r = StepPasteBox;
			paste.click = [this]
			{
				if(!m_stepCopied)
					return;
				m_host.editPattern([&](Pattern& _p)
				{
					_p.setTrig(m_host.track(), m_seqStep, false);
					Step s = m_stepClipboard;
					s.lockCount = 0;
					s.lockFirst = 0;
					_p.step(m_host.track(), m_seqStep) = s;
					for(const auto& l : m_stepLocksClipboard)
						_p.setLock(m_host.track(), m_seqStep, l);
				});
			};
			m_host.addHit(std::move(paste));
		}
		m_host.watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			const auto& p = m_host.pattern();
			uint64_t h = mix(static_cast<uint64_t>(p.length()), static_cast<uint64_t>(p.swing));
			h = mix(h, static_cast<uint64_t>(p.trackLength[static_cast<size_t>(m_host.track())]));
			h = mix(h, static_cast<uint64_t>(p.trackScale[static_cast<size_t>(m_host.track())]));
			for(int s = 0; s < SeqSteps; ++s)
			{
				const auto& st = p.step(m_host.track(), s);
				h = mix(h, static_cast<uint64_t>((st.trig ? 1 : 0) | (st.accent ? 2 : 0) | (st.slide ? 4 : 0))
					| st.velocity << 3 | static_cast<uint64_t>(st.lockCount) << 11);
				// A step's condition decides what its lanes draw
				h = mix(h, static_cast<uint64_t>(st.condition.kind) | static_cast<uint64_t>(st.condition.a) << 8
					| static_cast<uint64_t>(st.condition.b) << 16);
				const auto* l = p.locks(m_host.track(), s);
				for(int i = 0; l && i < st.lockCount; ++i)
					h = mix(mixFloat(mix(h, l[i].parameter), l[i].value), l[i].sample);
				if(s == m_seqStep)
					h = mix(mix(mix(mix(mix(mix(h, static_cast<uint64_t>(st.timing + 64)), st.ratchets),
						st.ratchetRate),
						static_cast<uint64_t>(st.ratchetVelocity + 128)), st.note), st.gate)
						^ conditionList().indexOf(st.condition);
			}
			return mix(h, (processor().live() ? 1u : 0u) | (m_stepCopied ? 2u : 0u) | (m_pageClipboard ? 4u : 0u)
				| (processor().fillPlaying() ? 8u : 0u));
		});
		// The step playing, its green line under the steps on its own: the screen whole was repainted at every step
		m_host.watch(trigBox(0).withY(trigBox(0).getBottom() + 1).withHeight(0.67f).withRight(trigBox(15).getRight()),
			[this] { return static_cast<uint64_t>(processor().playingStep(m_host.track()) + 1); });

		// + LOCK's menu, over all the rest: an entry without a lane adds one, at its page; a press beside the entries
		// shuts it
		if(m_lockMenu)
		{
			Hit shut;
			shut.r = {ScreenX, ScreenY, ScreenW, ScreenH};
			shut.click = [this] { m_lockMenu = false; };
			shut.cursor = juce::MouseCursor::NormalCursor;
			m_host.addHit(std::move(shut));
			m_menuEntries = lockMenuEntries();
			for(const auto& e : m_menuEntries)
			{
				if(e.taken)
					continue;
				Hit h;
				h.r = e.r;
				h.click = [this, parameter = e.parameter]
				{
					m_lockLines[static_cast<size_t>(m_host.track())].push_back(parameter);
					m_lockMenu = false;
					m_lockScroll = (static_cast<int>(lockLineList().size()) - 1) / Lanes * Lanes;
				};
				m_host.addHit(std::move(h));
			}
		}
	}

	std::vector<SeqPage::MenuEntry> SeqPage::lockMenuEntries() const
	{
		const int used = machineParameters(m_host.trackMachine(m_host.track()));
		const auto& lines = m_lines;
		std::vector<MenuEntry> entries;
		std::array<int, 10> rows{};
		const float cw = (ScreenW - 8) / 10;
		const auto add = [&](const juce::RangedAudioParameter& _p, const LaneSection& _section, const int _column,
			const int _row, const bool _heads)
		{
			const int index = _p.getParameterIndex();
			entries.push_back({index, {ScreenX + 4 + static_cast<float>(_column) * cw, MenuY + 10
				+ static_cast<float>(_row) * MenuRow, cw - 2, MenuRow - 1}, _section.hue, _heads
				? juce::String(_section.name) : juce::String(), m_host.lockName(_p),
				std::find(lines.begin(), lines.end(), index) != lines.end()});
		};
		std::vector<const juce::RangedAudioParameter*> layer;
		for(const auto& id : processor().trackIds(m_host.track()))
		{
			auto* p = processor().parameter(id);
			const int index = p->getParameterIndex();
			if(!processor().locks().lockable(index, m_host.track()))
				continue;
			const auto& target = processor().lockTarget(index);
			if(target.kind == Processor::LockKind::Machine && target.a >= used)
				continue;
			if(target.kind == Processor::LockKind::Layer)
			{
				layer.push_back(p);
				continue;
			}
			const auto section = laneSection(id);
			// VOICE runs on into the column after its own
			const int column = section.column == 0 && rows[0] >= MenuRows ? 1 : section.column;
			const int row = rows[static_cast<size_t>(column)]++;
			add(*p, section, column, row, row == 0 && column != 1);
		}
		// The samples, Locks of no parameter, after VOICE's: the Sampler's, and every Track's layer's
		const auto sampleEntry = [&](const uint16_t _parameter, const Hue& _hue, const char* _name)
		{
			const int column = rows[0] >= MenuRows ? 1 : 0;
			const int row = rows[static_cast<size_t>(column)]++;
			entries.push_back({_parameter, {ScreenX + 4 + static_cast<float>(column) * cw, MenuY + 10
				+ static_cast<float>(row) * MenuRow, cw - 2, MenuRow - 1}, &_hue, {}, _name,
				std::find(lines.begin(), lines.end(), _parameter) != lines.end()});
		};
		if(m_host.trackMachine(m_host.track()) == Sampler)
			sampleEntry(SampleLock, hue::k, "SAMPLE");
		sampleEntry(SampleLayerLock, hue::g, "LAYER SAMPLE");
		// SAMPLE LAYER under the two drives, seven a column below a row for its name
		const int below = std::max(rows[2], rows[3]) + 1;
		for(size_t i = 0; i < layer.size(); ++i)
			add(*layer[i], laneSection("_layer"), 2 + static_cast<int>(i) / 7, below + static_cast<int>(i) % 7, i == 0);
		return entries;
	}

	juce::Rectangle<int> SeqPage::seqButtonArea(const SeqButton _button) const
	{
		switch(_button)
		{
		case SeqButton::AddLock: return m_host.toPx(addLockBox());
		case SeqButton::Lanes: return m_host.toPx(LanesBox);
		case SeqButton::Live: return m_host.toPx(seqActionBox(m_seqTab == 0, 0));
		case SeqButton::PatLength: return m_host.toPx(seqFieldBox(m_seqTab == 0, 1));
		case SeqButton::Copy: return m_host.toPx(seqActionBox(m_seqTab == 0, 1));
		case SeqButton::Paste: return m_host.toPx(seqActionBox(m_seqTab == 0, 2));
		default: return m_host.toPx(seqModeBoxes()[static_cast<size_t>(static_cast<int>(_button)
			- static_cast<int>(SeqButton::Vel))]);
		}
	}

	juce::Rectangle<int> SeqPage::stepFieldArea(const int _field) const
	{
		return m_host.toPx(stepFieldBox(_field));
	}

	juce::Rectangle<int> SeqPage::trigRowArea() const
	{
		return m_host.toPx(TrigRow);
	}

	juce::Rectangle<int> SeqPage::laneArea(const int _row) const
	{
		return m_host.toPx(laneBox(_row));
	}

	juce::Rectangle<int> SeqPage::laneDeleteArea(const int _row) const
	{
		return m_host.toPx(laneDeleteBox(_row));
	}

	juce::Rectangle<int> SeqPage::lockMenuArea(const int _parameter) const
	{
		if(!m_lockMenu)
			return {};
		for(const auto& e : m_menuEntries)
			if(e.parameter == _parameter && !e.taken)
				return m_host.toPx(e.r);
		return {};
	}

	void SeqPage::showStep(const int _step)
	{
		m_seqStep = _step;
		m_seqTab = 0;
	}

	void SeqPage::trackChanged()
	{
		m_armedLine = -1;
		m_lockScroll = 0;
		m_lockMenu = false;
	}

	int SeqPage::takeArmed()
	{
		const int armed = m_armedLine;
		m_armedLine = -1;
		return armed;
	}

	juce::String SeqPage::key() const
	{
		juce::String key;
		key << m_seqStep << "/" << m_seqMode << "/" << m_lockScroll << "/" << m_armedLine << "/"
			<< (m_lockMenu ? 1 : 0);
		return key;
	}

	juce::String SeqPage::contentKey() const
	{
		// The lines as the pattern has them now, not m_lines: this is what tells the layout to rebuild them
		juce::String key;
		for(const int l : lockLineList())
			key << l << ",";
		auto& p = processor();
		key << "/" << m_seqTab << "/" << m_overviewPage << "/" << m_patternSel << "/" << m_chainPage << "/"
			<< p.sequencer().chainLength() << "/" << p.chainSlot() << "/" << m_host.pattern().masterLength << "/"
			<< p.currentPattern();
		return key;
	}

	void SeqPage::drawSeqTop(Painter& _p, const bool _detail)
	{
		m_host.drawTop(_p, "Seq");
		if(_detail)
		{
			_p.box(sx(80), sy(26), juce::String(m_host.track() + 1), look::ink);
			const auto machine = sentence(m_host.machineName(m_host.track()));
			_p.text(sx(110), sy(31), fittedPx(machine, Px{16}, sx(230) - sx(110), 600), Px{16}, look::ink, 600);
			_p.text(SeqBackBox.getX() + 0.7f, sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all Tracks"), Px{14},
				look::mid);
		}
		else
			_p.words(sx(80), sy(31), {"tracks", "patterns"}, m_seqTab - 1, Px{16}, look::green, WordGap);
		const auto& p = m_host.pattern();
		const juce::String values[]{{}, juce::String(p.length()),
			scaleNames[static_cast<int>(p.trackScale[static_cast<size_t>(m_host.track())])].toLowerCase(),
			juce::String(p.swing) + " %"};
		for(int i = 0; i < 4; ++i)
		{
			_p.text(sx(seqFieldX(_detail, i)), sy(31), SeqFields[i], Px{12}, look::mid);
			_p.text(sx(seqValueX(_detail, i)), sy(31), values[i], Px{16}, look::ink, 600);
		}
		// LIVE's ring, filled while it records; PASTE dim with nothing copied; FILL green while it plays
		const bool live = processor().live();
		_p.dot(sx(seqActionX(_detail, 0) - 12), sy(26), 5.0f / 3, live ? look::red : look::black, look::red, 0.67f);
		const bool patterns = m_seqTab == 2;
		for(int i = 0; i < 6; ++i)
		{
			if(patterns && i == 4)
				continue;
			const bool copied = patterns ? m_patternClipboard != nullptr
				: _detail ? m_pageClipboard != nullptr : m_trackClipboard != nullptr;
			const auto colour = i == 0 ? look::ink : i == 2 && !copied ? look::low
				: i == 5 && processor().fillPlaying() ? look::green : look::mid;
			_p.text(sx(seqActionX(_detail, i)), sy(31), SeqActions[i], Px{14}, colour);
		}
	}

	void SeqPage::draw(Painter& _p)
	{
		drawSeqTop(_p, m_seqTab == 0);
		if(m_seqTab == 1)
		{
			drawOverview(_p);
			return;
		}
		if(m_seqTab == 2)
		{
			drawPatterns(_p);
			return;
		}
		const auto& p = m_host.pattern();
		const int o0 = m_host.stepPage() * 16;
		const int length = p.trackLength[static_cast<size_t>(m_host.track())];
		const int playing = processor().playingStep(m_host.track());

		// The steps: a trig (or in ACCENT and SLIDE the step's) in ink, a trig of another mode dimmer; past the Track's
		// length at a third; a dot where it locks; its marks (condition, ratchets, micro timing, a slide to the next);
		// the step playing underlined green; the step chosen framed
		for(int i = 0; i < 16; ++i)
		{
			const int n = o0 + i;
			const auto& st = p.step(m_host.track(), n);
			const auto b = trigBox(i);
			const bool on = m_seqMode == 0 ? st.trig : m_seqMode == 1 ? st.accent : st.slide;
			// A step without a trig drawn as its outline, 3:1 on the black (#1A1A1A filled was 1.2:1, ticket 40), past
			// the length fainter; a trig of another mode at 4.3:1 (#3A3A3A was 1.8:1), its marks dark on it
			if(on || st.trig)
			{
				auto fill = on ? look::ink : juce::Colour(0xff6E6E6A);
				if(n >= length)
					fill = fill.withMultipliedAlpha(0.35f);
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), fill, 2);
			}
			else
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(),
					n >= length ? juce::Colour(0xff2A2A28) : juce::Colour(0xff5A5A58), 2, 0.5f);
			const auto mark = on ? juce::Colour(0x99000000) : juce::Colour(0xcc000000);
			if(st.trig)
			{
				if(const int c = conditionList().indexOf(st.condition))
					_p.text(b.getX() + 2.2f, b.getY() + 2.2f + Painter::capOf(Px{12}),
						fittedPx(lowerWord(conditionList().names[c]), Px{12}, b.getWidth() - 7, 600), Px{12}, mark,
							600);
				for(int k = 0; st.ratchets > 1 && k < std::min<int>(st.ratchets, 4); ++k)
					_p.rect(b.getX() + 2.2f + static_cast<float>(k) * 2.1f, b.getBottom() - 4, 1.3f, 1.8f, mark, 0.3f);
				if(st.timing != 0)
				{
					const float mx = juce::jlimit(b.getX() + 2, b.getRight() - 2, b.getCentreX()
						+ static_cast<float>(st.timing)
						/ static_cast<float>(TimingUnits) * b.getWidth() * 0.4f);
					_p.rect(mx - 0.6f, b.getBottom() - 4, 1.2f, 1.8f, mark, 0.3f);
				}
				if(st.slide && i < 15)
					_p.line(b.getRight(), b.getCentreY(), trigX(i + 1), b.getCentreY(), look::mid, 0.5f);
			}
			if(st.lockCount)
				_p.dot(b.getRight() - 10.0f / 3, b.getY() + 10.0f / 3, 4.0f / 3, look::orange, look::orange, 0.1f);
			const bool sel = n == m_seqStep;
			_p.text(b.getX() + 8.0f / 3, sy(142), juce::String(n + 1), Px{12}, sel ? look::ink : i % 4 ? look::low
				: look::mid, sel ? 600 : 500);
			if(sel)
				_p.frame(b.getX() - 4.0f / 3, b.getY() - 4.0f / 3, b.getWidth() + 8.0f / 3, b.getHeight() + 8.0f / 3,
					look::ink,
					8.0f / 3, 0.67f);
			// After the frame, whose bottom edge lies on it: the step chosen hid the step playing (ticket 40)
			if(n == playing)
				_p.rect(b.getX(), b.getBottom() + 1, b.getWidth(), 0.67f, look::green);
		}

		// The lanes: a parameter each, three a page, in its section's colour; its name (or the X's question) and its X;
		// its values step by step over a hairline
		const auto& lines = m_lines;
		const int count = static_cast<int>(lines.size());
		const auto& params = processor().getParameters();
		const float right = sx(1398 - 16);
		for(int r = 0; lines.empty() && r < 3; ++r)
		{
			_p.text(sx(16), sy(laneTop(r) + 30), "empty lane", Px{14}, look::low);
			_p.line(sx(130), sy(laneTop(r) + 42), right, sy(laneTop(r) + 42), look::hair, 0.33f);
		}
		for(int r = 0; r < Lanes && m_lockScroll + r < count; ++r)
		{
			const int line = lines[static_cast<size_t>(m_lockScroll + r)];
			const auto b = laneBox(r);
			const float y = laneTop(r), sw = b.getWidth() / 16;
			// SAMPLE, the Sampler's sample: a Lock of no parameter
			const bool sample = isSampleLock(line), layerSample = line == SampleLayerLock;
			auto* rp = dynamic_cast<juce::RangedAudioParameter*>(params[line]);
			if(!rp && !sample)
				continue;
			const auto section = layerSample ? laneSection("_layer") : sample ? LaneSection{&hue::k, "VOICE", 0}
				: laneSection(rp->getParameterID());
			const auto colour = laneColour(section.name);
			const bool list = !sample
				&& (dynamic_cast<juce::AudioParameterChoice*>(rp) || dynamic_cast<juce::AudioParameterBool*>(rp));
			const float base = sample ? 0 : rp->getValue();
			const auto valueText = [&](const float _v)
			{
				Cell c;
				c.parameter = rp;
				return lowerWord(c.valueText(_v));
			};
			int locks = 0;
			const auto steps = laneSteps(line, &locks);
			const bool armed = m_armedLine == line;
			const auto name = armed ? "delete " + juce::String(locks) + " Locks?"
				: sample ? juce::String(layerSample ? "layer sample" : "sample") : m_host.lockName(*rp).toLowerCase();
			const Px size{armed ? 12 : 14};
			_p.text(sx(16), sy(y + 30), fittedPx(name, size, sx(104) - sx(16)), size, armed ? look::red : look::mid);
			_p.text(sx(112), sy(y + 30), juce::String::fromUTF8("\xc3\x97"), Px{16}, armed ? look::red : look::low);
			_p.line(sx(130), sy(y + 42), right, sy(y + 42), look::hair, 0.33f);
			const auto at = [&](const int _q) { return steps[static_cast<size_t>(o0 + _q)]; };
			const auto word = [&](const int _q, const juce::String& _text, const juce::Colour _c, const int _weight,
				const int _run)
			{
				_p.text(b.getX() + static_cast<float>(_q) * sw + 2, sy(y + 30),
					fittedPx(_text, Px{14}, static_cast<float>(_run) * sw - 3, _weight), Px{14}, _c, _weight);
			};
			if(sample)
			{
				// A step's sample: its name, its file's extension dropped
				for(int q = 0; q < 16; ++q)
					if(const auto* l = at(q).locked ? lockAt(p, m_host.track(), o0 + q, line) : nullptr)
						word(q, withoutExtension(processor().lockSampleName(l->sample)), colour, 600, 1);
			}
			else if(list)
			{
				// A list's Lock: its word in the lane's colour, dimmer where the step's condition may not play it;
				// where a run of steps without one starts, what they play: the Kit's own in grey, one held in the
				// colour
				const auto pill = [&](const int _q) { return at(_q).locked || at(_q).may; };
				for(int q = 0; q < 16; ++q)
				{
					if(pill(q))
						word(q, valueText(at(q).locked ? at(q).from : at(q).would), at(q).locked ? colour
							: colour.withAlpha(0.5f), 600, 1);
					else if(q == 0 || pill(q - 1) || at(q - 1).from != at(q).from)
					{
						int run = 1;
						while(q + run < 16 && !pill(q + run) && at(q + run).from == at(q).from)
							++run;
						const bool held = at(q).from != base;
						word(q, valueText(at(q).from), held ? colour : look::low, 500, run);
					}
				}
			}
			else
			{
				// A value: held steps, ramps where a slide glides; a Lock's ring, dimmer where its step may not play it
				const auto Y = [&](const float _v) { return b.getY() + 0.6f + (b.getHeight() - 1.2f) * (1 - _v); };
				juce::Path stroke;
				for(int q = 0; q < 16; ++q)
				{
					const float x0 = b.getX() + static_cast<float>(q) * sw;
					if(q == 0)
						stroke.startNewSubPath(x0, Y(at(q).from));
					else
						stroke.lineTo(x0, Y(at(q).from));
					stroke.lineTo(x0 + sw, Y(at(q).to));
				}
				// Plain joints: Painter::poly's curved ones cost 0.4 ms a lane
				_p.g.setColour(colour);
				_p.g.strokePath(stroke, juce::PathStrokeType(0.67f));
				for(int q = 0; q < 16; ++q)
				{
					const float cx = b.getX() + (static_cast<float>(q) + 0.5f) * sw;
					if(at(q).locked)
						_p.dot(cx, Y(at(q).from), 4.0f / 3, look::black, colour, 0.67f);
					else if(at(q).may)
						_p.dot(cx, Y(at(q).would), 4.0f / 3, look::black, colour.withAlpha(0.5f), 0.5f);
				}
			}
			// Past the Track's length
			if(length < o0 + 16)
			{
				const float ox = b.getX() + static_cast<float>(std::max(0, length - o0)) * sw;
				_p.rect(ox, sy(y + 4), b.getRight() - ox, sy(y + 44) - sy(y + 4), juce::Colour(0xb3000000));
			}
		}
		_p.text(sx(16), sy(324), "+ lock", Px{14}, m_lockMenu ? look::green : look::ink, 600);
		if(count > 0)
			_p.text(sx(70), sy(324), count <= Lanes ? "lanes " + juce::String(count) : "lanes "
				+ juce::String(m_lockScroll + 1) + juce::String::fromUTF8("\xe2\x80\x93")
				+ juce::String(std::min(count, m_lockScroll + Lanes)) + " of " + juce::String(count), Px{12},
					look::mid);

		// The step chosen: its number, what it holds, COPY and PASTE, its eight values in thin numerals
		const auto& st = p.step(m_host.track(), m_seqStep);
		_p.text(sx(16), sy(362), "step " + juce::String(m_seqStep + 1), Px{20}, look::ink, 600);
		_p.text(sx(96), sy(362), juce::String(st.trig ? "trig, " : "no trig, ") + juce::String(st.lockCount)
			+ (st.lockCount == 1 ? " Lock" : " Locks"), Px{14}, look::mid);
		_p.text(sx(220), sy(362), "copy", Px{14}, look::mid);
		_p.text(sx(264), sy(362), "paste", Px{14}, m_stepCopied ? look::mid : look::low);
		{
			const auto signedText = [](const int _v)
			{
				return _v == 0 ? juce::String("0") : (_v > 0 ? "+" : juce::String::fromUTF8("\xe2\x88\x92"))
					+ juce::String(std::abs(_v));
			};
			const auto& names = StepFieldNames;
			const juce::String numbers[]{noteList().names[noteList().indexOf(st.note)],
				gateList().names[gateList().indexOf(st.gate)],
					conditionList().names[conditionList().indexOf(st.condition)],
				microList().names[microList().indexOf(st.timing)], juce::String(st.ratchets),
				speedList().names[speedList().indexOf(st.ratchetRate)], signedText(st.ratchetVelocity),
				juce::String(st.velocity)};
			const juce::String units[]{{}, {}, {}, {}, "x", {}, {}, {}};
			const Icon icons[]{Icon::Tune, Icon::Hold, Icon::Choice, Icon::Pan, Icon::Bit, Icon::Tune, Icon::Level,
				Icon::Level};
			const float fills[]{static_cast<float>(st.note) / 127, 0.5f, 0.5f,
				0.5f + static_cast<float>(st.timing) / static_cast<float>(2 * TimingUnits), 0.5f, 0.5f,
				0.5f + static_cast<float>(st.ratchetVelocity) / 128, static_cast<float>(st.velocity) / 127};
			for(int i = 0; i < 8; ++i)
			{
				const auto r = stepFieldBox(i);
				const auto c = look::column(i % 4);
				_p.icon(icons[i], r.getX(), r.getY(), 44.0f / 3, juce::jlimit(0.0f, 1.0f, fills[i]), c);
				_p.text(r.getX() + 20, r.getY() + 16.0f / 3, names[i], Px{14}, look::mid);
				_p.value(r.getX() + 58.0f / 3, r.getY() + (28.0f + 52) / 3, lowerWord(numbers[i]), units[i], Px{52}, c,
					Px{16});
			}
		}
		_p.words(sx(16), sy(692 - 14), {"vel", "accent", "slide"}, m_seqMode, Px{16}, look::ink, WordGap);
		_p.text(right, sy(692 - 14), "steps " + juce::String(o0 + 1) + juce::String::fromUTF8("\xe2\x80\x93")
			+ juce::String(o0 + 16) + " of " + juce::String(length), Px{12}, look::mid, 500, Align::Right);

		// + LOCK's menu, last, over the page: a column each block, every parameter that takes a Lock; one with a lane
		// already dim
		if(m_lockMenu)
		{
			const auto& entries = m_menuEntries;
			float bottom = MenuY;
			for(const auto& e : entries)
				bottom = std::max(bottom, e.r.getBottom());
			_p.rect(ScreenX + 3, MenuY, ScreenW - 6, bottom + 2 - MenuY, look::black, 1);
			_p.frame(ScreenX + 3, MenuY, ScreenW - 6, bottom + 2 - MenuY, look::hair, 1, 0.33f);
			for(const auto& e : entries)
			{
				if(e.section.isNotEmpty())
				{
					_p.text(e.r.getX(), e.r.getY() - 3.5f, e.section.toLowerCase(), Px{12}, laneColour(e.section), 600);
				}
				_p.text(e.r.getX() + 2, e.r.getY() + 5.2f, fittedPx(e.name.toLowerCase(), Px{12}, e.r.getWidth() - 4),
					Px{12}, e.taken ? look::low : look::ink);
			}
		}
	}

	// ---- Seq, tracks: every Track a row, 32 square steps a page, each row on its own steps ----

	namespace
	{
		// The rows from y 66, 37 apart; their steps from x 190, 22 px, 5 apart and a group of four 4 more
		constexpr float OvY0 = 66, OvH = 37;
		float ovTop(const int _track)
		{
			return OvY0 + static_cast<float>(_track) * OvH;
		}
		float ovX(const int _k)
		{
			return sx(190 + static_cast<float>(_k * 27 + _k / 4 * 4));
		}
		int ovAt(const float _x)
		{
			const float px = (_x - ScreenX) * 3 - 190;
			const int g = juce::jlimit(0, 7, static_cast<int>(std::floor(px / 112)));
			return g * 4 + juce::jlimit(0, 3, static_cast<int>(std::floor((px - static_cast<float>(g) * 112) / 27)));
		}
		juce::Rectangle<float> ovCell(const int _track, const int _k)
		{
			return {ovX(_k), sy(ovTop(_track) + 5), 22.0f / 3, 22.0f / 3};
		}
		// A row's number, in its Track's colour: a click opens the colours
		juce::Rectangle<float> numberBox(const int _track)
		{
			return {sx(16), sy(ovTop(_track) + 7), look::BoxW, look::BoxH};
		}
		const juce::Rectangle<float> OvPagesBox{sx(1382 - 130), sy(692 - 26), 130.0f / 3, 6};

		// Steps of _track in the pattern's length, counted at its own scale
		int rowSteps(const Pattern& _p, const int _track)
		{
			return static_cast<int>(std::ceil(_p.length() * 0.25
				/ stepQuarters(_p.trackScale[static_cast<size_t>(_track)]) - 1e-9));
		}

		int overviewPages(const Pattern& _p)
		{
			int most = 1;
			for(int t = 0; t < SeqTracks; ++t)
				most = std::max(most, rowSteps(_p, t));
			return (most + 31) / 32;
		}

		bool patternUsed(const Pattern& _p)
		{
			for(int t = 0; t < SeqTracks; ++t)
				for(int s = 0; s < SeqSteps; ++s)
					if(_p.step(t, s).trig || _p.step(t, s).lockCount)
						return true;
			return false;
		}

		std::vector<ChainEntry> chainOf(const Sequencer& _s)
		{
			std::vector<ChainEntry> c;
			for(int i = 0; i < _s.chainLength(); ++i)
				c.push_back(_s.chainEntry(i));
			return c;
		}
	}

	juce::Rectangle<int> SeqPage::overviewNumberArea(const int _track) const
	{
		return m_host.toPx(numberBox(_track));
	}

	juce::Rectangle<int> SeqPage::overviewStepArea(const int _track, const int _step) const
	{
		return m_host.toPx(ovCell(_track, juce::jlimit(0, 31, _step - m_overviewPage * 32)));
	}

	void SeqPage::buildOverview()
	{
		const auto& p = m_host.pattern();
		const int pages = overviewPages(p);
		m_overviewPage = juce::jlimit(0, pages - 1, m_overviewPage);
		const int w0 = m_overviewPage * 32;
		// The step page shown, a click on which shows the next
		if(pages > 1)
		{
			Hit page;
			page.r = OvPagesBox;
			page.click = [this, pages] { m_overviewPage = (m_overviewPage + 1) % pages; m_host.follow(false); };
			m_host.addHit(std::move(page));
		}

		for(int i = 0; i < SeqTracks; ++i)
		{
			const float y = ovTop(i);
			// The row's name opens its detail; its number, in its colour, the colours
			Hit name;
			name.r = {sx(8), sy(y), 176.0f / 3, 33.0f / 3};
			name.click = [this, i] { m_host.showTrack(i); m_seqTab = 0; };
			m_host.addHit(std::move(name));
			Hit number;
			number.r = numberBox(i);
			// The colours in the name's place, under it: the row's number and steps left in view
			number.click = [this, i]
			{
				const float y = ovTop(i);
				m_host.chooseColour(i, sx(52) + 5, sy(y + 16));	// the swatches under the name, clear of the number
				m_host.selectInPlace(fittedPx(sentence(m_host.machineName(i)), Px{14}, 130.0f / 3), sx(52), sy(y + 21),
					14, juce::Rectangle<float>(sx(52), sy(y), 130.0f / 3, 33.0f / 3));
			};
			m_host.addHit(std::move(number));
			// LEN: the Track's length, a drag by the step
			Hit len;
			len.r = {sx(1106), sy(y + 5), 22, 7};
			len.stepMm = 1.2f;
			len.steps = [this, i](const int _n)
			{
				m_host.editPattern([&](Pattern& _q) { _q.trackLength[static_cast<size_t>(i)] =
					juce::jlimit(1, SeqSteps, _q.trackLength[static_cast<size_t>(i)] + _n); });
			};
			len.cursor = juce::MouseCursor::LeftRightResizeCursor;
			m_host.addHit(std::move(len));
			Hit mute;
			mute.r = {sx(1266), sy(y + 5), 5, 7};
			mute.click = [this, i]
			{
				const bool on = !processor().sequencer().mute(i);
				processor().editSequencer([i, on](Sequencer& _s) { _s.setMute(i, on); });
			};
			m_host.addHit(std::move(mute));
			Hit solo;
			solo.r = {sx(1286), sy(y + 5), 5, 7};
			solo.click = [this, i]
			{
				const bool on = !processor().sequencer().solo(i);
				processor().editSequencer([i, on](Sequencer& _s) { _s.setSolo(i, on); });
			};
			m_host.addHit(std::move(solo));

			// The row: the same gestures as the detail's trigs, on the step its copy repeats
			const auto cellAt = [w0](const float _x) { return w0 + ovAt(_x); };
			const auto aim = [this, i, w0, cellAt](const float _x)
			{
				const auto& q = m_host.pattern();
				const int len = q.trackLength[static_cast<size_t>(i)];
				const int c = cellAt(_x);
				if(q.step(i, c % len).trig)
					return c;
				// The trig nearest within 3 mm
				int best = c;
				float dist = 3;
				for(int a = w0; a < w0 + 32; ++a)
					if(q.step(i, a % len).trig)
						if(const float d = std::abs(ovX(a - w0) + 11.0f / 3 - _x); d < dist)
						{
							dist = d;
							best = a;
						}
				return best;
			};
			Hit row;
			row.r = {ovX(0), sy(y), ovX(31) + 22.0f / 3 - ovX(0), 33.0f / 3};
			row.cursor = juce::MouseCursor::CrosshairCursor;
			row.press = [this, i, aim]
			{
				m_grid = {};
				m_grid.line = i;
				m_grid.step = m_grid.last = aim(m_host.press().down.x);
				const auto& q = m_host.pattern();
				const int n = m_grid.step % q.trackLength[static_cast<size_t>(i)];
				m_grid.was = q.step(i, n).trig;
				m_grid.start = static_cast<float>(q.step(i, n).velocity) / 127;
			};
			row.drag = [this, i, cellAt](const float _dx, const float _dy)
			{
				m_grid.travel += {_dx, _dy};
				const int len = m_host.pattern().trackLength[static_cast<size_t>(i)];
				const auto set = [this, i, len](const int _a, const bool _on)
				{
					m_host.editPattern([&](Pattern& _q)
					{
						if(_q.step(i, _a % len).trig != _on)
							_q.setTrig(i, _a % len, _on, 127);
					});
				};
				if(!m_grid.direction)
				{
					if(m_grid.travel.getDistanceFromOrigin() < 2)
						return;
					const bool vertical = std::abs(m_grid.travel.y) > std::abs(m_grid.travel.x);
					m_grid.direction = !vertical ? 'h' : m_grid.was ? 'v' : 'x';
					if(m_grid.direction == 'h')
					{
						m_grid.to = !m_grid.was;
						set(m_grid.step, m_grid.to);
					}
				}
				if(m_grid.direction == 'h')
				{
					const int q = cellAt(m_host.press().last.x);
					for(int a = std::min(q, m_grid.last); a <= std::max(q, m_grid.last); ++a)
						set(a, m_grid.to);
					m_grid.last = q;
				}
				else if(m_grid.direction == 'v')
				{
					const float v = juce::jlimit(0.0f, 1.0f, m_grid.start - m_grid.travel.y / 32);
					const int n = m_grid.step % len;
					m_host.editPattern([&](Pattern& _q)
					{ _q.step(i, n).velocity = static_cast<uint8_t>(std::max(1, juce::roundToInt(v * 127))); });
				}
			};
			row.click = [this, i]
			{
				const auto& q = m_host.pattern();
				const int n = m_grid.step % q.trackLength[static_cast<size_t>(i)];
				// What a double-click puts back
				m_undoTrack = i;
				m_undoStep = n;
				m_undo = q.step(i, n);
				const auto* l = q.locks(i, n);
				m_undoLocks.assign(l, l + (l ? m_undo.lockCount : 0));
				m_host.toggleTrig(i, n);
			};
			// The second click does not toggle again: a trig the first took off comes back with its values and Locks,
			// and the step opens in the Track's detail
			row.doubleClick = [this, i, aim]
			{
				const auto& q = m_host.pattern();
				const int n = aim(m_host.press().down.x) % q.trackLength[static_cast<size_t>(i)];
				if(m_undoTrack == i && m_undoStep == n && m_undo.trig && !q.step(i, n).trig)
					m_host.editPattern([&](Pattern& _q)
					{
						Step s = m_undo;
						s.lockCount = 0;
						s.lockFirst = 0;
						_q.step(i, n) = s;
						for(const auto& l : m_undoLocks)
							_q.setLock(i, n, l);
					});
				m_undoTrack = -1;
				m_host.showTrack(i);
				m_seqStep = n;
				m_host.showStepPage(n / 16);
				m_seqTab = 0;
			};
			m_host.addHit(std::move(row));
		}

		m_host.watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			const auto& q = m_host.pattern();
			uint64_t h = mix(mix(static_cast<uint64_t>(q.length()), processor().fillPlaying() ? 1 : 0),
				static_cast<uint64_t>(q.swing));
			h = mix(h, (processor().live() ? 1u : 0u) | (m_trackClipboard ? 2u : 0u));
			for(int t = 0; t < SeqTracks; ++t)
			{
				h = mix(mix(h, static_cast<uint64_t>(q.trackLength[static_cast<size_t>(t)])),
					static_cast<uint64_t>(q.trackScale[static_cast<size_t>(t)]));
				h = mix(h, (processor().sequencer().mute(t) ? 1u : 0u) | (processor().sequencer().solo(t) ? 2u : 0u));
				h = mix(h, static_cast<uint64_t>(processor().trackColour(t)));
				h = mixFloat(h, m_host.trackParameter("output", t)->getValue());
				h = mix(h, m_lockLines[static_cast<size_t>(t)].size());
				for(int s = 0; s < SeqSteps; ++s)
				{
					const auto& st = q.step(t, s);
					h = mix(h, static_cast<uint64_t>((st.trig ? 1 : 0) | (st.accent ? 2 : 0)) | st.velocity << 2
						| static_cast<uint64_t>(st.lockCount) << 9);
					const auto* l = q.locks(t, s);
					for(int k = 0; l && k < st.lockCount; ++k)
						h = mix(h, l[k].parameter);
				}
			}
			return h;
		});
		// Each row's step playing, its green line over the row's steps, on its own: the screen whole was repainted at
		// every step of any Track
		for(int t = 0; t < SeqTracks; ++t)
			m_host.watch({ovX(0) - 1, sy(ovTop(t)), ovX(31) + 22.0f / 3 - ovX(0) + 2, OvH / 3}, [this, t]
			{
				return static_cast<uint64_t>(processor().playingRowStep(t) + 1);
			});
	}

	void SeqPage::drawOverview(Painter& _p)
	{
		const auto& p = m_host.pattern();
		const auto& seq = processor().sequencer();
		const int pages = overviewPages(p);
		const int w0 = juce::jlimit(0, pages - 1, m_overviewPage) * 32;
		bool anySolo = false;
		for(int t = 0; t < SeqTracks; ++t)
			anySolo = anySolo || seq.solo(t);
		const auto outs = outputs();
		// The ruler: a number every four steps, brighter every sixteen
		for(int k = 0; k < 32; k += 4)
			_p.text(ovX(k), sy(58), juce::String(w0 + k + 1), Px{12}, (w0 + k) % 16 ? look::low : look::mid);

		for(int i = 0; i < SeqTracks; ++i)
		{
			const float y = ovTop(i);
			const bool sel = i == m_host.track();
			const bool silent = seq.mute(i) || (anySolo && !seq.solo(i));
			if(sel)
				_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, 33.0f / 3, juce::Colour(0xff0F0F10), 2);
			const int c = processor().trackColour(i);
			_p.box(sx(16), sy(y + 16), juce::String(i + 1), c ? trackHue(c).c[0] : look::ink);
			_p.text(sx(52), sy(y + 21), fittedPx(sentence(m_host.machineName(i)), Px{14}, 130.0f / 3, sel ? 600 : 500),
				Px{14}, sel ? look::ink : silent ? look::low : look::mid, sel ? 600 : 500);

			const int len = p.trackLength[static_cast<size_t>(i)];
			const int playing = processor().playingRowStep(i);
			const float alpha = silent ? 0.4f : 1.0f;
			for(int a = w0; a < w0 + 32; ++a)
			{
				const auto r = ovCell(i, a - w0);
				const auto& st = p.step(i, a % len);
				// A copy of a shorter Track's steps, at 55 %
				const float k = alpha * (a >= len ? 0.55f : 1.0f);
				// A step without a trig as its outline, as the steps above (ticket 40: #1A1A1A filled was 1.2:1)
				if(st.trig)
					_p.rect(r.getX(), r.getY(), r.getWidth(), r.getHeight(), look::ink.withMultipliedAlpha(k), 1);
				else
					_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(),
						juce::Colour(0xff5A5A58).withMultipliedAlpha(k), 1, 0.4f);
				if(st.lockCount)
					_p.dot(r.getRight() - 5.0f / 3, r.getY() + 5.0f / 3, 2.5f / 3, look::orange.withMultipliedAlpha(k),
						look::orange.withMultipliedAlpha(k), 0.1f);
				if(a == playing)
					_p.rect(r.getCentreX() - 1.0f / 3, sy(y), 2.0f / 3, OvH / 3, look::green.withAlpha(0.8f));
			}
			// The pattern's end on this row's steps, its steps darker past it
			const int end = rowSteps(p, i) - w0;
			if(end < 32)
			{
				const float xe = end <= 0 ? ovX(0) : ovX(end) - 1;
				_p.rect(xe, sy(y + 3), ovX(31) + 22.0f / 3 - xe, 9, juce::Colour(0xcc000000));
			}
			// The detail's step on the Track shown
			if(sel && m_seqStep >= w0 && m_seqStep < w0 + 32)
			{
				const auto r = ovCell(i, m_seqStep - w0);
				_p.frame(r.getX() - 0.5f, r.getY() - 0.5f, r.getWidth() + 1, r.getHeight() + 1, look::ink, 1.2f, 0.4f);
			}
			// LEN, its lanes (its parameters locked or added), M and S, its output
			int lanes = static_cast<int>(m_lockLines[static_cast<size_t>(i)].size());
			{
				std::vector<int> locked;
				for(int s = 0; s < SeqSteps; ++s)
				{
					const auto* l = p.locks(i, s);
					for(int k = 0; l && k < p.step(i, s).lockCount; ++k)
						if(std::find(locked.begin(), locked.end(), l[k].parameter) == locked.end())
						{
							locked.push_back(l[k].parameter);
							const auto& added = m_lockLines[static_cast<size_t>(i)];
							lanes += std::find(added.begin(), added.end(), l[k].parameter) == added.end() ? 1 : 0;
						}
				}
			}
			_p.text(sx(1110), sy(y + 21), "len", Px{12}, look::mid);
			_p.text(sx(1136), sy(y + 21), juce::String(len), Px{14}, look::ink);
			_p.text(sx(1180), sy(y + 21), "lanes", Px{12}, look::mid);
			_p.text(sx(1216), sy(y + 21), juce::String(lanes), Px{14}, look::ink);
			_p.text(sx(1270), sy(y + 21), "M", Px{14}, seq.mute(i) ? look::red : look::low);
			_p.text(sx(1290), sy(y + 21), "S", Px{14}, seq.solo(i) ? look::green : look::low);
			const int out = juce::jlimit(0, outs.size() - 1, choiceOf(*m_host.trackParameter("output", i)));
			_p.text(sx(1330), sy(y + 21), sentence(outs[out]), Px{12}, look::mid);
		}
		int most = 1;
		for(int t = 0; t < SeqTracks; ++t)
			most = std::max(most, rowSteps(p, t));
		_p.text(sx(1382), sy(692 - 12), "steps " + juce::String(w0 + 1) + juce::String::fromUTF8("\xe2\x80\x93")
			+ juce::String(w0 + 32) + " of " + juce::String(most), Px{12}, look::mid, 500, Align::Right);
	}

	// ---- Seq, patterns: the 128 patterns, the one asked for, the chain ----

	namespace
	{
		// The v17 patterns (ticket 04, v17-seq.html): eight banks of sixteen from y 66, 54 apart, each cell 72 x 46, 80
		// apart and a group of four 6 more, from x 74; under them the chain from x 80, its entries 80 x 34, 90 apart,
		// ten a page, each its -, + and FILL under it
		juce::Rectangle<float> patternBox(const int _index)
		{
			const int r = _index / 16, k = _index % 16;
			return {sx(74 + static_cast<float>(k * 80 + k / 4 * 6)), sy(66 + static_cast<float>(r) * 54), 24,
				46.0f / 3};
		}
		constexpr float ChainY = 66 + 8 * 54 + 18;
		constexpr int ChainShown = 10;
		juce::Rectangle<float> chainEntryBox(const int _j)
		{
			return {sx(80 + static_cast<float>(_j) * 90), sy(ChainY), 80.0f / 3, 34.0f / 3};
		}
		std::vector<juce::Rectangle<float>> chainEntryWords(const int _j)
		{
			return Painter::wordBoxes(sx(84 + static_cast<float>(_j) * 90), sy(ChainY + 56),
				{juce::String::fromUTF8("\xe2\x88\x92"), "+", "fill"}, Px{14}, WordGap);
		}
		// The chain's row, where a drop falls in the chain: from its first entry to the "+" after its tenth
		bool inChainRow(const juce::Point<float> _mm)
		{
			return _mm.y >= sy(ChainY - 8) && _mm.y < sy(ChainY + 42) && _mm.x >= sx(70)
				&& _mm.x < sx(80 + static_cast<float>(ChainShown) * 90 + 30);
		}
		// "+", after the entries shown, which adds the pattern chosen
		juce::Rectangle<float> chainPlusBox(const int _shown)
		{
			return {sx(80 + static_cast<float>(_shown) * 90 + 4), sy(ChainY + 4), 7, 7};
		}
		// EMPTY, PLAY, MIDI EXPORT, REQUEST at the chain's right, from the right edge
		const char* const PatternWords[]{"empty", "play", "midi export", "request"};
		std::vector<juce::Rectangle<float>> patternWordBoxes()
		{
			std::vector<juce::Rectangle<float>> boxes(4);
			float right = sx(1398 - 16);
			for(int i = 3; i >= 0; --i)
			{
				const float w = Painter::textWidth(PatternWords[i], Px{14}, 600);
				boxes[static_cast<size_t>(i)] = {right - w - 0.8f, sy(ChainY + 22) - Painter::capOf(Px{14}) - 1.2f, w
					+ 1.6f,
					Painter::capOf(Px{14}) + 2.6f};
				right -= w + 6;
			}
			return boxes;
		}
		const juce::Rectangle<float> ChainPagesBox{sx(80), sy(ChainY + 78), 50, 5};
	}

	juce::Rectangle<int> SeqPage::patternCellArea(const int _index) const
	{
		return m_host.toPx(patternBox(juce::jlimit(0, SeqPatterns - 1, _index)));
	}

	juce::Rectangle<int> SeqPage::chainEntryArea(const int _entry) const
	{
		const int j = _entry - m_chainPage * ChainShown;
		return j >= 0 && j < ChainShown ? m_host.toPx(chainEntryBox(j)) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> SeqPage::patternButtonArea(const PatternButton _button) const
	{
		if(_button == PatternButton::Add)
		{
			const int shown = std::min(ChainShown, processor().sequencer().chainLength() - m_chainPage * ChainShown);
			return m_host.toPx(chainPlusBox(std::max(0, shown)));
		}
		return m_host.toPx(patternWordBoxes()[static_cast<size_t>(static_cast<int>(_button) - 1)]);
	}

	void SeqPage::buildPatterns()
	{
		// Where a drop falls in the chain: before the entry under it
		const auto dropIndex = [this](const float _x)
		{
			return juce::jlimit(0, processor().sequencer().chainLength(),
				m_chainPage * ChainShown + juce::roundToInt((_x - sx(80)) / 30));
		};
		const auto setChain = [this](std::vector<ChainEntry> _c, const bool _play)
		{
			processor().editSequencer([&](Sequencer& _s) { _s.setChain(_c); });
			// A chain made, or added to while none plays, takes over at the end of the pattern playing
			if(_play && !_c.empty())
				processor().requestChain();
		};

		// The grid: a click chooses, a drag into the chain inserts there
		for(int index = 0; index < SeqPatterns; ++index)
		{
			Hit cell;
			cell.r = patternBox(index);
			cell.click = [this, index] { m_patternSel = index; };
			cell.drag = [this, index](float, float) { m_patternDrag = index; };
			cell.end = [this, index, dropIndex, setChain]
			{
				m_patternDrag = -1000;
				if(!inChainRow(m_host.press().last))
					return;
				auto c = chainOf(processor().sequencer());
				if(static_cast<int>(c.size()) < MaxChain)
					c.insert(c.begin() + dropIndex(m_host.press().last.x), {static_cast<uint8_t>(index), 1, false});
				setChain(c, processor().chainSlot() < 0);
			};
			m_host.addHit(std::move(cell));
		}

		// The chain: its entries ten a page, "+" the pattern chosen, the page shown; EMPTY, PLAY, MIDI EXPORT, REQUEST
		const auto& seq = processor().sequencer();
		const int pages = (seq.chainLength() + ChainShown - 1) / ChainShown;
		m_chainPage = juce::jlimit(0, std::max(0, pages - 1), m_host.following() && processor().chainSlot() >= 0
			? processor().chainSlot() / ChainShown : m_chainPage);
		int shown = 0;
		for(int j = 0; j < ChainShown; ++j)
		{
			const int e = m_chainPage * ChainShown + j;
			if(e >= seq.chainLength())
				break;
			++shown;
			// The entry: dragged, it moves where it is dropped in the chain, or leaves it dropped outside
			Hit entry;
			entry.r = chainEntryBox(j);
			entry.drag = [this, e](float, float) { m_patternDrag = -1 - e; };
			entry.end = [this, e, dropIndex, setChain]
			{
				m_patternDrag = -1000;
				auto c = chainOf(processor().sequencer());
				const ChainEntry moved = c[static_cast<size_t>(e)];
				const int to = inChainRow(m_host.press().last) ? dropIndex(m_host.press().last.x) : -1;
				c.erase(c.begin() + e);
				if(to >= 0)
					c.insert(c.begin() + (to > e ? to - 1 : to), moved);
				setChain(c, false);
			};
			entry.cursor = juce::MouseCursor::DraggingHandCursor;
			m_host.addHit(std::move(entry));
			const auto change = [this, e, setChain](const std::function<void(ChainEntry&)>& _f)
			{
				auto c = chainOf(processor().sequencer());
				_f(c[static_cast<size_t>(e)]);
				setChain(c, false);
			};
			const auto words = chainEntryWords(j);
			const std::array<std::function<void()>, 3> actions{
				[change] { change([](ChainEntry& _c) { _c.repeats = static_cast<uint8_t>(std::max(1,
					_c.repeats - 1)); }); },
				[change] { change([](ChainEntry& _c) { _c.repeats = static_cast<uint8_t>(std::min(16, _c.repeats
					+ 1)); }); },
				[change] { change([](ChainEntry& _c) { _c.fill = !_c.fill; }); }};
			for(size_t k = 0; k < 3; ++k)
			{
				Hit w;
				w.r = words[k];
				w.click = actions[k];
				m_host.addHit(std::move(w));
			}
		}
		{
			Hit add;
			add.r = chainPlusBox(shown);
			add.click = [this, setChain]
			{
				auto c = chainOf(processor().sequencer());
				if(static_cast<int>(c.size()) >= MaxChain)
					return;
				c.push_back({static_cast<uint8_t>(m_patternSel), 1, false});
				setChain(c, processor().chainSlot() < 0);
				m_chainPage = (static_cast<int>(c.size()) - 1) / ChainShown;
				m_host.follow(false);
			};
			m_host.addHit(std::move(add));
		}
		if(pages > 1)
		{
			Hit page;
			page.r = ChainPagesBox;
			page.click = [this, pages] { m_chainPage = (m_chainPage + 1) % pages; m_host.follow(false); };
			m_host.addHit(std::move(page));
		}
		const std::array<std::function<void()>, 4> actions{
			[setChain] { setChain({}, false); },
			[this] { processor().requestChain(); },
			[this] { m_host.exportPatternMidi(m_patternSel); },
			[this]
			{
				if(auto* p = processor().parameter("pattern"))
					m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(m_patternSel + 1)));
			}};
		const auto boxes = patternWordBoxes();
		for(size_t i = 0; i < 4; ++i)
		{
			Hit b;
			b.r = boxes[i];
			b.click = actions[i];
			// MIDI EXPORT dragged: the pattern's MIDI file, written first into the instrument's temporary folder,
			// dragged to the host (spec 7); the drag starts once per press
			if(i == 2)
			{
				auto started = std::make_shared<bool>(false);
				b.press = [started] { *started = false; };
				b.drag = [this, started](float, float)
				{
					if(*started)
						return;
					*started = true;
					const auto file = processor().patternMidiForDrag(m_patternSel,
						"Pattern " + patternName(m_patternSel));
					if(file == juce::File())
					{
						m_host.toast("Could not write the pattern's MIDI file", true);
						return;
					}
					m_host.dragFileOut(file);
				};
				b.cursor = juce::MouseCursor::DraggingHandCursor;
			}
			m_host.addHit(std::move(b));
		}

		m_host.watch({ScreenX, sy(40), ScreenW, ScreenY + ScreenH - sy(40)}, [this]
		{
			const auto& s = processor().sequencer();
			uint64_t h = mix(static_cast<uint64_t>(processor().currentPattern()),
				static_cast<uint64_t>(processor().chainSlot() + 1));
			h = mix(mix(h, static_cast<uint64_t>(processor().chainPass())),
				static_cast<uint64_t>(m_host.choiceOf("pattern")));
			for(int i = 0; i < s.chainLength(); ++i)
				h = mix(h, static_cast<uint64_t>(s.chainEntry(i).pattern | s.chainEntry(i).repeats << 8
					| (s.chainEntry(i).fill ? 1 << 16 : 0)));
			for(int i = 0; i < SeqPatterns; ++i)
				h = mix(h, patternUsed(s.pattern(i)) ? 1 : 0);
			return mix(h, m_patternClipboard ? 1 : 0);
		});
	}

	void SeqPage::drawPatterns(Painter& _p)
	{
		const auto& seq = processor().sequencer();
		const int playing = processor().currentPattern();
		const auto* asked = processor().parameter("pattern");
		const int want = asked ? juce::roundToInt(asked->convertFrom0to1(asked->getValue())) - 1 : playing;

		// The banks: the pattern playing in ink, the one asked for framed with "next", one holding nothing darker, the
		// one chosen framed in grey
		for(int r = 0; r < 8; ++r)
			_p.text(sx(16), sy(66 + static_cast<float>(r) * 54 + 30), juce::String::charToString(
				static_cast<juce::juce_wchar>('A' + r)), Px{20}, look::mid, 600);
		// Each pattern's first place in the chain, 0 for none
		std::array<int, SeqPatterns> order{};
		for(int e = seq.chainLength() - 1; e >= 0; --e)
			order[static_cast<size_t>(seq.chainEntry(e).pattern)] = e + 1;
		for(int index = 0; index < SeqPatterns; ++index)
		{
			const auto b = patternBox(index);
			const bool used = patternUsed(seq.pattern(index)), pl = index == playing, next = index == want && !pl;
			// One holding steps outlined at 3:1 on the black, an empty one its name alone (ticket 40: #1A1A1A against
			// #0A0A0A, 1.2:1 and 1.04:1, told them apart by the names only)
			if(pl)
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 4.0f / 3);
			if(next)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 4.0f / 3, 0.67f);
			else if(index == m_patternSel && !pl)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::mid, 4.0f / 3, 0.67f);
			else if(used && !pl)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Colour(0xff5A5A58), 4.0f / 3, 0.4f);
			_p.text(b.getX() + 8.0f / 3, b.getY() + 18.0f / 3, patternName(index), Px{12}, pl ? look::black : used
				? look::mid : look::low, pl ? 600 : 500);
			if(next)
				_p.text(b.getX() + 8.0f / 3, b.getY() + 36.0f / 3, "next", Px{12}, look::ink);
			if(const int o = order[static_cast<size_t>(index)])
				_p.text(b.getRight() - 6.0f / 3, b.getY() + 18.0f / 3, juce::String(o), Px{12}, pl ? look::black
					: look::green, 600, Align::Right);
		}

		// The chain: its entries, the one playing green; "+"; the page; what it does now; the words at the right
		_p.text(sx(16), sy(ChainY + 22), "chain", Px{14}, look::mid);
		const int pages = (seq.chainLength() + ChainShown - 1) / ChainShown;
		const int page = juce::jlimit(0, std::max(0, pages - 1), m_chainPage);
		const int slot = processor().chainSlot();
		int shown = 0;
		for(int j = 0; j < ChainShown; ++j)
		{
			const int e = page * ChainShown + j;
			if(e >= seq.chainLength())
				break;
			++shown;
			const auto& c = seq.chainEntry(e);
			const auto b = chainEntryBox(j);
			const bool pl = e == slot;
			// An entry outlined at 3:1, the one playing filled green (ticket 40: #1A1A1A was 1.2:1)
			if(pl)
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::green, 4.0f / 3);
			else
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Colour(0xff5A5A58), 4.0f / 3, 0.4f);
			_p.text(b.getX() + 10.0f / 3, sy(ChainY + 22), patternName(c.pattern), Px{14}, pl ? look::black : look::ink,
				600);
			_p.text(b.getRight() - 6.0f / 3, sy(ChainY + 22), pl ? juce::String(processor().chainPass() + 1) + "/"
				+ juce::String(c.repeats) : "x" + juce::String(c.repeats), Px{12}, pl ? look::black : look::mid, 500,
				Align::Right);
			_p.words(sx(84 + static_cast<float>(j) * 90), sy(ChainY + 56), {juce::String::fromUTF8("\xe2\x88\x92"), "+",
				"fill"}, c.fill ? 2 : -1, Px{14}, look::green, WordGap);
		}
		const auto plus = chainPlusBox(shown);
		_p.text(plus.getX() + 0.5f, sy(ChainY + 24), "+", Px{20}, seq.chainLength() < MaxChain ? look::mid : look::low);
		if(!seq.chainLength())
			_p.text(plus.getRight() + 4, sy(ChainY + 22), "choose a pattern, then +, or drag patterns here", Px{14},
				look::low);
		if(pages > 1)
			_p.text(ChainPagesBox.getX(), sy(ChainY + 90), "entries " + juce::String(page * ChainShown + 1)
				+ juce::String::fromUTF8("\xe2\x80\x93") + juce::String(std::min(seq.chainLength(), (page
					+ 1) * ChainShown))
				+ " of " + juce::String(seq.chainLength()), Px{12}, look::mid);
		if(seq.chainLength())
			_p.text(sx(1398 - 16), sy(ChainY + 90), slot < 0 ? juce::String("play starts it at the pattern's end")
				: "entry " + juce::String(slot + 1) + " of " + juce::String(seq.chainLength()) + ", pass "
					+ juce::String(processor().chainPass() + 1) + " of " + juce::String(seq.chainEntry(slot).repeats),
				Px{12}, look::mid, 500, Align::Right);
		const auto words = patternWordBoxes();
		for(int i = 0; i < 4; ++i)
		{
			const bool live = i == 3 || (i < 2 && seq.chainLength() > 0) || i == 2;
			_p.text(words[static_cast<size_t>(i)].getX() + 0.8f, sy(ChainY + 22), PatternWords[i], Px{14},
				i == 1 && slot >= 0 ? look::green : live ? (i == 3 ? look::ink : look::mid) : look::low, 600);
		}

		// What a drag carries, under the mouse, and where it falls in the chain
		if(m_patternDrag != -1000 && m_host.press().hit >= 0)
		{
			const auto at = m_host.press().last;
			if(inChainRow(at))
			{
				const int i = juce::jlimit(0, seq.chainLength(), page * ChainShown
					+ juce::roundToInt((at.x - sx(80)) / 30))
					- page * ChainShown;
				_p.rect(sx(80 + static_cast<float>(i) * 90) - 2.4f, sy(ChainY), 0.67f, 34.0f / 3, look::green);
			}
			const int carried = m_patternDrag >= 0 ? m_patternDrag : seq.chainEntry(-1 - m_patternDrag).pattern;
			_p.rect(at.x - 9, at.y - 5, 18, 10, juce::Colour(0xff1A1A1A), 4.0f / 3);
			_p.frame(at.x - 9, at.y - 5, 18, 10, look::ink, 4.0f / 3, 0.4f);
			_p.text(at.x, at.y + Painter::capOf(Px{14}) / 2, patternName(carried), Px{14}, look::ink, 600,
				Align::Centre);
		}
	}
}
