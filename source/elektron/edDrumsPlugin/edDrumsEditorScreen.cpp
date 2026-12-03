#include "edDrumsEditor.h"

#include <cmath>
#include <cstring>

#include "edDrumsNames.h"
#include "sophieMachine.h"

// The screen's pages: Sound, Seq (Detail), Master, FX, Kits, Browse, and the Menu panel and the selector over them.
// Positions in mm from t_assets/t.js (sound(), detail(), mix(), fx(), kits(), browse(), menuPanel(), outMenu())
namespace elektron::drums
{
	using namespace ui;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	namespace
	{
		// Sound in the v17 grammar (ticket 02 of .scratch/lockstep-redesign, mockup concepts/v17-sound.html, in its
		// pixels). The rows: a section a row, six a page (voice, layer, filter, amp, LFO 1, sends; then EQ, drive, LFO
		// 2), its colour, its name, its first value large, its drawing, its next seven values. A section's detail: the
		// nine as a chain of drawings, the one shown framed; its drawing across; its values eight a page on two rows of
		// four; what it chooses in words at the foot, its pages as dots
		constexpr int SVoice = 0, SLayer = 1, SFilter = 2, SAmp = 3, SEq = 4;
		constexpr int SDrive = 5, SLfo1 = 6, SLfo2 = 7, SSends = 8;
		const char* const SoundNames[]{"voice", "layer", "filter", "amp", "eq", "drive", "lfo 1", "lfo 2", "sends"};
		juce::Colour soundColour(const int _section)
		{
			static const juce::Colour c[]{look::sky, look::cyan, look::orange, look::red, look::yellow, look::magenta,
				look::violet, juce::Colour(0xffFF6FB0), look::green};
			return c[juce::jlimit(0, 8, _section)];
		}
		const int RowsPage[2][6]{{SVoice, SLayer, SFilter, SAmp, SLfo1, SSends}, {SEq, SDrive, SLfo2, -1, -1, -1}};
		constexpr float RowH = 100, RowY0 = 48;
		juce::Rectangle<float> rowBox(const int _row)
		{
			return {sx(8), sy(RowY0 + static_cast<float>(_row) * RowH), (1398.0f - 16) / 3, (RowH - 8) / 3};
		}
		juce::Rectangle<float> rowDrawing(const int _row)
		{
			return {sx(180), sy(RowY0 + static_cast<float>(_row) * RowH + 14), 240.0f / 3, (RowH - 36) / 3};
		}
		juce::Rectangle<float> rowValue(const int _row, const int _i)
		{
			return {sx(452 + static_cast<float>(_i) * 132), sy(RowY0 + static_cast<float>(_row) * RowH + 16),
				128.0f / 3, 60.0f / 3};
		}
		// The rows' second page, named at the foot, and the pages' dots
		juce::Rectangle<float> rowsPageBox(const int _page)
		{
			if(_page)
				return {sx(16), sy(692 - 30), 120, 6};
			return {sx(1340), sy(692 - 30), 14, 6};
		}
		// The detail: the chain of nine, the drawing, the grid of eight, the foot's words, the pages' dots
		juce::Rectangle<float> chainBox(const int _section)
		{
			const float iw = 64, gap = (1366 - 9 * iw) / 8, x = 16 + static_cast<float>(_section) * (iw + gap);
			return {sx(x - 6), sy(48), (iw + 12) / 3, 90.0f / 3};
		}
		const juce::Rectangle<float> DetailDrawing{sx(216), sy(180), 966.0f / 3, 150.0f / 3};
		// The line under a detail's name: its type, its target, its out, its sample
		const juce::Rectangle<float> SubLine{sx(16), sy(205), 66, 6};
		juce::Rectangle<float> gridBox(const int _i)
		{
			const float cw = 1366.0f / 4;
			return {sx(16 + static_cast<float>(_i % 4) * cw), sy(368 + static_cast<float>(_i / 4) * 160), (cw - 20) / 3,
				140.0f / 3};
		}
		constexpr float FootBase = 692 - 18;
		juce::Rectangle<float> pageDot(const int _page, const int _pages)
		{
			return {sx(1382 - static_cast<float>(_pages - _page) * 22 + 4), sy(FootBase - 14), 18.0f / 3, 18.0f / 3};
		}
		// The words at the foot from x _x in px: their boxes
		std::vector<juce::Rectangle<float>> footWords(const float _x, const juce::StringArray& _words)
		{
			return Painter::wordBoxes(sx(_x), sy(FootBase), _words, Px{16}, WordGap);
		}
		const juce::StringArray GrainWords{"12-bit", "vintage", "clean"}, LayerWords{"load", "clear"};
		const juce::StringArray ShapeWords{"tri", "sin", "sqr", "saw", "exp", "rmp", "rnd"};
		// An LFO's ASSIGN, after its shapes and SYNC's words
		juce::Rectangle<float> assignBox()
		{
			return footWords(700, {"assign"})[0];
		}
		// Sound's COLOR, in the header
		const juce::Rectangle<float> ColourBox{sx(520), sy(17), 46, 7};
		// SLICE's GRID, in the voice's drawing's bottom right corner
		juce::Rectangle<float> sliceGrid()
		{
			return {DetailDrawing.getRight() - 12, DetailDrawing.getBottom() - 5.4f, 11, 4.4f};
		}

		// A word in sentence case: the host's names are in capitals, the redesign writes none
		juce::String sentence(const juce::String& _s)
		{
			const auto l = _s.toLowerCase();
			return l.isEmpty() ? l : l.substring(0, 1).toUpperCase() + l.substring(1);
		}

		// The TUNE (Machine 1) at which a machine plays its NOTE as it is, where the engine adds the two in semitones; -1
		// where TUNE stays its own control (ticket 39 of the v2 map: PITCH). Syntakt: note - offset + TUNE, the offset 64
		// but BD MODERN's 88 and CY ALLOY's 40 (stFastBdModern.cpp, stFastCyAlloy.cpp); FM DRUMS' PTCH about 64; the
		// Sampler's CLEAN grain TUNE - 64 + note - 60
		int tuneReference(const Machine& _machine, const int _grain)
		{
			if(_machine.family == Family::Syntakt)
				return _machine.id == 0 ? 88 : _machine.id == 2 ? 40 : 64;
			if(_machine.family == Family::FmDrums || (_machine == Sampler && vintage::isDt2(_grain)))
				return 64;
			return -1;
		}

		constexpr float SG = cx(2), SC = (22 * Col - 4 + 1.2f) / 16;	// Seq's 16 columns
		const juce::Colour beatA{0xff191B1D}, beatB{0xff111315};
		juce::Colour beat(const int _i) { return (_i / 4) % 2 == 0 ? beatA : beatB; }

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

		// A Track parameter's block, as Sound names it: its hue, its name, its column in the + LOCK menu (VOICE takes two)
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
				{"_note", {&hue::k, "VOICE", 0}}, {"_drv1", {&hue::a, "DRIVE 1", 2}}, {"_drv2", {&hue::a, "DRIVE 2", 3}},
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

		// Machine 1-8 of _page 0, 9-16 of 1, 17-24 of 2, as _machine names them (edDrumsNames.h): empty for one it does
		// not use, and past Machine 8 for a machine of 8 (a Syntakt machine's Machine 9, HOLD, is on no page)
		std::array<juce::String, 8> machineLabels(const Machine& _machine, const int _page, const vintage::SamplerPage& _sampler)
		{
			std::array<juce::String, 8> labels;
			for(size_t i = 0; i < 8; ++i)
			{
				const int index = _page * 8 + static_cast<int>(i);
				if(index >= machineParameters(_machine))
					break;
				if(const char* name = names::control(_machine, index, _sampler))
					labels[i] = name;
			}
			return labels;
		}

		// What an LFO's TARGET lists: Machine 1-24 as _machine names them (the Sampler's by its _grain), "MACHINE n" where
		// it uses none, the rest as the host names them
		juce::StringArray targetLabels(const juce::AudioParameterChoice& _target, const Machine& _machine, const vintage::SamplerPage& _sampler)
		{
			juce::StringArray labels;
			for(int i = 0; i < _target.choices.size(); ++i)
			{
				const int slot = machineOf(static_cast<LfoTarget>(i));
				const char* name = slot >= 0 ? names::control(_machine, slot, _sampler) : nullptr;
				labels.add(name ? juce::String(name) : _target.choices[i].toUpperCase());
			}
			return labels;
		}

		// What VEL TARGET lists: the chain's targets, and on a Cycles machine its Machine 1-6 as it names them
		juce::StringArray velocityLabels(const juce::AudioParameterChoice& _target, const Machine& _machine)
		{
			const bool cycles = _machine.family == Family::FmDrums;
			const int count = cycles ? _target.choices.size() : static_cast<int>(VelocityTarget::Machine1);
			juce::StringArray labels;
			for(int i = 0; i < count; ++i)
			{
				const int slot = i - static_cast<int>(VelocityTarget::Machine1);
				const char* name = slot >= 0 ? names::control(_machine, slot) : nullptr;
				labels.add(name ? juce::String(name) : _target.choices[i].toUpperCase());
			}
			return labels;
		}

		juce::StringArray outputs()
		{
			juce::StringArray o{"MAIN"};
			for(int i = 1; i < 16; ++i)
				o.add("OUT " + juce::String(i));
			return o;
		}

		const juce::StringArray scaleNames{"1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X"};
		// The pattern's length (t-ui-spec, common length)
		const juce::StringArray lengthChoices{"4", "8", "12", "16", "24", "32", "48", "64", "96", "128", "256", "512"};

		juce::String patternName(const int _index)
		{
			return juce::String::charToString(static_cast<juce::juce_wchar>('A' + _index / 16))
				+ juce::String(_index % 16 + 1).paddedLeft('0', 2);
		}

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
				return values[static_cast<size_t>(juce::jlimit(0, static_cast<int>(values.size()) - 1, indexOf(_v) + _n))];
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
					{ConditionKind::NotFill, "NOT FILL"}, {ConditionKind::Pre, "PRE"}, {ConditionKind::NotPre, "NOT PRE"},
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

		// The filter's response, drawn: a biquad's, an EQ's bell, or the Machinedrum's (t.js biq). _mode: Filter Mode's
		// choice, LP, HP, EQ1-EQ5, OFF
		std::function<float(float)> response(const float _fc, const float _q, FilterType _type, int _mode)
		{
			constexpr int Hp = 1, Eq1 = 2, Eq5 = 6, ModeOff = 7;
			// The DT2's as the nearest drawn: a low-pass, EQUALIZER a bell, LEGACY its mode, the combs flat
			if(isDt2(_type))
			{
				const bool legacy = _type == FilterType::Dt2Legacy;
				_mode = _type == FilterType::Dt2Equalizer ? Eq1 + 2 : legacy ? (_mode <= Hp ? _mode : ModeOff)
					: _type == FilterType::Dt2CombMinus || _type == FilterType::Dt2CombPlus ? ModeOff : 0;
				_type = FilterType::Syntakt;
			}
			if(_type == FilterType::Off || (_type != FilterType::Machinedrum && _mode == ModeOff))
				return [](float) { return 0.0f; };
			if(_type != FilterType::Machinedrum && _mode >= Eq1 && _mode <= Eq5)
			{
				const float widths[]{0.7f, 1.1f, 1.6f, 2.4f, 3.4f};
				const float wd = widths[_mode - Eq1];
				return [=](const float _f)
				{
					const float l = std::log2(_f / _fc) * wd;
					return 12 * std::exp(-l * l) * std::min(1.5f, _q / 3);
				};
			}
			if(_type == FilterType::Machinedrum)
				return [=](const float _f)
				{
					const float l = std::log2(_f / _fc);
					return -24 * std::pow(l / 2.5f, 2.0f) * (1 - std::exp(-std::abs(l))) + _q;
				};
			const float w0 = 2 * juce::MathConstants<float>::pi * _fc / 44100, al = std::sin(w0) / (2 * _q),
				co = std::cos(w0), a0 = 1 + al, a1 = -2 * co, a2 = 1 - al;
			const bool hp = _mode == Hp;
			const float b0 = hp ? (1 + co) / 2 : (1 - co) / 2, b1 = hp ? -(1 + co) : 1 - co, b2 = b0;
			return [=](const float _f)
			{
				const float o = 2 * juce::MathConstants<float>::pi * _f / 44100, cr = std::cos(o), ci = std::sin(o),
					c2 = std::cos(2 * o), s2 = std::sin(2 * o);
				const float nr = b0 + b1 * cr + b2 * c2, ni = b1 * ci + b2 * s2, dr = a0 + a1 * cr + a2 * c2,
					di = a1 * ci + a2 * s2;
				return 10 * std::log10((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-9f);
			};
		}

		float wave(const LfoShape _shape, const float _u)
		{
			const float f = _u - std::floor(_u);
			switch(_shape)
			{
			case LfoShape::Sine:		return std::sin(f * 6.2832f);
			case LfoShape::Square:		return f < 0.5f ? 1.0f : -1.0f;
			case LfoShape::Saw:			return 1 - 2 * f;
			case LfoShape::Random:
			{
				const float q = std::sin(std::floor(_u * 16) * 12.9898f) * 43758.5f;
				return (q - std::floor(q)) * 2 - 1;
			}
			case LfoShape::Exponential:	return 1 - f * 2;
			case LfoShape::Ramp:		return f < 0.5f ? 2 * f : 0.0f;
			case LfoShape::Triangle:	break;
			}
			return f < 0.25f ? 4 * f : f < 0.75f ? 2 - 4 * f : 4 * f - 4;
		}

		Cell cellOf(juce::RangedAudioParameter* _p, const juce::String& _name, const float _x, const float _y,
			const float _w, const Hue& _hue, const juce::String& _section)
		{
			Cell c;
			c.parameter = _p;
			c.name = _name;
			c.x = _x;
			c.y = _y;
			c.w = _w;
			c.hue = &_hue;
			c.section = _section;
			return c;
		}

		uint64_t hashOf(const std::vector<juce::RangedAudioParameter*>& _ps)
		{
			uint64_t h = 0;
			for(const auto* p : _ps)
				if(p)
					h = mixFloat(h, p->getValue());
			return h;
		}

		// The Lock of parameter _parameter on _track's step _step, nullptr for none (Pattern::setLock keeps one a parameter)
		// The steps of _track's 64 that hold a Lock of _parameter
		int lockCount(const Pattern& _p, const int _track, const int _parameter)
		{
			int n = 0;
			for(int s = 0; s < SeqSteps; ++s)
				n += lockAt(_p, _track, s, _parameter) ? 1 : 0;
			return n;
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
		case Page::Sound: drawSound(_p); break;
		case Page::Seq: drawSeq(_p); break;
		case Page::Master: drawMaster(_p); break;
		case Page::Fx: drawFx(_p); break;
		case Page::Kits: drawKits(_p); break;
		case Page::Browse: drawBrowse(_p); break;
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

	// ---- Sound: the Track's sections, as rows or one's detail (ticket 02, v17-sound.html) ----

	juce::Rectangle<int> Editor::machinePageArea(const int _page) const
	{
		return toPx(pageDot(_page, soundPages(SVoice)));
	}

	juce::Rectangle<int> Editor::soundChainArea(const int _section) const
	{
		return toPx(chainBox(_section));
	}

	juce::Rectangle<int> Editor::grainArea(const int _i) const
	{
		return toPx(footWords(16, GrainWords)[static_cast<size_t>(juce::jlimit(0, 2, _i))]);
	}

	juce::Rectangle<int> Editor::shapeArea(const int, const int _shape) const
	{
		return toPx(footWords(16, ShapeWords)[static_cast<size_t>(juce::jlimit(0, 6, _shape))]);
	}

	juce::Rectangle<int> Editor::assignArea(const int) const
	{
		return toPx(assignBox());
	}

	juce::Rectangle<int> Editor::colourArea() const
	{
		return toPx(ColourBox);
	}

	juce::Rectangle<int> Editor::layerBlockArea() const
	{
		// The layer's row, or its detail's drawing
		if(m_soundSection == SLayer)
			return toPx(DetailDrawing);
		return m_soundSection < 0 && m_soundRows == 0 ? toPx(rowBox(1)) : juce::Rectangle<int>();
	}

	juce::Rectangle<float> Editor::voiceDropBox() const
	{
		if(m_soundSection == SVoice)
			return DetailDrawing;
		return m_soundSection < 0 && m_soundRows == 0 ? rowBox(0) : juce::Rectangle<float>();
	}

	int Editor::soundPages(const int _section) const
	{
		if(_section == SVoice)
			return machinePages() + 1;
		int shown = 0;
		for(const auto& i : soundItems(_section))
			shown += i.visible && !i.foot ? 1 : 0;
		return std::max(1, (shown + 7) / 8);
	}

	std::vector<Editor::SoundItem> Editor::soundItems(const int _section) const
	{
		const auto t = [this](const juce::String& _suffix) { return trackParameter(_suffix); };
		std::vector<SoundItem> items;
		const auto add = [&](const juce::String& _suffix, const juce::String& _name, const Icon _icon,
			const juce::String& _section) -> SoundItem&
		{
			SoundItem i;
			i.parameter = t(_suffix);
			i.name = _name;
			i.icon = _icon;
			i.section = _section;
			items.push_back(i);
			return items.back();
		};
		switch(_section)
		{
		case SVoice:
		{
			// Machine's pages, eight a page as the machine names them; then the voice's own: PITCH (NOTE, as the pitch
			// played, which holds TUNE on a machine that adds the two: ticket 39), CHOKES, the velocity's target and
			// amount, REPEAT GAP's sync and note (the Sampler's Machine 8, a CRUNCH 12 machine's Machine 7)
			const auto& machine = trackMachine(m_track);
			const int reference = tuneReference(machine, trackGrain(m_track));
			const bool gaps = Engine::repeatsInNotes(machine), sync = choiceOf(*t("gap_sync")) != 0;
			const int gapSlot = machine == Sampler ? 8 : 7;
			for(int page = 0; page < machinePages(); ++page)
			{
				const auto labels = machineLabels(machine, page, samplerPage(m_track));
				for(int i = 0; i < 8; ++i)
				{
					const int n = page * 8 + i + 1;
					const auto& l = labels[static_cast<size_t>(i)];
					auto& item = add("m" + juce::String(n), l.isEmpty() ? "m" + juce::String(n) : l.toLowerCase(),
						n == 1 ? Icon::Tune : Icon::Level, "m");
					item.off = l.isEmpty();
					item.visible = !(n == 1 && reference >= 0) && !(gaps && sync && n == gapSlot);
				}
			}
			auto& pitch = add("note", "pitch", Icon::Tune, "m");
			pitch.format = Format::Pitch;
			if(reference >= 0)
				pitch.shift = choiceOf(*t("m1")) - reference;
			add("chokes", "chokes", Icon::Choice, "").format = Format::Chokes;
			add("vel_target", "vel target", Icon::Choice, "m").labels = velocityLabels(
				*dynamic_cast<const juce::AudioParameterChoice*>(t("vel_target")), machine);
			add("vel_depth", "vel amt", Icon::Depth, "m");
			auto& gapSync = add("gap_sync", "repeat gap", Icon::Choice, "m");
			gapSync.labels = {"free", "sync"};
			gapSync.visible = gaps;
			add("gap_note", "gap note", Icon::Tune, "m").visible = gaps && sync;
			break;
		}
		case SLayer:
		{
			// The layer's own sample (ticket 06 of the v2 map): its 14 values, greyed but ON while it is off
			const std::pair<const char*, Icon> ids[]{{"layer_tune", Icon::Tune}, {"layer_fine", Icon::Tune},
				{"layer_play", Icon::Choice}, {"layer_start", Icon::Wave}, {"layer_length", Icon::Wave},
				{"layer_loop", Icon::Wave}, {"layer_note", Icon::Choice}, {"layer_on", Icon::Choice},
				{"layer_level", Icon::Level}, {"layer_br", Icon::Bit}, {"layer_attack", Icon::Attack},
				{"layer_hold", Icon::Hold}, {"layer_decay", Icon::Decay}, {"layer_offset", Icon::Delay}};
			const char* names[]{"tune", "fine", "play", "start", "length", "loop", "key track", "layer", "level", "br",
				"attack", "hold", "decay", "offset"};
			for(int i = 0; i < 14; ++i)
				add(ids[i].first, names[i], ids[i].second, juce::String(ids[i].first) == "layer_on" ? "ly" : "le");
			break;
		}
		case SFilter:
		{
			// The DT2's types (edDrumsDt2Filters.h) take the same places: FREQ, its p70 under RESO's name or its own,
			// its p68 where MODE and WIDTH sit (LEGACY's LP/HP in MODE; LOWPASS 4 has none); the envelope's five times
			// greyed while ENV AMT is 0
			const auto type = static_cast<FilterType>(choiceOf(t("flt_type")->getParameterID()));
			const bool comb = type == FilterType::Dt2CombMinus || type == FilterType::Dt2CombPlus;
			const bool eq = type == FilterType::Dt2Equalizer, legacy = type == FilterType::Dt2Legacy;
			const bool width = type == FilterType::Machinedrum || type == FilterType::Dt2Multimode || eq || comb;
			add("flt_freq", comb ? "pitch" : eq ? "freq" : "cutoff", Icon::Cutoff, "f");
			add("flt_res", comb ? "feedback" : eq ? "gain" : "reso", Icon::Reso, "f");
			add("flt_key", "key track", Icon::Depth, "f");
			auto& mode = add("flt_mode", "mode", Icon::Choice, "f");
			mode.visible = !width && type != FilterType::Dt2Lowpass4;
			if(legacy)
				mode.labels = {"LP", "HP", "DRY", "DRY", "DRY", "DRY", "DRY", "DRY"};
			const auto widthName = type == FilterType::Dt2Multimode ? "morph" : comb ? "lpf" : "width";
			add("flt_width", widthName, Icon::Width, "f").visible = width;
			add("fenv_depth", "env amt", Icon::Depth, "f");
			const char* ids[]{"fenv_delay", "fenv_attack", "fenv_decay", "fenv_sustain", "fenv_release"};
			const char* names[]{"delay", "attack", "decay", "sustain", "release"};
			const Icon icons[]{Icon::Delay, Icon::Attack, Icon::Decay, Icon::Sustain, Icon::Release};
			for(int i = 0; i < 5; ++i)
				add(ids[i], names[i], icons[i], "fe");
			add("flt_type", "type", Icon::Choice, "f");
			add("fenv_reset", "env retrig", Icon::Choice, "f");
			break;
		}
		case SAmp:
		{
			// The times its mode has (AHD or ADSR), the others hidden, greyed while AMP ENV is off: a Machinedrum
			// voice keeps its own; MODE in words at the foot
			add("level", "level", Icon::Level, "a");
			add("pan", "pan", Icon::Pan, "a").format = Format::Pan;
			add("accent", "accent", Icon::Level, "a");
			add("amp_on", "amp env", Icon::Choice, "a");
			const bool adsr = choiceOf(t("amp_mode")->getParameterID()) == 1;
			const char* ids[]{"amp_attack", "amp_hold", "amp_decay", "amp_sustain", "amp_release"};
			const char* names[]{"attack", "hold", "decay", "sustain", "release"};
			const Icon icons[]{Icon::Attack, Icon::Hold, Icon::Decay, Icon::Sustain, Icon::Release};
			const bool ahd[]{true, true, true, false, false}, adsrs[]{true, false, true, true, true};
			for(int i = 0; i < 5; ++i)
				add(ids[i], names[i], icons[i], "ae").visible = adsr ? adsrs[i] : ahd[i];
			auto& mode = add("amp_mode", "mode", Icon::Choice, "ae");
			mode.labels = {"ahd", "adsr"};
			mode.foot = true;
			break;
		}
		case SEq:
		{
			// The values its type has, named by it (3 BAND's six)
			const int type = choiceOf(t("band_type")->getParameterID());
			const std::array<juce::StringArray, 5> names{{{}, {"hpf", "lpf"}, {"peak freq", "peak gain"},
				{"low f", "low g", "mid f", "mid g", "high f", "high g"}, {"hpf", "lpf"}}};
			const auto& n = names[static_cast<size_t>(juce::jlimit(0, 4, type))];
			for(int i = 0; i < 6; ++i)
				add("band_" + juce::String(i + 1), i < n.size() ? n[i] : "eq " + juce::String(i + 1),
					n.size() == 6 ? (i % 2 ? Icon::Band : Icon::Tune) : i ? Icon::Cutoff : Icon::HighPass,
					"b").visible = i < n.size();
			add("band_type", "type", Icon::Choice, "b").labels = {"off", "cuts", "peak", "3 band", "fine cuts"};
			add("band_after", "place", Icon::Choice, "b").labels = {"pre", "post"};
			break;
		}
		case SDrive:
		{
			// Each drive's amount and mix, its type, before or after the filter; TYPE stays live while it is off,
			// being what turns it on
			for(int d = 0; d < 2; ++d)
			{
				const juce::String pre = d ? "drv2_" : "drv1_", n = juce::String(d + 1), s = d ? "d2" : "d1";
				add(pre + "amount", "amount " + n, Icon::Drive, s);
				add(pre + "mix", "mix " + n, Icon::Level, s);
			}
			for(int d = 0; d < 2; ++d)
				add((d ? "drv2_" : "drv1_") + juce::String("type"), "type " + juce::String(d + 1), Icon::Choice, "");
			for(int d = 0; d < 2; ++d)
				add((d ? "drv2_" : "drv1_") + juce::String("post"), "place " + juce::String(d + 1), Icon::Choice,
					d ? "d2" : "d1").labels = {"pre", "post"};
			break;
		}
		case SLfo1:
		case SLfo2:
		{
			// RATE or HZ as SYNC says, FEEL, TRIG MODE, DEPTH, ON TRACK, TARGET (Machine 1-24 named by the machine of
			// the Track it aims at; LFO 2 aims at no LFO); its shape and SYNC in words at the foot; greyed while it
			// aims nowhere, TARGET staying live, being what turns it on
			const int l = _section == SLfo2 ? 1 : 0;
			const juce::String pre = "lfo" + juce::String(l + 1) + "_", sec = "l" + juce::String(l + 1);
			const bool sync = choiceOf(t(pre + "sync")->getParameterID()) != 0;
			add(pre + "speed", "rate", Icon::Tune, sec).visible = sync;
			add(pre + "hz", "rate", Icon::Tune, sec).visible = !sync;
			add(pre + "feel", "feel", Icon::Choice, sec);
			add(pre + "mode", "trig mode", Icon::Choice, sec);
			add(pre + "depth", "depth", Icon::Depth, sec);
			auto& track = add(pre + "track", "on track", Icon::Choice, sec);
			track.labels.add("own");
			for(int i = 1; i <= 16; ++i)
				track.labels.add(juce::String(i));
			const auto aim = static_cast<LfoTarget>(choiceOf(t(pre + "target")->getParameterID()));
			track.visible = !(!l && aimsAtLfo(aim));
			auto& target = add(pre + "target", "target", Icon::Cutoff, "");
			const int aimed = choiceOf(t(pre + "track")->getParameterID()) - 1;
			target.labels = targetLabels(*dynamic_cast<const juce::AudioParameterChoice*>(target.parameter),
				trackMachine(aimed < 0 ? m_track : aimed), samplerPage(aimed < 0 ? m_track : aimed));
			if(l)
				target.labels.removeRange(static_cast<int>(LfoTarget::Lfo2Speed), 2);
			auto& shape = add(pre + "shape", "wave", Icon::Shape, sec);
			shape.labels = ShapeWords;
			shape.foot = true;
			auto& syncWords = add(pre + "sync", "sync", Icon::Choice, "");
			syncWords.labels = {"hz", "sync"};
			syncWords.foot = true;
			break;
		}
		default:
		{
			const char* ids[]{"send_delay", "send_reverb", "send_chorus", "send_phaser"};
			const char* names[]{"delay", "reverb", "chorus", "phaser"};
			const Icon icons[]{Icon::Echo, Icon::Verb, Icon::Chorus, Icon::Phaser};
			for(int i = 0; i < 4; ++i)
				add(ids[i], names[i], icons[i], "s");
			add("output", "out", Icon::Choice, "s").labels = outputs();
			break;
		}
		}
		return items;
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

	void Editor::buildSound()
	{
		{
			Hit colourHit;
			colourHit.r = ColourBox;
			colourHit.click = [this] { chooseColour(m_track, ColourBox.getX(), ScreenY - 6); };
			addHit(std::move(colourHit));
		}
		// The Track's machine in the header, a click on which opens Browse's machines (cellUp)
		{
			SoundItem machine;
			machine.parameter = trackParameter("machine");
			machine.section = "m";
			addSoundCell(machine, Look::Name, {sx(124), sy(31) - Painter::capOf(Px{16}), 50, 7}, look::ink);
		}
		// What a section's drawing depends on: its values', and the voice's Hit and samples
		const auto watchDrawing = [this](const int _section, const juce::Rectangle<float> _r)
		{
			std::vector<const juce::RangedAudioParameter*> values;
			for(const auto& i : soundItems(_section))
				if(i.parameter)
					values.push_back(i.parameter);
			watch(_r, [this, _section, values]
			{
				uint64_t h = static_cast<uint64_t>(_section);
				for(const auto* p : values)
					h = mixFloat(h, p->getValue());
				if(_section == SVoice || _section == SLayer)
				{
					const auto preview = m_processor.trackPreview();
					h = mix(h, (preview ? preview->serial : 0) * 2 + (m_processor.previewPending() ? 1 : 0));
					h = mix(h, reinterpret_cast<uintptr_t>(m_processor.trackSample(m_track)));
					h = mix(h, reinterpret_cast<uintptr_t>(m_processor.trackSample(Processor::layerSlot(m_track))));
					h = mix(h, static_cast<uint64_t>(m_processor.sophieSound(m_track) + 1));
					const auto& s = m_processor.slices(m_track);
					h = mix(h, static_cast<uint64_t>(s.count));
					for(int i = 0; i < s.count; ++i)
						h = mix(h, s.marks[static_cast<size_t>(i)]);
				}
				return h;
			});
		};

		if(m_soundSection < 0)
		{
			// The rows: a click on a row opens its section; its first value large, its next seven
			for(int r = 0; r < 6; ++r)
			{
				const int s = RowsPage[m_soundRows][r];
				if(s < 0)
					continue;
				Hit open;
				open.r = rowBox(r);
				open.click = [this, s] { showSoundSection(s); m_assign = m_press.assign; };
				open.keepsLocks = true;
				addHit(std::move(open));
				auto items = soundItems(s);
				// The voice's large value its PITCH, its seven its machine's first; another's, its first and next
				std::vector<SoundItem> shown;
				if(s == SVoice)
				{
					shown.push_back(items[static_cast<size_t>(machinePages() * 8)]);
					for(int i = 0; i < 8 && shown.size() < 8; ++i)
						if(items[static_cast<size_t>(i)].visible && !items[static_cast<size_t>(i)].off)
							shown.push_back(items[static_cast<size_t>(i)]);
				}
				else
					for(const auto& i : items)
						if(i.visible && !i.foot && shown.size() < 8)
							shown.push_back(i);
				const float y = RowY0 + static_cast<float>(r) * RowH;
				auto big = shown.front();
				big.name = {};
				big.icon = Icon::None;
				addSoundCell(big, Look::Thin, {sx(40), sy(y + 80) - 4 - 46 * 1.25f / 3, 130.0f / 3, 4 + 46 * 1.25f / 3},
					look::ink, 46);
				for(size_t i = 1; i < shown.size(); ++i)
					addSoundCell(shown[i], Look::Row, rowValue(r, static_cast<int>(i) - 1), soundColour(s));
				watchDrawing(s, rowDrawing(r));
			}
			for(int pg = 0; pg < 2; ++pg)
			{
				Hit page;
				page.r = rowsPageBox(pg);
				page.click = [this] { showSoundRows(1 - m_soundRows); m_assign = m_press.assign; };
				page.keepsLocks = true;
				addHit(std::move(page));
			}
			return;
		}

		// A section's detail: the chain, the way back, its values eight a page, its words at the foot, its pages.
		// Moving between Sound's views keeps ASSIGN armed and the steps in edit, the value they aim at being in another
		// section
		const int s = m_soundSection;
		for(int i = 0; i < SoundSections; ++i)
		{
			Hit go;
			go.r = chainBox(i);
			go.click = [this, i] { showSoundSection(i); m_assign = m_press.assign; };
			go.keepsLocks = true;
			addHit(std::move(go));
		}
		{
			Hit back;
			back.r = {sx(300), sy(17), 40, 7};
			back.click = [this] { showSoundRows(m_soundRows); m_assign = m_press.assign; };
			back.keepsLocks = true;
			addHit(std::move(back));
		}
		const auto items = soundItems(s);
		const int pages = soundPages(s);
		// A machine of fewer pages put on the Track shows its last
		m_machinePage = juce::jlimit(0, pages - 1, m_machinePage);
		const int page = m_machinePage;
		std::vector<size_t> order;		// the grid's items in their slots: the voice's machine pages as they are
		for(size_t i = 0; i < items.size(); ++i)
			if(!items[i].foot && (s == SVoice ? (static_cast<int>(i) < machinePages() * 8
				|| items[i].visible)
				: items[i].visible))
				order.push_back(i);
		std::vector<bool> placed(items.size(), false);
		for(size_t k = 0; k < order.size(); ++k)
		{
			if(static_cast<int>(k / 8) != page)
				continue;
			placed[order[k]] = true;
			addSoundCell(items[order[k]], Look::Thin, gridBox(static_cast<int>(k % 8)),
				look::column(static_cast<int>(k % 4)));
		}
		// The hidden and the foot's: hidden cells (a parameter still has its one control), the foot's in words
		float footX = 16;
		for(size_t i = 0; i < items.size(); ++i)
		{
			if(placed[i])
				continue;
			const auto& item = items[i];
			if(item.foot)
			{
				const auto boxes = footWords(footX, item.labels);
				addSoundCell(item, Look::Words, {sx(footX), sy(FootBase) - Painter::capOf(Px{16}),
					boxes.back().getRight() - sx(footX), 8}, soundColour(s));
				footX = (boxes.back().getRight() - ScreenX) * 3 + 40;
				continue;
			}
			// On another page, or hidden: kept off the screen
			auto hidden = item;
			hidden.visible = false;
			addSoundCell(hidden, Look::Thin, gridBox(0), look::ink);
		}
		for(int p = 0; p < pages; ++p)
		{
			Hit dot;
			dot.r = pageDot(p, pages).expanded(1);
			dot.click = [this, s, p] { showSoundSection(s, p); m_assign = m_press.assign; };
			dot.keepsLocks = true;
			addHit(std::move(dot));
		}
		// The drawing, the chain's (the one shown's too) and the line under the name, which says the section's type,
		// target or out
		watchDrawing(s, DetailDrawing);
		watchDrawing(s, SubLine);
		for(int i = 0; i < SoundSections; ++i)
			watchDrawing(i, chainBox(i));

		if(s == SVoice)
		{
			const int choice = choiceOf(*trackParameter("machine"));
			// The Sampler: GRAIN's three words at the foot, Machine 9 in the middle of each third
			if(choice == m_processor.samplerChoice())
			{
				const auto boxes = footWords(16, GrainWords);
				for(int i = 0; i < 3; ++i)
				{
					Hit grain;
					grain.r = boxes[static_cast<size_t>(i)];
					grain.click = [this, i]
					{
						auto& g = *trackParameter("m9");
						const bool toClean = i == 2 && !vintage::isDt2(trackGrain(m_track));
						setNormalised(g, g.convertTo0to1(static_cast<float>(vintage::GrainValues[static_cast<size_t>(i)])));
						// CLEAN from another grain starts in ONESHOT: Machine 3 was the ROM player's HOLD, which a set
						// may hold above 0, where it would read as another MODE
						if(toClean)
							setNormalised(*trackParameter("m3"), 0);
						// A Sampler saved before the grains holds 0 there: 6 bits, linear, 100 Hz. VINTAGE takes the new
						// Sampler's values instead, in the same click
						const char* own[]{"m10", "m11", "m12"};
						bool unset = true;
						for(const char* id : own)
							unset = unset && trackParameter(id)->getValue() == 0.0f;
						if(i == 1 && unset)
						{
							const auto d = allDefaults(Sampler);
							for(int k = 0; k < 3; ++k)
							{
								auto& p = *trackParameter(own[k]);
								setNormalised(p, p.convertTo0to1(static_cast<float>(d[static_cast<size_t>(vintage::BitsSlot + k)])));
							}
						}
						repaint();
					};
					addHit(std::move(grain));
				}
				watch(boxes[0].getUnion(boxes[2]), [this] { return hashOf({trackParameter("m9")}); });
			}
			// SOPHIE: its 16 factory sounds, a click on the drawing lists them (Machine 1-20 as each sets them)
			if(choice == m_processor.sophieChoice())
			{
				Hit sound;
				sound.r = DetailDrawing;
				sound.click = [this]
				{
					juce::StringArray names;
					for(const char* n : sophie::SoundNames)
						names.add(n);
					openSelector(DetailDrawing.getX() + 1, DetailDrawing.getY() + 4, names,
						[this](const int _i) { return m_processor.sophieSound(m_track) == _i; },
						[this](const int _i) { m_processor.setSophieSound(m_track, _i); repaint(); });
				};
				addHit(std::move(sound));
			}
			// SLICE (ticket 12 of the v2 map): the drawing edits the Track's slices. A click adds a mark where it
			// falls, a drag moves the mark pressed between its neighbours, a double click takes it away; GRID, bottom
			// right, cuts the sample in equal slices
			else if(slicing())
			{
				Hit grid;
				grid.r = sliceGrid();
				grid.click = [this]
				{
					openSelector(DetailDrawing.getRight() - 12, DetailDrawing.getY() + 6, {"2", "4", "8", "16", "32",
						"64"},
						[](int) { return false; }, [this](const int _i) { setEvenSlices(2 << _i); repaint(); });
				};
				Hit edit;
				edit.r = DetailDrawing;
				edit.cursor = juce::MouseCursor::IBeamCursor;
				edit.press = [this] { m_sliceMark = sliceMarkAt(m_press.down.x); };
				edit.click = [this]
				{
					auto sl = m_processor.slices(m_track);
					if(m_sliceMark >= 0)
						return;
					if(sl.count >= Slices::Max - 1)
					{
						toast(juce::String(Slices::Max) + " SLICES AT MOST");
						return;
					}
					sl.marks[static_cast<size_t>(sl.count++)] = sliceFrameAt(m_press.down.x);
					m_processor.setSlices(m_track, sl);
					repaint();
				};
				edit.drag = [this](float, float)
				{
					if(m_sliceMark < 0)
						return;
					auto sl = m_processor.slices(m_track);
					const auto i = static_cast<size_t>(m_sliceMark);
					const uint32_t low = m_sliceMark > 0 ? sl.marks[i - 1] + 1 : 1;
					const uint32_t high = m_sliceMark + 1 < sl.count ? sl.marks[i + 1] - 1
						: std::numeric_limits<uint32_t>::max();
					sl.marks[i] = std::clamp(sliceFrameAt(m_press.last.x), low, std::max(low, high));
					m_processor.setSlices(m_track, sl);
				};
				edit.end = [this] { m_sliceMark = -1; };
				edit.doubleClick = [this]
				{
					const int at = sliceMarkAt(m_press.down.x);
					if(at < 0)
						return;
					auto sl = m_processor.slices(m_track);
					std::copy(sl.marks.begin() + at + 1, sl.marks.begin() + sl.count, sl.marks.begin() + at);
					--sl.count;
					m_processor.setSlices(m_track, sl);
					repaint();
				};
				addHit(std::move(edit));
				addHit(std::move(grid));
			}
			// Elsewhere a click plays the Hit drawn (ticket 37)
			else
			{
				Hit listen;
				listen.r = DetailDrawing;
				listen.click = [this] { m_processor.auditionPreview(); };
				addHit(std::move(listen));
			}
		}
		// The layer: LOAD and CLEAR at the foot
		if(s == SLayer)
		{
			const int slot = Processor::layerSlot(m_track);
			const auto boxes = footWords(16, LayerWords);
			Hit load;
			load.r = boxes[0];
			load.click = [this, slot] { chooseSample(slot); };
			addHit(std::move(load));
			if(m_processor.sampleName(slot).isNotEmpty())
			{
				Hit clear;
				clear.r = boxes[1];
				clear.click = [this, slot] { m_processor.clearSample(slot); layout(); repaint(); };
				addHit(std::move(clear));
			}
		}
		// An LFO's ASSIGN at the foot: armed, the next click on a value it can aim at sets its TARGET
		if(s == SLfo1 || s == SLfo2)
		{
			const int l = s == SLfo2 ? 1 : 0;
			Hit assign;
			assign.r = assignBox();
			assign.click = [this, l]
			{
				m_assign = m_press.assign == l ? -1 : l;
				repaint();
			};
			addHit(std::move(assign));
		}
	}

	bool Editor::slicing() const
	{
		const auto* sample = m_processor.trackSample(m_track);
		if(!sample || sample->pcm.empty()
			|| choiceOf(trackParameter("machine")->getParameterID()) != m_processor.samplerChoice())
			return false;
		const auto page = samplerPage(m_track);
		return vintage::isDt2(page.grain) && Dt2Player::modeOf(page.mode) == Dt2Player::SliceMode;
	}

	uint32_t Editor::sliceFrameAt(const float _x) const
	{
		const auto frames = static_cast<uint32_t>(m_processor.trackSample(m_track)->pcm.size());
		const float u = std::clamp((_x - DetailDrawing.getX()) / DetailDrawing.getWidth(), 0.0f, 1.0f);
		return std::clamp(static_cast<uint32_t>(std::lround(u * static_cast<float>(frames))), 1u,
			std::max(1u, frames - 1));
	}

	int Editor::sliceMarkAt(const float _x) const
	{
		const auto frames = static_cast<float>(m_processor.trackSample(m_track)->pcm.size());
		const auto& s = m_processor.slices(m_track);
		int best = -1;
		float nearest = 1.0f;	// mm
		for(int i = 0; i < s.count; ++i)
		{
			const float x = DetailDrawing.getX()
				+ static_cast<float>(s.marks[static_cast<size_t>(i)]) / frames * DetailDrawing.getWidth();
			if(std::abs(x - _x) <= nearest)
			{
				nearest = std::abs(x - _x);
				best = i;
			}
		}
		return best;
	}

	void Editor::setEvenSlices(const int _slices)
	{
		const auto frames = static_cast<uint64_t>(m_processor.trackSample(m_track)->pcm.size());
		Slices s;
		for(int k = 1; k < _slices && k < Slices::Max; ++k)
			s.marks[static_cast<size_t>(s.count++)] = static_cast<uint32_t>(frames * static_cast<uint64_t>(k)
				/ static_cast<uint64_t>(_slices));
		m_processor.setSlices(m_track, s);
	}

	void Editor::drawSoundSection(Painter& _p, const int _section, const juce::Rectangle<float> _r, const bool _row)
	{
		const auto col = soundColour(_section);
		const auto v = [this](const juce::String& _s) { return trackParameter(_s)->getValue(); };
		const float x = _r.getX(), y = _r.getY(), w = _r.getWidth(), h = _r.getHeight(), cy = _r.getCentreY();
		const bool big = !_row && h > 20;	// the detail's drawing, which holds texts: not the chain's
		// A curve, filled under it at 18 % in a row
		const auto curve = [&](const std::vector<juce::Point<float>>& _pts)
		{
			if(_row && _pts.size() > 1)
			{
				juce::Path fill;
				fill.startNewSubPath(_pts.front().x, _r.getBottom());
				for(const auto& pt : _pts)
					fill.lineTo(pt);
				fill.lineTo(_pts.back().x, _r.getBottom());
				fill.closeSubPath();
				_p.g.setColour(col.withAlpha(0.18f));
				_p.g.fillPath(fill);
			}
			_p.poly(_pts, col, _row ? 0.67f : 0.73f);
		};
		// A sample's columns, what plays brighter
		const auto samples = [&](const Sample* _s, const std::optional<Dt2Player::Span>& _span)
		{
			if(!_s || _s->pcm.empty())
				return false;
			const auto& pcm = _s->pcm;
			const float a = h / 2 - 0.5f;
			const size_t columns = static_cast<size_t>(std::max(1, juce::roundToInt(w / 0.4f)));
			for(size_t c = 0; c < columns; ++c)
			{
				const size_t from = pcm.size() * c / columns;
				const size_t to = std::min(pcm.size(), std::max(from + 1, pcm.size() * (c + 1) / columns));
				const auto [lo, hi] = std::minmax_element(pcm.begin() + static_cast<std::ptrdiff_t>(from),
					pcm.begin() + static_cast<std::ptrdiff_t>(to));
				const float u = (static_cast<float>(c) + 0.5f) / static_cast<float>(columns);
				const bool played = _span && u >= _span->start && u <= _span->end;
				const float top = static_cast<float>(*hi) / 32768, bottom = static_cast<float>(*lo) / 32768;
				_p.rect(x + static_cast<float>(c) * 0.4f, cy - top * a, 0.3f, std::max(0.2f, (top - bottom) * a),
					played ? col.withAlpha(0.5f) : look::low);
			}
			return true;
		};
		const auto plain = [&](const char* _id)
		{
			const auto* p = trackParameter(_id);
			return juce::roundToInt(p->convertFrom0to1(p->getValue()));
		};
		switch(_section)
		{
		case SVoice:
		{
			// The Sampler's sample (or the layer's while it is on) under the Hit rendered apart (ticket 37), greyed
			// while a later one is on its way, what passes full scale red; SOPHIE's factory sound
			const Sample* sample = nullptr;
			std::optional<Dt2Player::Span> span;
			if(choiceOf(trackParameter("machine")->getParameterID()) == m_processor.samplerChoice())
			{
				sample = m_processor.trackSample(m_track);
				const auto grain = vintage::grainOf(trackGrain(m_track));
				if(grain == vintage::Grain::Vintage)
					span = Dt2Player::Span{vintage::startOf(plain("m5")), vintage::endOf(plain("m6"))};
				else if(grain == vintage::Grain::Dt2 && sample)
					span = Dt2Player::span(plain("m3") << 8, plain("m4") << 8, plain("m5") << 8, plain("m6") << 8,
						&m_processor.slices(m_track), static_cast<uint32_t>(sample->pcm.size()));
			}
			else if(plain("layer_on") != 0)
			{
				sample = m_processor.trackSample(Processor::layerSlot(m_track));
				span = Dt2Player::span(0, plain("layer_loop") << 8, plain("layer_start") << 8,
					plain("layer_length") << 8);
			}
			samples(sample, span);
			// The Sampler's file in the drawing's corner, or what it lacks (a factory sample without the image), but
			// in the chain's
			if((_row || big) && choiceOf(trackParameter("machine")->getParameterID()) == m_processor.samplerChoice())
			{
				const auto name = m_processor.sampleName(m_track);
				_p.text(x, y + Painter::capOf(Px{12}), name.isEmpty() ? juce::String("no sample") : name, Px{12},
					name.isEmpty() ? look::mid : col, 500);
			}
			if(big && sample && slicing())
			{
				const auto& sl = m_processor.slices(m_track);
				for(int i = 0; i < sl.count; ++i)
				{
					const float mx = x + static_cast<float>(sl.marks[static_cast<size_t>(i)])
						/ static_cast<float>(sample->pcm.size()) * w;
					_p.line(mx, y, mx, _r.getBottom(), look::mid, 0.2f);
				}
				_p.text(_r.getRight() - 1.5f, _r.getBottom() - 1.8f, "grid", Px{12}, look::ink, 500, Align::Right);
			}
			if(const auto preview = m_processor.trackPreview(); preview && !preview->mid.empty())
			{
				const auto& mid = preview->mid;
				const float a = h / 2 - 0.5f;
				const size_t columns = static_cast<size_t>(std::max(1, juce::roundToInt(w / 0.4f)));
				const auto ink = m_processor.previewPending() ? look::low : col;
				// Its envelope filled, a column of what passes full scale red over it
				juce::Path envelope;
				std::vector<juce::Point<float>> lows;
				std::vector<juce::Rectangle<float>> clipped;
				for(size_t c = 0; c < columns; ++c)
				{
					const size_t from = std::min(mid.size() - 1, mid.size() * c / columns);
					const size_t to = std::max(from + 1, mid.size() * (c + 1) / columns);
					const auto [lo, hi] = std::minmax_element(mid.begin() + static_cast<std::ptrdiff_t>(from),
						mid.begin() + static_cast<std::ptrdiff_t>(std::min(to, mid.size())));
					const float top = std::min(*hi, 1.0f), bottom = std::max(*lo, -1.0f);
					const float cx = x + (static_cast<float>(c) + 0.5f) * 0.4f;
					if(c == 0)
						envelope.startNewSubPath(cx, cy - top * a);
					else
						envelope.lineTo(cx, cy - top * a);
					lows.push_back({cx, cy - std::min(bottom, top - 0.2f / a) * a});
					if(*hi > 1 || *lo < -1)
						clipped.push_back({cx - 0.15f, cy - top * a, 0.3f, (top - bottom) * a});
				}
				for(auto l = lows.rbegin(); l != lows.rend(); ++l)
					envelope.lineTo(*l);
				envelope.closeSubPath();
				_p.g.setColour(ink);
				_p.g.fillPath(envelope);
				for(const auto& r : clipped)
					_p.rect(r.getX(), r.getY(), r.getWidth(), r.getHeight(), look::red);
				if(big)
				{
					const double ms = static_cast<double>(mid.size()) * 1000 / HitPreview::Rate;
					_p.text(_r.getRight(), y + 4, ms < 1000 ? juce::String(juce::roundToInt(ms)) + " ms"
						: juce::String(ms / 1000, 2) + " s", Px{12}, look::mid, 500, Align::Right);
				}
			}
			if(big && choiceOf(trackParameter("machine")->getParameterID()) == m_processor.sophieChoice())
			{
				const int sound = m_processor.sophieSound(m_track);
				_p.text(_r.getCentreX(), cy + 2, sound < 0 ? juce::String("edited")
					: sentence(sophie::SoundNames[static_cast<size_t>(sound)]), Px{20}, look::ink, 600, Align::Centre);
			}
			break;
		}
		case SLayer:
			if(!samples(m_processor.trackSample(Processor::layerSlot(m_track)),
				Dt2Player::span(0, plain("layer_loop") << 8, plain("layer_start") << 8, plain("layer_length") << 8)))
				_p.line(x, cy, x + w, cy, look::low, 0.33f);
			break;
		case SFilter:
		{
			const auto type = static_cast<FilterType>(choiceOf(trackParameter("flt_type")->getParameterID()));
			const auto f = response(20 * std::pow(1000.0f, v("flt_freq")), 0.6f + v("flt_res") * 9, type,
				choiceOf(trackParameter("flt_mode")->getParameterID()));
			std::vector<juce::Point<float>> pts;
			for(int i = 0; i <= 120; ++i)
			{
				const float hz = 20 * std::pow(1000.0f, static_cast<float>(i) / 120);
				pts.push_back({x + w * static_cast<float>(i) / 120, juce::jlimit(y, y + h, y
					+ h * 0.35f - f(hz) / 36 * h * 0.6f)});
			}
			curve(pts);
			break;
		}
		case SAmp:
		{
			// The envelope its mode draws: attack, hold, decay (and sustain, release)
			const bool adsr = choiceOf(trackParameter("amp_mode")->getParameterID()) == 1;
			const float a = 0.05f + v("amp_attack") * 0.2f, hd = adsr ? 0 : v("amp_hold") * 0.2f, d = 0.05f
				+ v("amp_decay") * 0.4f;
			const float s = adsr ? v("amp_sustain") : 0, r = adsr ? 0.05f + v("amp_release") * 0.25f : 0;
			const float top = y + h * 0.08f, bottom = y + h;
			std::vector<juce::Point<float>> pts{{x, bottom}, {x + w * a, top}, {x + w * (a + hd), top},
				{x + w * (a + hd + d), bottom - (bottom - top) * s}};
			if(adsr)
				pts.push_back({x + w * (1 - r), bottom - (bottom - top) * s});
			pts.push_back({x + w * (adsr ? 1.0f : std::min(1.0f, a + hd + d + 0.02f)), bottom});
			pts.push_back({x + w, bottom});
			curve(pts);
			break;
		}
		case SEq:
		{
			const int type = choiceOf(trackParameter("band_type")->getParameterID());
			const auto b = [&](const int _i) { return v("band_" + juce::String(_i)); };
			const auto bell = [](const float _u, const float _f, const float _g)
			{
				return (_g - 0.5f) * 2 * std::exp(-std::pow((_u - _f) / 0.12f, 2.0f));
			};
			const auto sig = [](const float _z) { return 1 / (1 + std::exp(-_z / 0.016f)); };
			std::vector<juce::Point<float>> pts;
			for(int i = 0; i <= 160; ++i)
			{
				const float u = static_cast<float>(i) / 160;
				float l = 0;
				if(type == 1 || type == 4)
					l = 2 * sig(u - b(1)) * (1 - sig(u - std::min(1.0f, b(1) + b(2)))) - 1;
				else if(type == 2)
					l = bell(u, b(1), b(2));
				else if(type == 3)
					l = bell(u, b(1), b(2)) + bell(u, b(3), b(4)) + bell(u, b(5), b(6));
				pts.push_back({x + w * u, cy - juce::jlimit(-1.0f, 1.0f, l) * h * 0.42f});
			}
			curve(pts);
			break;
		}
		case SDrive:
		{
			// Each drive's curve, the second dimmer
			for(int d = 1; d >= 0; --d)
			{
				const float k = 1 + v(d ? "drv2_amount" : "drv1_amount") * 9;
				std::vector<juce::Point<float>> pts;
				for(int i = 0; i <= 60; ++i)
				{
					const float u = static_cast<float>(i) / 60;
					pts.push_back({x + w * u, cy - std::tanh((u - 0.5f) * k) / std::tanh(0.5f * k) * h * 0.42f});
				}
				if(d)
					_p.poly(pts, col.withAlpha(0.45f), 0.6f);
				else
					curve(pts);
			}
			break;
		}
		case SLfo1:
		case SLfo2:
		{
			// Its wave, four cycles, as deep as its depth
			const juce::String pre = _section == SLfo2 ? "lfo2_" : "lfo1_";
			const int shape = choiceOf(trackParameter(pre + "shape")->getParameterID());
			const float depth = std::max(0.15f, std::abs(v(pre + "depth") - 0.5f) * 2);
			std::vector<juce::Point<float>> pts;
			for(int i = 0; i <= 200; ++i)
			{
				const float u = static_cast<float>(i) / 200;
				pts.push_back({x + w * u, cy - wave(static_cast<LfoShape>(shape), u * 4) * depth * h * 0.42f});
			}
			curve(pts);
			break;
		}
		default:
		{
			// The four sends as bars
			const char* ids[]{"send_delay", "send_reverb", "send_chorus", "send_phaser"};
			for(int i = 0; i < 4; ++i)
			{
				const float bx = x + w * (static_cast<float>(i) + 0.5f) / 4, top = std::max(0.02f, v(ids[i]));
				_p.rect(bx - 0.4f, y + h * (1 - top), 0.8f, h * top, col);
			}
			break;
		}
		}
	}

	void Editor::drawSound(Painter& _p)
	{
		drawTop(_p, "sound");
		_p.box(sx(94), sy(26), juce::String(m_track + 1), look::ink);
		{
			const int c = m_processor.trackColour(m_track);
			_p.text(ColourBox.getX(), sy(31), "colour", Px{12}, look::mid);
			_p.text(ColourBox.getX() + 12, sy(31), sentence(trackColourNames()[c]), Px{14}, trackHue(c).c[0], 600);
		}
		const auto ln = [&](const float _x0, const float _y0, const float _x1, const float _y1, const juce::Colour _c)
		{
			_p.line(sx(_x0), sy(_y0), sx(_x1), sy(_y1), _c, 0.5f);
		};
		const auto dots = [&](const int _page, const int _pages)
		{
			for(int p = 0; p < _pages; ++p)
			{
				const auto d = pageDot(p, _pages);
				_p.dot(d.getCentreX(), d.getCentreY(), 1.3f, p == _page ? look::mid : look::black, look::mid, 0.4f);
			}
		};
		if(m_soundSection < 0)
		{
			for(int r = 0; r < 6; ++r)
			{
				const int s = RowsPage[m_soundRows][r];
				if(s < 0)
					continue;
				_p.rect(sx(16), sy(RowY0 + static_cast<float>(r) * RowH + 10), 10.0f / 3, (RowH - 28) / 3,
					soundColour(s), 1);
				_p.text(sx(40), sy(RowY0 + static_cast<float>(r) * RowH + 30), SoundNames[s], Px{16}, look::ink);
				drawSoundSection(_p, s, rowDrawing(r), true);
			}
			// The other page's sections named at the foot, the pages as dots
			_p.text(sx(16), sy(692 - 16), m_soundRows ? "voice   layer   filter   amp   lfo 1   sends"
				: "eq   drive   lfo 2",
				Px{14}, look::mid);
			const auto d = rowsPageBox(0);
			for(int p = 0; p < 2; ++p)
				_p.dot(d.getX() + 2 + static_cast<float>(p) * 6, d.getCentreY(), 1.3f, p == m_soundRows ? look::mid
					: look::black,
					look::mid, 0.4f);
			return;
		}
		const int s = m_soundSection;
		_p.text(sx(300), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all sections"), Px{14}, look::mid);
		// The chain: each section's drawing, its name under it in its colour, the one shown framed, arrows between
		for(int i = 0; i < SoundSections; ++i)
		{
			const auto b = chainBox(i);
			if(i == s)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 2, 0.5f);
			drawSoundSection(_p, i, {b.getX() + 4, b.getY() + 4, b.getWidth() - 8, 13}, false);
			if(i + 1 < SoundSections)
			{
				const float ay = b.getY() + 10.5f, x0 = b.getRight() + 2, x1 = chainBox(i + 1).getX() - 2;
				_p.line(x0, ay, x1, ay, look::low, 0.33f);
				_p.line(x1 - 1.5f, ay - 1, x1, ay, look::low, 0.33f);
				_p.line(x1 - 1.5f, ay + 1, x1, ay, look::low, 0.33f);
			}
			_p.text(b.getCentreX(), b.getBottom() - 2.4f, SoundNames[i], Px{14}, i == s ? look::ink : soundColour(i),
				500,
				Align::Centre);
		}
		// Its name and what it is, its drawing across over a hairline
		juce::String sub;
		switch(s)
		{
		case SVoice: sub = sentence(machineName(m_track)); break;
		case SLayer:
		{
			const auto n = m_processor.sampleName(Processor::layerSlot(m_track));
			sub = n.isEmpty() ? juce::String("no sample") : n;
			break;
		}
		case SFilter: sub = sentence(trackParameter("flt_type")->getCurrentValueAsText()); break;
		case SAmp: sub = choiceOf(trackParameter("amp_mode")->getParameterID()) ? "adsr" : "ahd"; break;
		case SEq: sub = sentence(trackParameter("band_type")->getCurrentValueAsText()); break;
		case SLfo1: case SLfo2:
			sub = "to " + trackParameter(s == SLfo2 ? "lfo2_target"
				: "lfo1_target")->getCurrentValueAsText().toLowerCase();
			break;
		case SSends: sub = "out " + trackParameter("output")->getCurrentValueAsText().toLowerCase(); break;
		default: break;
		}
		_p.text(sx(16), sy(196), sentence(SoundNames[s]), Px{28}, look::ink, 600);
		_p.text(SubLine.getX(), sy(220), sub, Px{14}, look::mid);
		ln(16, 340, 1382, 340, look::hair);
		drawSoundSection(_p, s, DetailDrawing, false);
		// The words at the foot that are not a parameter's: GRAIN, LOAD and CLEAR, ASSIGN
		if(s == SVoice && choiceOf(trackParameter("machine")->getParameterID()) == m_processor.samplerChoice())
			_p.words(sx(16), sy(FootBase), GrainWords, static_cast<int>(vintage::grainOf(trackGrain(m_track))), Px{16},
				soundColour(s), WordGap);
		if(s == SLayer)
			_p.words(sx(16), sy(FootBase), m_processor.sampleName(Processor::layerSlot(m_track)).isEmpty()
				? juce::StringArray{"load"} : LayerWords, -1, Px{16}, soundColour(s), WordGap);
		if(s == SLfo1 || s == SLfo2)
			_p.words(sx(700), sy(FootBase), {"assign"}, m_assign == (s == SLfo2 ? 1 : 0) ? 0 : -1, Px{16},
				soundColour(s),
				WordGap);
		dots(juce::jlimit(0, soundPages(s) - 1, m_machinePage), soundPages(s));
	}


	// ---- Seq, Detail ----

	std::vector<int> Editor::lockLineList() const
	{
		std::vector<int> lines;
		const auto& p = pattern();
		for(int s = 0; s < SeqSteps; ++s)
		{
			const auto* locks = p.locks(m_track, s);
			for(int i = 0; locks && i < p.step(m_track, s).lockCount; ++i)
				if(std::find(lines.begin(), lines.end(), locks[i].parameter) == lines.end())
					lines.push_back(locks[i].parameter);
		}
		for(const int l : m_lockLines[static_cast<size_t>(m_track)])
			if(std::find(lines.begin(), lines.end(), l) == lines.end())
				lines.push_back(l);
		return lines;
	}

	// What the Processor plays on each step, from the same rules (Locks::lane)
	std::vector<Editor::LaneStep> Editor::laneSteps(const int _line, int* _locks) const
	{
		if(isSampleLock(_line))
		{
			std::vector<LaneStep> steps(static_cast<size_t>(SeqSteps), {0.0f, 0.0f, false});
			int count = 0;
			for(int s = 0; s < SeqSteps; ++s)
				if(lockAt(pattern(), m_track, s, _line))
				{
					steps[static_cast<size_t>(s)].locked = true;
					++count;
				}
			if(_locks)
				*_locks = count;
			return steps;
		}
		auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]);
		if(!rp)
		{
			if(_locks)
				*_locks = 0;
			return std::vector<LaneStep>(static_cast<size_t>(SeqSteps), {0.0f, 0.0f, false});
		}
		return m_processor.locks().lane(pattern(), m_track, _line, rp->getValue(),
			[rp](const float _v) { return rp->convertTo0to1(_v); }, _locks);
	}

	// The header of Seq's three views (v17-seq.html): the tabs or the way back, PATTERN (the host's parameter), the
	// pattern's LENGTH, the Track's SCALE, SWING, then LIVE and the Track's COPY, PASTE, CLEAR, SHIFT, and FILL
	void Editor::buildSeqTop(const bool _detail)
	{
		if(_detail)
		{
			Hit back;
			back.r = SeqBackBox;
			back.click = [this] { m_seqTab = 1; };
			addHit(std::move(back));
		}
		else
		{
			const auto tabs = seqTabBoxes();
			for(int i = 0; i < 2; ++i)
			{
				Hit tab;
				tab.r = tabs[static_cast<size_t>(i)];
				tab.click = [this, i] { m_seqTab = i + 1; };
				addHit(std::move(tab));
			}
		}
		{
			Cell pat = cellOf(m_processor.parameter("pattern"), "", sx(seqValueX(_detail, 0)),
				sy(31) - Painter::capOf(Px{16}), 16, hue::t, "");
			pat.look = Look::Name;
			pat.format = Format::Pattern;
			pat.h = Painter::capOf(Px{16}) + 1;
			addCell(pat);
		}
		const auto field = [this, _detail](const int _i, std::function<void(int)> _steps, std::function<void()> _click)
		{
			Hit h;
			h.r = seqFieldBox(_detail, _i);
			h.stepMm = 1.2f;
			h.steps = std::move(_steps);
			h.click = std::move(_click);
			h.cursor = juce::MouseCursor::LeftRightResizeCursor;
			addHit(std::move(h));
		};
		const float listY = sy(36);
		field(1, [this](const int _n)
		{
			editPattern([&](Pattern& _p) { _p.masterLength = juce::jlimit(1, SeqMaxLength, _p.length() + _n); });
		}, [this, _detail, listY]
		{
			openSelector(sx(seqFieldX(_detail, 1)), listY, lengthChoices,
				[this](const int _i) { return pattern().length() == lengthChoices[_i].getIntValue(); },
				[this](const int _i)
				{
					editPattern([&](Pattern& _p) { _p.masterLength = lengthChoices[_i].getIntValue(); });
				});
		});
		// Back to zero: the automatic length (t-ui-spec)
		m_hits.back().doubleClick = [this] { editPattern([](Pattern& _p) { _p.masterLength = Pattern::AutoLength; }); };
		field(2, [this](const int _n)
		{
			editPattern([&](Pattern& _p)
			{
				auto& s = _p.trackScale[static_cast<size_t>(m_track)];
				s = static_cast<StepScale>(juce::jlimit(0, static_cast<int>(StepScale::Count) - 1, static_cast<int>(s)
					+ _n));
			});
		}, [this, _detail, listY]
		{
			openSelector(sx(seqFieldX(_detail, 2)), listY, scaleNames,
				[this](const int _i)
				{
					return static_cast<int>(pattern().trackScale[static_cast<size_t>(m_track)]) == _i;
				},
				[this](const int _i) { editPattern([&](Pattern& _p) {
					_p.trackScale[static_cast<size_t>(m_track)] = static_cast<StepScale>(_i); }); });
		});
		field(3, [this](const int _n) { editPattern([&](Pattern& _p) { _p.swing = juce::jlimit(50, 80, _p.swing
			+ _n); }); },
			{});

		// LIVE (spec 7): the host's notes and the gestures recorded on the steps while the transport plays; COPY,
		// PASTE, CLEAR, SHIFT: the Track shown in the pattern playing; FILL: the pattern's fill conditions while it is
		// on
		const std::array<std::function<void()>, 6> actions{
			[this] { m_processor.setLive(!m_processor.live()); },
			[this] { m_trackClipboard = std::make_unique<Pattern>(pattern()); toast("Track " + juce::String(m_track + 1)
				+ " copied"); },
			[this]
			{
				if(!m_trackClipboard)
					return;
				const Pattern from = *m_trackClipboard;
				editPattern([&](Pattern& _p) { _p.copyTrackFrom(from, m_track, m_track); });
			},
			[this] { editPattern([&](Pattern& _p) { _p.clearTrack(m_track); }); },
			[this]
			{
				// Each step one later, the last first, inside the Track's length, Locks with their step
				const Pattern from = pattern();
				const int len = from.trackLength[static_cast<size_t>(m_track)];
				editPattern([&](Pattern& _p)
				{
					for(int s = 0; s < len; ++s)
					{
						const int src = (s + len - 1) % len;
						auto& d = _p.step(m_track, s);
						const auto& o = from.step(m_track, src);
						const auto* locks = from.locks(m_track, src);
						std::vector<Lock> copy(locks, locks + (locks ? o.lockCount : 0));
						d = o;
						d.lockCount = 0;
						for(const auto& l : copy)
							_p.setLock(m_track, s, l);
						d.trig = o.trig;
					}
				});
			},
			[this]
			{
				const bool on = !m_processor.sequencer().fill();
				m_processor.editSequencer([on](Sequencer& _s) { _s.setFill(on); });
			}};
		// On the patterns tab COPY, PASTE and CLEAR take the pattern chosen, and SHIFT is not there
		const std::array<std::function<void()>, 3> patternActions{
			[this]
			{
				m_patternClipboard = std::make_unique<Pattern>(m_processor.sequencer().pattern(m_patternSel));
				toast("Pattern " + patternName(m_patternSel) + " copied");
			},
			[this]
			{
				if(!m_patternClipboard)
					return;
				const Pattern from = *m_patternClipboard;
				m_processor.editSequencer([&](Sequencer& _s) { _s.editPattern(m_patternSel) = from; });
			},
			[this] { m_processor.editSequencer([this](Sequencer& _s) { _s.clearPattern(m_patternSel); }); }};
		const bool patterns = m_seqTab == 2;
		for(int i = 0; i < 6; ++i)
		{
			if(patterns && i == 4)
				continue;
			Hit b;
			b.r = seqActionBox(_detail, i);
			b.click = patterns && i >= 1 && i <= 3 ? patternActions[static_cast<size_t>(i - 1)]
				: actions[static_cast<size_t>(i)];
			addHit(std::move(b));
		}
		// What the header draws but PATTERN, which its cell watches
		watch({ScreenX, ScreenY, ScreenW, sy(36) - ScreenY}, [this]
		{
			const auto& p = pattern();
			uint64_t h = mix(mix(static_cast<uint64_t>(p.length()), static_cast<uint64_t>(p.swing)),
				static_cast<uint64_t>(p.trackScale[static_cast<size_t>(m_track)]));
			return mix(h, (m_processor.live() ? 1u : 0u) | (m_trackClipboard ? 2u : 0u)
				| (m_processor.fillPlaying() ? 4u : 0u) | (m_patternClipboard ? 8u : 0u));
		});
	}

	void Editor::buildSeq()
	{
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
		const int o0 = m_stepPage * 16;
		{
			const auto modes = seqModeBoxes();
			for(int i = 0; i < 3; ++i)
			{
				Hit b;
				b.r = modes[static_cast<size_t>(i)];
				b.click = [this, i] { m_seqMode = i; };
				addHit(std::move(b));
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
				const auto& s = pattern().step(m_track, _n);
				if(_line < 0)
					return m_seqMode == 0 ? s.trig : m_seqMode == 1 ? s.accent : s.slide;
				return lockAt(pattern(), m_track, _n, _line) != nullptr;
			};
			const auto set = [this, _line](const int _n, const bool _to)
			{
				// The SAMPLE lane writes its Locks from Browse alone
				if(isSampleLock(_line) && _to)
					return;
				auto* p = _line >= 0 ? m_processor.getParameters()[_line] : nullptr;
				auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p);
				editPattern([&](Pattern& _p)
				{
					if(_line < 0)
					{
						auto& s = _p.step(m_track, _n);
						if(m_seqMode == 1)
							s.accent = _to;
						else if(m_seqMode == 2)
							s.slide = _to;
						else
							_p.setTrig(m_track, _n, _to, _to ? 127 : 100);
					}
					else if(!_to)
						_p.removeLock(m_track, _n, static_cast<uint16_t>(_line));
					else if(rp)
						_p.setLock(m_track, _n, static_cast<uint16_t>(_line), rp->convertFrom0to1(rp->getValue()));
				});
			};
			// Ticket 36: a lock lane of a value or a list is drawn on. The press locks its step at the height pointed (the
			// top the parameter's end, as the lane draws it), a drag locks each step it crosses at the pointer's height;
			// Alt takes the Locks crossed off; Shift moves the pressed step's Lock finely, a tenth of the trig row's rate
			const bool drawn = _line >= 0 && !isSampleLock(_line);
			const auto lockAtHeight = [this, _line, _r](const int _n, const float _y)
			{
				auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]);
				if(!rp)
					return;
				const float v = juce::jlimit(0.0f, 1.0f, 1 - (_y - _r.getY() - 0.6f) / (_r.getHeight() - 1.2f));
				const float plain = rp->getNormalisableRange().snapToLegalValue(rp->convertFrom0to1(v));
				editPattern([&](Pattern& _p) { _p.setLock(m_track, _n, static_cast<uint16_t>(_line), plain); });
			};
			const auto across = [this, stepAt](const std::function<void(int)>& _each)
			{
				const int q = stepAt(m_press.last.x);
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
				m_grid.step = m_grid.last = stepAt(m_press.down.x);
				m_grid.was = on(m_grid.step);
				if(!drawn)
					return;
				m_seqStep = m_grid.step;
				if(m_press.mods.isAltDown())
				{
					m_grid.direction = 'e';
					set(m_grid.step, false);
				}
				else if(m_press.mods.isShiftDown())
				{
					m_grid.direction = 'f';
					auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]);
					const auto* lock = lockAt(pattern(), m_track, m_grid.step, _line);
					m_grid.start = !rp ? 0 : lock ? rp->convertTo0to1(lock->value) : rp->getValue();
				}
				else
				{
					m_grid.direction = 'd';
					lockAtHeight(m_grid.step, m_press.down.y);
				}
			};
			h.drag = [this, stepAt, set, lockAtHeight, across, _line](const float _dx, const float _dy)
			{
				m_grid.travel += {_dx, _dy};
				if(m_grid.direction == 'd')
				{
					const float y = m_press.last.y;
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
					auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]);
					if(!rp)
						return;
					const float v = juce::jlimit(0.0f, 1.0f, m_grid.start - m_grid.travel.y / 320);
					const float plain = rp->getNormalisableRange().snapToLegalValue(rp->convertFrom0to1(v));
					const int n = m_grid.step;
					editPattern([&](Pattern& _p) { _p.setLock(m_track, n, static_cast<uint16_t>(_line), plain); });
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
							m_grid.start = static_cast<float>(pattern().step(m_track, m_grid.step).velocity) / 127;
						else
						{
							auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]);
							if(const auto* lock = lockAt(pattern(), m_track, m_grid.step, _line); lock && rp)
								m_grid.start = rp->convertTo0to1(lock->value);
						}
					}
				}
				if(m_grid.direction == 'h')
				{
					const int q = stepAt(m_press.last.x);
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
						editPattern([&](Pattern& _p) { _p.step(m_track, n).velocity =
							static_cast<uint8_t>(std::max(1, juce::roundToInt(v * 127))); });
					else if(auto* rp = dynamic_cast<juce::RangedAudioParameter*>(m_processor.getParameters()[_line]))
					{
						const float plain = rp->convertFrom0to1(v);
						editPattern([&](Pattern& _p) { _p.setLock(m_track, n, static_cast<uint16_t>(_line), plain); });
					}
				}
			};
			h.click = [this, set, _line]
			{
				m_seqStep = m_grid.step;
				// The SAMPLE lane: Browse chooses the step's sample; a drag across its Locks takes them off. A lane drawn
				// on wrote at its press
				if(isSampleLock(_line))
					pickSample(m_grid.step, _line);
				else if(_line < 0 && m_seqMode == 0)
					toggleTrig(m_track, m_grid.step);
				else if(_line < 0)
					set(m_grid.step, !m_grid.was);
			};
			// A double-click toggles once: the trig row leaves the first click's; a lock cell takes the Lock off (the
			// SAMPLE lane's first click has shown Browse)
			h.doubleClick = [this, stepAt, set, _line]
			{
				if(_line >= 0 && !isSampleLock(_line))
					set(stepAt(m_press.down.x), false);
			};
			addHit(std::move(h));
		};
		grid(TrigRow, -1, trigStep);
		for(int i = 0; i < 16; ++i)
		{
			Hit n;
			n.r = stepNumberBox(i);
			n.click = [this, o0, i] { m_seqStep = o0 + i; };
			addHit(std::move(n));
		}

		// LOCKS (u.html, variant 2): + LOCK opens the menu of the Track's parameters over the page; three lanes a page,
		// LANES turns it past three; with none, three empty lanes open the menu too. A lane's X takes it off, asking
		// again first where it holds Locks
		{
			Hit add;
			add.r = addLockBox();
			add.click = [this] { m_lockMenu = !m_lockMenu; };
			addHit(std::move(add));
			const auto& lines = m_lines;
			const int count = static_cast<int>(lines.size());
			m_lockScroll = count > Lanes ? juce::jlimit(0, (count - 1) / Lanes * Lanes, m_lockScroll / Lanes * Lanes) : 0;
			if(count > Lanes)
			{
				Hit page;
				page.r = LanesBox;
				page.click = [this, count] { m_lockScroll = m_lockScroll + Lanes < count ? m_lockScroll + Lanes : 0; };
				addHit(std::move(page));
			}
			for(int r = 0; lines.empty() && r < 3; ++r)
			{
				Hit empty;
				empty.r = laneBox(r);
				empty.click = [this] { m_lockMenu = true; };
				addHit(std::move(empty));
			}
			for(int r = 0; r < Lanes && m_lockScroll + r < count; ++r)
			{
				const int line = lines[static_cast<size_t>(m_lockScroll + r)];
				grid(laneBox(r), line, laneStep);
				Hit x;
				x.r = laneDeleteBox(r);
				// An X's press keeps the line armed (another X's click then arms its own)
				x.press = [this] { m_armedLine = m_press.armed; };
				x.click = [this, line]
				{
					const bool has = lockCount(pattern(), m_track, line) > 0;
					if(has && m_armedLine != line)
					{
						m_armedLine = line;
						return;
					}
					editPattern([&](Pattern& _p)
					{
						for(int s = 0; s < SeqSteps; ++s)
							_p.removeLock(m_track, s, static_cast<uint16_t>(line));
					});
					auto& added = m_lockLines[static_cast<size_t>(m_track)];
					added.erase(std::remove(added.begin(), added.end(), line), added.end());
					m_armedLine = -1;
				};
				addHit(std::move(x));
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
					editPattern([&](Pattern& _p) { _steps(_p.step(m_track, m_seqStep), _n); });
				};
				h.click = std::move(_click);
				h.cursor = juce::MouseCursor::LeftRightResizeCursor;
				addHit(std::move(h));
			};
			const auto listField = [this, stepField](const int _i, const StepList& _list,
				std::function<int(const Step&)> _get, std::function<void(Step&, int)> _put)
			{
				stepField(_i, 4, [&_list, _get, _put](Step& _s, const int _n) { _put(_s, _list.stepped(_get(_s), _n)); },
					[this, _i, &_list, _get, _put]
					{
						openSelector(stepFieldBox(_i).getX(), stepFieldBox(_i).getY(), _list.names,
							[this, &_list, _get](const int _k) { return _list.indexOf(_get(pattern().step(m_track, m_seqStep))) == _k; },
							[this, &_list, _put](const int _k) { editPattern([&](Pattern& _p) {
								_put(_p.step(m_track, m_seqStep), _list.values[static_cast<size_t>(_k)]); }); });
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
			}, [this]
			{
				openSelector(stepFieldBox(2).getX(), stepFieldBox(2).getY(), conditionList().names,
					[this](const int _i) { return conditionList().indexOf(pattern().step(m_track, m_seqStep).condition) == _i; },
					[this](const int _i) { editPattern([&](Pattern& _p) {
						_p.step(m_track, m_seqStep).condition = conditionList().conditions[static_cast<size_t>(_i)]; }); });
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
				const auto& p = pattern();
				m_stepClipboard = p.step(m_track, m_seqStep);
				const auto* l = p.locks(m_track, m_seqStep);
				m_stepLocksClipboard.assign(l, l + (l ? m_stepClipboard.lockCount : 0));
				m_stepCopied = true;
				toast("Step " + juce::String(m_seqStep + 1) + " copied");
			};
			addHit(std::move(copy));
			Hit paste;
			paste.r = StepPasteBox;
			paste.click = [this]
			{
				if(!m_stepCopied)
					return;
				editPattern([&](Pattern& _p)
				{
					_p.setTrig(m_track, m_seqStep, false);
					Step s = m_stepClipboard;
					s.lockCount = 0;
					s.lockFirst = 0;
					_p.step(m_track, m_seqStep) = s;
					for(const auto& l : m_stepLocksClipboard)
						_p.setLock(m_track, m_seqStep, l);
				});
			};
			addHit(std::move(paste));
		}
		watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			const auto& p = pattern();
			uint64_t h = mix(static_cast<uint64_t>(p.length()), static_cast<uint64_t>(p.swing));
			h = mix(h, static_cast<uint64_t>(p.trackLength[static_cast<size_t>(m_track)]));
			h = mix(h, static_cast<uint64_t>(p.trackScale[static_cast<size_t>(m_track)]));
			for(int s = 0; s < SeqSteps; ++s)
			{
				const auto& st = p.step(m_track, s);
				h = mix(h, static_cast<uint64_t>((st.trig ? 1 : 0) | (st.accent ? 2 : 0) | (st.slide ? 4 : 0)) | st.velocity << 3
					| static_cast<uint64_t>(st.lockCount) << 11);
				// A step's condition decides what its lanes draw
				h = mix(h, static_cast<uint64_t>(st.condition.kind) | static_cast<uint64_t>(st.condition.a) << 8
					| static_cast<uint64_t>(st.condition.b) << 16);
				const auto* l = p.locks(m_track, s);
				for(int i = 0; l && i < st.lockCount; ++i)
					h = mix(mixFloat(mix(h, l[i].parameter), l[i].value), l[i].sample);
				if(s == m_seqStep)
					h = mix(mix(mix(mix(mix(mix(h, static_cast<uint64_t>(st.timing + 64)), st.ratchets), st.ratchetRate),
						static_cast<uint64_t>(st.ratchetVelocity + 128)), st.note), st.gate)
						^ conditionList().indexOf(st.condition);
			}
			h = mix(h, (m_processor.live() ? 1u : 0u) | (m_stepCopied ? 2u : 0u) | (m_trackClipboard ? 4u : 0u)
				| (m_processor.fillPlaying() ? 8u : 0u));
			return mix(h, static_cast<uint64_t>(m_processor.playingStep(m_track) + 1));
		});

		// + LOCK's menu, over all the rest: an entry without a lane adds one, at its page; a press beside the entries
		// shuts it
		if(m_lockMenu)
		{
			Hit shut;
			shut.r = {ScreenX, ScreenY, ScreenW, ScreenH};
			shut.click = [this] { m_lockMenu = false; };
			shut.cursor = juce::MouseCursor::NormalCursor;
			addHit(std::move(shut));
			m_menuEntries = lockMenuEntries();
			for(const auto& e : m_menuEntries)
			{
				if(e.taken)
					continue;
				Hit h;
				h.r = e.r;
				h.click = [this, parameter = e.parameter]
				{
					m_lockLines[static_cast<size_t>(m_track)].push_back(parameter);
					m_lockMenu = false;
					m_lockScroll = (static_cast<int>(lockLineList().size()) - 1) / Lanes * Lanes;
				};
				addHit(std::move(h));
			}
		}
	}

	std::vector<Editor::MenuEntry> Editor::lockMenuEntries() const
	{
		const int used = machineParameters(trackMachine(m_track));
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
				? juce::String(_section.name) : juce::String(), lockName(_p),
				std::find(lines.begin(), lines.end(), index) != lines.end()});
		};
		std::vector<const juce::RangedAudioParameter*> layer;
		for(const auto& id : m_processor.trackIds(m_track))
		{
			auto* p = m_processor.parameter(id);
			const int index = p->getParameterIndex();
			if(!m_processor.locks().lockable(index, m_track))
				continue;
			const auto& target = m_processor.lockTarget(index);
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
		if(trackMachine(m_track) == Sampler)
			sampleEntry(SampleLock, hue::k, "SAMPLE");
		sampleEntry(SampleLayerLock, hue::g, "LAYER SAMPLE");
		// SAMPLE LAYER under the two drives, seven a column below a row for its name
		const int below = std::max(rows[2], rows[3]) + 1;
		for(size_t i = 0; i < layer.size(); ++i)
			add(*layer[i], laneSection("_layer"), 2 + static_cast<int>(i) / 7, below + static_cast<int>(i) % 7, i == 0);
		return entries;
	}

	juce::Rectangle<int> Editor::seqButtonArea(const SeqButton _button) const
	{
		switch(_button)
		{
		case SeqButton::AddLock: return toPx(addLockBox());
		case SeqButton::Lanes: return toPx(LanesBox);
		case SeqButton::Live: return toPx(seqActionBox(m_seqTab == 0, 0));
		case SeqButton::PatLength: return toPx(seqFieldBox(m_seqTab == 0, 1));
		default: return toPx(seqModeBoxes()[static_cast<size_t>(static_cast<int>(_button)
			- static_cast<int>(SeqButton::Vel))]);
		}
	}

	juce::Rectangle<int> Editor::trigRowArea() const
	{
		return toPx(TrigRow);
	}

	juce::Rectangle<int> Editor::laneArea(const int _row) const
	{
		return toPx(laneBox(_row));
	}

	juce::Rectangle<int> Editor::laneDeleteArea(const int _row) const
	{
		return toPx(laneDeleteBox(_row));
	}

	juce::Rectangle<int> Editor::lockMenuArea(const int _parameter) const
	{
		if(!m_lockMenu)
			return {};
		for(const auto& e : m_menuEntries)
			if(e.parameter == _parameter && !e.taken)
				return toPx(e.r);
		return {};
	}

	void Editor::drawSeqTop(Painter& _p, const bool _detail)
	{
		drawTop(_p, "Seq");
		if(_detail)
		{
			_p.box(sx(80), sy(26), juce::String(m_track + 1), look::ink);
			_p.text(sx(110), sy(31), fittedPx(sentence(machineName(m_track)), Px{16}, sx(230) - sx(110), 600), Px{16},
				look::ink, 600);
			_p.text(SeqBackBox.getX() + 0.7f, sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all Tracks"), Px{14},
				look::mid);
		}
		else
			_p.words(sx(80), sy(31), {"tracks", "patterns"}, m_seqTab - 1, Px{16}, look::green, WordGap);
		const auto& p = pattern();
		const juce::String values[]{{}, juce::String(p.length()),
			scaleNames[static_cast<int>(p.trackScale[static_cast<size_t>(m_track)])].toLowerCase(),
			juce::String(p.swing) + " %"};
		for(int i = 0; i < 4; ++i)
		{
			_p.text(sx(seqFieldX(_detail, i)), sy(31), SeqFields[i], Px{12}, look::mid);
			_p.text(sx(seqValueX(_detail, i)), sy(31), values[i], Px{16}, look::ink, 600);
		}
		// LIVE's ring, filled while it records; PASTE dim with nothing copied; FILL green while it plays
		const bool live = m_processor.live();
		_p.dot(sx(seqActionX(_detail, 0) - 12), sy(26), 5.0f / 3, live ? look::red : look::black, look::red, 0.67f);
		const bool patterns = m_seqTab == 2;
		for(int i = 0; i < 6; ++i)
		{
			if(patterns && i == 4)
				continue;
			const bool copied = patterns ? m_patternClipboard != nullptr : m_trackClipboard != nullptr;
			const auto colour = i == 0 ? look::ink : i == 2 && !copied ? look::low
				: i == 5 && m_processor.fillPlaying() ? look::green : look::mid;
			_p.text(sx(seqActionX(_detail, i)), sy(31), SeqActions[i], Px{14}, colour);
		}
	}

	void Editor::drawSeq(Painter& _p)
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
		const auto& p = pattern();
		const int o0 = m_stepPage * 16;
		const int length = p.trackLength[static_cast<size_t>(m_track)];
		const int playing = m_processor.playingStep(m_track);

		// The steps: a trig (or in ACCENT and SLIDE the step's) in ink, a trig of another mode dimmer; past the Track's
		// length at a third; a dot where it locks; its marks (condition, ratchets, micro timing, a slide to the next);
		// the step playing underlined green; the step chosen framed
		for(int i = 0; i < 16; ++i)
		{
			const int n = o0 + i;
			const auto& st = p.step(m_track, n);
			const auto b = trigBox(i);
			const bool on = m_seqMode == 0 ? st.trig : m_seqMode == 1 ? st.accent : st.slide;
			auto fill = on ? look::ink : st.trig ? juce::Colour(0xff3A3A3A) : juce::Colour(0xff1A1A1A);
			if(n >= length)
				fill = fill.withMultipliedAlpha(0.35f);
			_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), fill, 2);
			const auto mark = on ? juce::Colour(0x99000000) : look::mid;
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
			if(n == playing)
				_p.rect(b.getX(), b.getBottom() + 1, b.getWidth(), 0.67f, look::green);
			const bool sel = n == m_seqStep;
			_p.text(b.getX() + 8.0f / 3, sy(142), juce::String(n + 1), Px{12}, sel ? look::ink : i % 4 ? look::low
				: look::mid, sel ? 600 : 500);
			if(sel)
				_p.frame(b.getX() - 4.0f / 3, b.getY() - 4.0f / 3, b.getWidth() + 8.0f / 3, b.getHeight() + 8.0f / 3,
					look::ink,
					8.0f / 3, 0.67f);
		}

		// The lanes: a parameter each, three a page, in its section's colour; its name (or the X's question) and its X;
		// its values step by step over a hairline
		const auto& lines = m_lines;
		const int count = static_cast<int>(lines.size());
		const auto& params = m_processor.getParameters();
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
				: sample ? juce::String(layerSample ? "layer sample" : "sample") : lockName(*rp).toLowerCase();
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
					if(const auto* l = at(q).locked ? lockAt(p, m_track, o0 + q, line) : nullptr)
						word(q, withoutExtension(m_processor.lockSampleName(l->sample)), colour, 600, 1);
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
		const auto& st = p.step(m_track, m_seqStep);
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
			const juce::String names[]{"note", "length", "condition", "micro", "ratchet", "speed", "vel curve",
				"velocity"};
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
				_p.rect(e.r.getX(), e.r.getY(), e.r.getWidth(), e.r.getHeight(), e.taken ? juce::Colour(0xff0E0E0E)
					: juce::Colour(0xff1A1A1A), 0.6f);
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
			return static_cast<int>(std::ceil(_p.length() * 0.25 / stepQuarters(_p.trackScale[static_cast<size_t>(_track)])
				- 1e-9));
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

	juce::Rectangle<int> Editor::overviewNumberArea(const int _track) const
	{
		return toPx(numberBox(_track));
	}

	juce::Rectangle<int> Editor::overviewStepArea(const int _track, const int _step) const
	{
		return toPx(ovCell(_track, juce::jlimit(0, 31, _step - m_overviewPage * 32)));
	}

	void Editor::buildOverview()
	{
		const auto& p = pattern();
		const int pages = overviewPages(p);
		m_overviewPage = juce::jlimit(0, pages - 1, m_overviewPage);
		const int w0 = m_overviewPage * 32;
		// The step page shown, a click on which shows the next
		if(pages > 1)
		{
			Hit page;
			page.r = OvPagesBox;
			page.click = [this, pages] { m_overviewPage = (m_overviewPage + 1) % pages; m_follow = false; };
			addHit(std::move(page));
		}

		for(int i = 0; i < SeqTracks; ++i)
		{
			const float y = ovTop(i);
			// The row's name opens its detail; its number, in its colour, the colours
			Hit name;
			name.r = {sx(8), sy(y), 176.0f / 3, 33.0f / 3};
			name.click = [this, i] { showTrack(i); m_seqTab = 0; };
			addHit(std::move(name));
			Hit number;
			number.r = numberBox(i);
			number.click = [this, i] { chooseColour(i, numberBox(i).getRight(), numberBox(i).getY() - 8); };
			addHit(std::move(number));
			// LEN: the Track's length, a drag by the step
			Hit len;
			len.r = {sx(1106), sy(y + 5), 22, 7};
			len.stepMm = 1.2f;
			len.steps = [this, i](const int _n)
			{
				editPattern([&](Pattern& _q) { _q.trackLength[static_cast<size_t>(i)] =
					juce::jlimit(1, SeqSteps, _q.trackLength[static_cast<size_t>(i)] + _n); });
			};
			len.cursor = juce::MouseCursor::LeftRightResizeCursor;
			addHit(std::move(len));
			Hit mute;
			mute.r = {sx(1266), sy(y + 5), 5, 7};
			mute.click = [this, i]
			{
				const bool on = !m_processor.sequencer().mute(i);
				m_processor.editSequencer([i, on](Sequencer& _s) { _s.setMute(i, on); });
			};
			addHit(std::move(mute));
			Hit solo;
			solo.r = {sx(1286), sy(y + 5), 5, 7};
			solo.click = [this, i]
			{
				const bool on = !m_processor.sequencer().solo(i);
				m_processor.editSequencer([i, on](Sequencer& _s) { _s.setSolo(i, on); });
			};
			addHit(std::move(solo));

			// The row: the same gestures as the detail's trigs, on the step its copy repeats
			const auto cellAt = [w0](const float _x) { return w0 + ovAt(_x); };
			const auto aim = [this, i, w0, cellAt](const float _x)
			{
				const auto& q = pattern();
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
				m_grid.step = m_grid.last = aim(m_press.down.x);
				const auto& q = pattern();
				const int n = m_grid.step % q.trackLength[static_cast<size_t>(i)];
				m_grid.was = q.step(i, n).trig;
				m_grid.start = static_cast<float>(q.step(i, n).velocity) / 127;
			};
			row.drag = [this, i, cellAt](const float _dx, const float _dy)
			{
				m_grid.travel += {_dx, _dy};
				const int len = pattern().trackLength[static_cast<size_t>(i)];
				const auto set = [this, i, len](const int _a, const bool _on)
				{
					editPattern([&](Pattern& _q)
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
					const int q = cellAt(m_press.last.x);
					for(int a = std::min(q, m_grid.last); a <= std::max(q, m_grid.last); ++a)
						set(a, m_grid.to);
					m_grid.last = q;
				}
				else if(m_grid.direction == 'v')
				{
					const float v = juce::jlimit(0.0f, 1.0f, m_grid.start - m_grid.travel.y / 32);
					const int n = m_grid.step % len;
					editPattern([&](Pattern& _q) { _q.step(i, n).velocity = static_cast<uint8_t>(std::max(1, juce::roundToInt(v * 127))); });
				}
			};
			row.click = [this, i]
			{
				const auto& q = pattern();
				const int n = m_grid.step % q.trackLength[static_cast<size_t>(i)];
				// What a double-click puts back
				m_undoTrack = i;
				m_undoStep = n;
				m_undo = q.step(i, n);
				const auto* l = q.locks(i, n);
				m_undoLocks.assign(l, l + (l ? m_undo.lockCount : 0));
				toggleTrig(i, n);
			};
			// The second click does not toggle again: a trig the first took off comes back with its values and Locks,
			// and the step opens in the Track's detail
			row.doubleClick = [this, i, aim]
			{
				const auto& q = pattern();
				const int n = aim(m_press.down.x) % q.trackLength[static_cast<size_t>(i)];
				if(m_undoTrack == i && m_undoStep == n && m_undo.trig && !q.step(i, n).trig)
					editPattern([&](Pattern& _q)
					{
						Step s = m_undo;
						s.lockCount = 0;
						s.lockFirst = 0;
						_q.step(i, n) = s;
						for(const auto& l : m_undoLocks)
							_q.setLock(i, n, l);
					});
				m_undoTrack = -1;
				m_track = i;
				m_processor.setShownTrack(i);
				m_seqStep = n;
				m_stepPage = n / 16;
				m_seqTab = 0;
			};
			addHit(std::move(row));
		}

		watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			const auto& q = pattern();
			uint64_t h = mix(mix(static_cast<uint64_t>(q.length()), m_processor.fillPlaying() ? 1 : 0),
				static_cast<uint64_t>(q.swing));
			h = mix(h, (m_processor.live() ? 1u : 0u) | (m_trackClipboard ? 2u : 0u));
			for(int t = 0; t < SeqTracks; ++t)
			{
				h = mix(mix(h, static_cast<uint64_t>(q.trackLength[static_cast<size_t>(t)])),
					static_cast<uint64_t>(q.trackScale[static_cast<size_t>(t)]));
				h = mix(h, static_cast<uint64_t>(m_processor.playingRowStep(t) + 1));
				h = mix(h, (m_processor.sequencer().mute(t) ? 1u : 0u) | (m_processor.sequencer().solo(t) ? 2u : 0u));
				h = mix(h, static_cast<uint64_t>(m_processor.trackColour(t)));
				h = mixFloat(h, trackParameter("output", t)->getValue());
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
	}

	void Editor::drawOverview(Painter& _p)
	{
		const auto& p = pattern();
		const auto& seq = m_processor.sequencer();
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
			const bool sel = i == m_track;
			const bool silent = seq.mute(i) || (anySolo && !seq.solo(i));
			if(sel)
				_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, 33.0f / 3, juce::Colour(0xff0F0F10), 2);
			const int c = m_processor.trackColour(i);
			_p.box(sx(16), sy(y + 16), juce::String(i + 1), c ? trackHue(c).c[0] : look::ink);
			_p.text(sx(52), sy(y + 21), fittedPx(sentence(machineName(i)), Px{14}, 130.0f / 3, sel ? 600 : 500), Px{14},
				sel ? look::ink : silent ? look::low : look::mid, sel ? 600 : 500);

			const int len = p.trackLength[static_cast<size_t>(i)];
			const int playing = m_processor.playingRowStep(i);
			const float alpha = silent ? 0.4f : 1.0f;
			for(int a = w0; a < w0 + 32; ++a)
			{
				const auto r = ovCell(i, a - w0);
				const auto& st = p.step(i, a % len);
				// A copy of a shorter Track's steps, at 55 %
				const float k = alpha * (a >= len ? 0.55f : 1.0f);
				_p.rect(r.getX(), r.getY(), r.getWidth(), r.getHeight(), (st.trig ? look::ink
					: juce::Colour(0xff1A1A1A)).withMultipliedAlpha(k), 1);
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
			const int out = juce::jlimit(0, outs.size() - 1, choiceOf(*trackParameter("output", i)));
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

	juce::Rectangle<int> Editor::patternCellArea(const int _index) const
	{
		return toPx(patternBox(juce::jlimit(0, SeqPatterns - 1, _index)));
	}

	juce::Rectangle<int> Editor::chainEntryArea(const int _entry) const
	{
		const int j = _entry - m_chainPage * ChainShown;
		return j >= 0 && j < ChainShown ? toPx(chainEntryBox(j)) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::patternButtonArea(const PatternButton _button) const
	{
		if(_button == PatternButton::Add)
		{
			const int shown = std::min(ChainShown, m_processor.sequencer().chainLength() - m_chainPage * ChainShown);
			return toPx(chainPlusBox(std::max(0, shown)));
		}
		return toPx(patternWordBoxes()[static_cast<size_t>(static_cast<int>(_button) - 1)]);
	}

	void Editor::buildPatterns()
	{
		// Where a drop falls in the chain: before the entry under it
		const auto dropIndex = [this](const float _x)
		{
			return juce::jlimit(0, m_processor.sequencer().chainLength(),
				m_chainPage * ChainShown + juce::roundToInt((_x - sx(80)) / 30));
		};
		const auto setChain = [this](std::vector<ChainEntry> _c, const bool _play)
		{
			m_processor.editSequencer([&](Sequencer& _s) { _s.setChain(_c); });
			// A chain made, or added to while none plays, takes over at the end of the pattern playing
			if(_play && !_c.empty())
				m_processor.requestChain();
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
				if(!inChainRow(m_press.last))
					return;
				auto c = chainOf(m_processor.sequencer());
				if(static_cast<int>(c.size()) < MaxChain)
					c.insert(c.begin() + dropIndex(m_press.last.x), {static_cast<uint8_t>(index), 1, false});
				setChain(c, m_processor.chainSlot() < 0);
			};
			addHit(std::move(cell));
		}

		// The chain: its entries ten a page, "+" the pattern chosen, the page shown; EMPTY, PLAY, MIDI EXPORT, REQUEST
		const auto& seq = m_processor.sequencer();
		const int pages = (seq.chainLength() + ChainShown - 1) / ChainShown;
		m_chainPage = juce::jlimit(0, std::max(0, pages - 1), m_follow && m_processor.chainSlot() >= 0
			? m_processor.chainSlot() / ChainShown : m_chainPage);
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
				auto c = chainOf(m_processor.sequencer());
				const ChainEntry moved = c[static_cast<size_t>(e)];
				const int to = inChainRow(m_press.last) ? dropIndex(m_press.last.x) : -1;
				c.erase(c.begin() + e);
				if(to >= 0)
					c.insert(c.begin() + (to > e ? to - 1 : to), moved);
				setChain(c, false);
			};
			entry.cursor = juce::MouseCursor::DraggingHandCursor;
			addHit(std::move(entry));
			const auto change = [this, e, setChain](const std::function<void(ChainEntry&)>& _f)
			{
				auto c = chainOf(m_processor.sequencer());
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
				addHit(std::move(w));
			}
		}
		{
			Hit add;
			add.r = chainPlusBox(shown);
			add.click = [this, setChain]
			{
				auto c = chainOf(m_processor.sequencer());
				if(static_cast<int>(c.size()) >= MaxChain)
					return;
				c.push_back({static_cast<uint8_t>(m_patternSel), 1, false});
				setChain(c, m_processor.chainSlot() < 0);
				m_chainPage = (static_cast<int>(c.size()) - 1) / ChainShown;
				m_follow = false;
			};
			addHit(std::move(add));
		}
		if(pages > 1)
		{
			Hit page;
			page.r = ChainPagesBox;
			page.click = [this, pages] { m_chainPage = (m_chainPage + 1) % pages; m_follow = false; };
			addHit(std::move(page));
		}
		const std::array<std::function<void()>, 4> actions{
			[setChain] { setChain({}, false); },
			[this] { m_processor.requestChain(); },
			[this]
			{
				const auto name = "Pattern " + patternName(m_patternSel) + ".mid";
				m_chooser = std::make_unique<juce::FileChooser>("Export the pattern as MIDI",
					juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(name), "*.mid");
				const int index = m_patternSel;
				m_chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
					| juce::FileBrowserComponent::warnAboutOverwriting, [this, index](const juce::FileChooser& _c)
					{
						const auto file = _c.getResult();
						if(file == juce::File())
							return;
						const auto mid = file.withFileExtension("mid");
						toast(m_processor.exportPatternMidi(index, mid) ? "Exported " + mid.getFileName()
							: "Could not write " + mid.getFileName());
					});
			},
			[this]
			{
				if(auto* p = m_processor.parameter("pattern"))
					setNormalised(*p, p->convertTo0to1(static_cast<float>(m_patternSel + 1)));
			}};
		const auto boxes = patternWordBoxes();
		for(size_t i = 0; i < 4; ++i)
		{
			Hit b;
			b.r = boxes[i];
			b.click = actions[i];
			// MIDI EXPORT dragged: the pattern's MIDI file, written first into the instrument's temporary folder, dragged
			// to the host (spec 7); the drag starts once per press
			if(i == 2)
			{
				auto started = std::make_shared<bool>(false);
				b.press = [started] { *started = false; };
				b.drag = [this, started](float, float)
				{
					if(*started)
						return;
					*started = true;
					const auto file = m_processor.patternMidiForDrag(m_patternSel, "Pattern " + patternName(m_patternSel));
					if(file == juce::File())
					{
						toast("Could not write the pattern's MIDI file");
						return;
					}
					juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this);
				};
				b.cursor = juce::MouseCursor::DraggingHandCursor;
			}
			addHit(std::move(b));
		}

		watch({ScreenX, sy(40), ScreenW, ScreenY + ScreenH - sy(40)}, [this]
		{
			const auto& s = m_processor.sequencer();
			uint64_t h = mix(static_cast<uint64_t>(m_processor.currentPattern()), static_cast<uint64_t>(m_processor.chainSlot() + 1));
			h = mix(mix(h, static_cast<uint64_t>(m_processor.chainPass())), static_cast<uint64_t>(choiceOf("pattern")));
			for(int i = 0; i < s.chainLength(); ++i)
				h = mix(h, static_cast<uint64_t>(s.chainEntry(i).pattern | s.chainEntry(i).repeats << 8 | (s.chainEntry(i).fill ? 1 << 16 : 0)));
			for(int i = 0; i < SeqPatterns; ++i)
				h = mix(h, patternUsed(s.pattern(i)) ? 1 : 0);
			return mix(h, m_patternClipboard ? 1 : 0);
		});
	}

	void Editor::drawPatterns(Painter& _p)
	{
		const auto& seq = m_processor.sequencer();
		const int playing = m_processor.currentPattern();
		const auto* asked = m_processor.parameter("pattern");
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
			_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), pl ? look::ink : used ? juce::Colour(0xff1A1A1A)
				: juce::Colour(0xff0A0A0A), 4.0f / 3);
			if(next)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 4.0f / 3, 0.67f);
			else if(index == m_patternSel && !pl)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::mid, 4.0f / 3, 0.4f);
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
		const int slot = m_processor.chainSlot();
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
			_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), pl ? look::green : juce::Colour(0xff1A1A1A),
				4.0f / 3);
			_p.text(b.getX() + 10.0f / 3, sy(ChainY + 22), patternName(c.pattern), Px{14}, pl ? look::black : look::ink,
				600);
			_p.text(b.getRight() - 6.0f / 3, sy(ChainY + 22), pl ? juce::String(m_processor.chainPass() + 1) + "/"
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
					+ juce::String(m_processor.chainPass() + 1) + " of " + juce::String(seq.chainEntry(slot).repeats),
				Px{12}, look::mid, 500, Align::Right);
		const auto words = patternWordBoxes();
		for(int i = 0; i < 4; ++i)
		{
			const bool live = i == 3 || (i < 2 && seq.chainLength() > 0) || i == 2;
			_p.text(words[static_cast<size_t>(i)].getX() + 0.8f, sy(ChainY + 22), PatternWords[i], Px{14},
				i == 1 && slot >= 0 ? look::green : live ? (i == 3 ? look::ink : look::mid) : look::low, 600);
		}

		// What a drag carries, under the mouse, and where it falls in the chain
		if(m_patternDrag != -1000 && m_press.hit >= 0)
		{
			const auto at = m_press.last;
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

	// ---- Master: the mix and the master section ----

	namespace
	{
		// Master in the v17 grammar (ticket 12 of .scratch/lockstep-redesign, mockup concepts/v17-master.html, in its
		// pixels): a row per strip, 16 Tracks, 4 returns and Main, each its meter across; the compressor and the drive
		// side by side at the right, each opening the detail
		constexpr int Strips = 21;								// 16 Tracks, 4 returns, Main
		constexpr float MeterX = 170, MeterW = 330;				// the meters, 330 px from x 170
		constexpr float CompX = 690, DriveX = 1040, PanelTop = 46, PanelW = 342;
		constexpr float PanelBottom = 46 + 21 * 27 + 14;

		// Strip _k's row top in px: 27 apart, 6 more before the returns and before Main
		float stripY(const int _k)
		{
			return 46 + static_cast<float>(_k) * 27 + (_k >= 16 ? 6.0f : 0.0f) + (_k >= 20 ? 6.0f : 0.0f);
		}

		// The compressor's curve in a box: x the input from -60 to 0 dB, y its output; 0-127 drawn as -60 to 0 dB,
		// ratio 1 to 8.5, makeup 0 to 7 dB, mix the share compressed
		struct Transfer
		{
			float threshold, ratio, makeup, mix;
			float out(const float _d) const
			{
				const float c = _d < threshold ? _d : threshold + (_d - threshold) / ratio;
				return mix * (c + makeup) + (1 - mix) * _d;
			}
		};

		// A meter's fill for a peak: -60 to +6 dB over the whole, 0 dB at 91 %
		float meterOf(const float _peak)
		{
			if(_peak < 0.001f)
				return 0;
			return juce::jlimit(0.0f, 1.0f, (20 * std::log10(_peak) + 60) / 66);
		}

		juce::Colour zoneOf(const float _f)
		{
			return _f > 0.864f ? look::meterRed : _f > 0.727f ? look::meterYellow : look::meterGreen;
		}

		const juce::Colour ReturnColours[]{look::blue, look::green, look::ink, look::orange};
		const char* const ReturnNames[]{"Delay", "Reverb", "Chorus", "Phaser"};

		// A return meter's value: whole dB, -inf under -60 (t-ui-spec)
		juce::String returnDb(const float _peak)
		{
			if(_peak < 0.001f)
				return juce::String::fromUTF8("\xe2\x88\x92") + "inf";
			const int db = juce::roundToInt(20 * std::log10(_peak));
			return db < 0 ? juce::String::fromUTF8("\xe2\x88\x92") + juce::String(-db) : juce::String(db);
		}

		// A gain reduction as text: one decimal, a minus sign
		juce::String reductionText(const float _gr)
		{
			return _gr < -0.05f ? juce::String::fromUTF8("\xe2\x88\x92") + juce::String(-_gr, 1) : juce::String("0.0");
		}
	}

	float Editor::meterPeak(const int _k) const
	{
		return _k < 16 ? m_processor.trackPeak(_k) : _k < 20 ? m_processor.returnPeak(_k - 16)
			: m_processor.outputPeak(0);
	}

	void Editor::buildMaster()
	{
		// The compressor's threshold dragged sideways over a curve (t-ui-spec gmk), the parameter its value sets, in
		// one gesture; the whole curve takes the press, so the layout need not follow the line
		const auto thresholdDrag = [this](const juce::Rectangle<float> _curve)
		{
			Hit thr;
			thr.r = _curve;
			thr.cursor = juce::MouseCursor::LeftRightResizeCursor;
			thr.press = [this]
			{
				auto* p = m_processor.parameter("master_threshold");
				m_press.value = p->getValue();
				p->beginChangeGesture();
			};
			thr.drag = [this, w = _curve.getWidth()](const float _dx, float)
			{
				m_press.value = juce::jlimit(0.0f, 1.0f, m_press.value + _dx / w);
				auto* p = m_processor.parameter("master_threshold");
				p->setValueNotifyingHost(m_press.value);
				wakeMaster(*p);
			};
			thr.end = [this] { m_processor.parameter("master_threshold")->endChangeGesture(); };
			thr.click = thr.end;
			addHit(std::move(thr));
		};
		const auto words = [this](const char* _id, const juce::StringArray& _labels, const float _x,
			const float _baseline,
			const juce::Colour _accent)
		{
			Cell c = cellOf(m_processor.parameter(_id), "", _x, _baseline - Painter::capOf(Px{16}), 60, hue::k, "k");
			c.look = Look::Words;
			c.labels = _labels;
			c.accent = _accent;
			c.h = 8;
			addCell(c);
		};
		const auto thin = [this](const char* _id, const juce::String& _name, const float _x, const float _y,
			const float _w,
			const float _h, const int _px, const juce::Colour _accent, const Icon _icon)
		{
			Cell c = cellOf(m_processor.parameter(_id), _name, _x, _y, _w, hue::k,
				juce::String(_id) == "master_volume" ? "" : "k");
			c.look = Look::Thin;
			c.h = _h;
			c.px = _px;
			c.accent = _accent;
			c.icon = _icon;
			addCell(c);
		};
		const juce::StringArray onOff{"off", "on"}, models{"overdrive", "analog"};
		const char* comp[]{"master_threshold", "master_ratio", "master_attack", "master_release", "master_makeup",
			"master_mix", "master_filter"};
		const char* compNames[]{"threshold", "ratio", "attack", "release", "makeup", "mix", "sc filter"};

		if(m_masterDetail)
		{
			// The detail: its back link, the compressor's curve wide, its on and off, its eight values and the drive's
			// model
			Hit backLink;
			backLink.r = {sx(270), sy(16), Painter::textWidth(juce::String::fromUTF8("\xe2\x80\xb9 all strips"),
				Px{14}) + 2, 7};
			backLink.click = [this] { showMasterDetail(false); };
			addHit(std::move(backLink));
			thresholdDrag({sx(220), sy(60), 760.0f / 3, 270.0f / 3});
			words("master_on", onOff, sx(16), sy(130), look::sky);
			const Icon icons[]{Icon::Level, Icon::Reso, Icon::Attack, Icon::Release, Icon::Level, Icon::Level,
				Icon::HighPass,
				Icon::Drive};
			const float cw = (1398.0f - 32) / 4;
			for(int i = 0; i < 8; ++i)
			{
				const int c = i % 4, r = i / 4;
				thin(i < 7 ? comp[i] : "master_drive", i < 7 ? compNames[i] : "drive",
					sx(16 + static_cast<float>(c) * cw),
					sy(380 + static_cast<float>(r) * 130), 330.0f / 3, 110.0f / 3, 52, look::column(c), icons[i]);
			}
			words("master_drive_model", models, sx(16), sy(692 - 18), look::magenta);
			watch({sx(1060), sy(60), 60, 90}, [this]
			{
				return choiceOf("master_on") ? static_cast<uint64_t>(-m_processor.masterReduction() * 10) : 0;
			});
			watch({sx(200), sy(50), 800.0f / 3, 300.0f / 3}, [this]
			{
				return hashOf({m_processor.parameter("master_threshold"), m_processor.parameter("master_ratio"),
					m_processor.parameter("master_makeup"), m_processor.parameter("master_mix")});
			});
			return;
		}

		// The rows: a Track's number opens its Sound, its level's tick across its meter, M and S, its output
		juce::StringArray outs{"Main"};
		for(int i = 1; i < 16; ++i)
			outs.add("Out " + juce::String(i));
		for(int k = 0; k < Strips; ++k)
		{
			const float y = stripY(k);
			if(k < 16)
			{
				Hit name;
				name.r = {sx(16), sy(y + 4), 36, 6};
				name.click = [this, k] { showTrack(k); };
				addHit(std::move(name));
			}
			if(k < 16 || k == 20)
			{
				Cell level = cellOf(k < 16 ? trackParameter("level", k) : m_processor.parameter("master_volume"), "",
					sx(MeterX), sy(y + 3), MeterW / 3, hue::w, "");
				level.look = Look::Level;
				level.h = 20.0f / 3;
				addCell(level);
			}
			if(k < 16)
			{
				for(int ms = 0; ms < 2; ++ms)
				{
					Hit h;
					h.r = {sx(MeterX + MeterW + (ms ? 88.0f : 68.0f)), sy(y + 4), 6, 6};
					h.click = ms ? std::function<void()>([this, k]
					{
						const bool on = !m_processor.sequencer().solo(k);
						m_processor.editSequencer([k, on](Sequencer& _s) { _s.setSolo(k, on); });
					}) : std::function<void()>([this, k]
					{
						const bool on = !m_processor.sequencer().mute(k);
						m_processor.editSequencer([k, on](Sequencer& _s) { _s.setMute(k, on); });
					});
					addHit(std::move(h));
				}
			}
			if(k < 20)
			{
				const char* returns[]{"delay_output", "reverb_output", "chorus_output", "phaser_output"};
				Cell out = cellOf(k < 16 ? trackParameter("output", k) : m_processor.parameter(returns[k - 16]), "",
					sx(MeterX + MeterW + 112), sy(y + 18) - 4, 40.0f / 3, hue::w, "");
				out.look = Look::Small;
				out.labels = outs;
				out.h = 6;
				addCell(out);
			}
		}
		watch({sx(MeterX + MeterW + 60), sy(46), 50.0f / 3, 16 * 9}, [this]
		{
			uint64_t h = 0;
			for(int t = 0; t < 16; ++t)
				h = mix(h, (m_processor.sequencer().mute(t) ? 1u : 0u) | (m_processor.sequencer().solo(t) ? 2u : 0u));
			return h;
		});

		// The two panels: a press on a panel's title opens the detail; the compressor's on and off, its curve dragged
		// for
		// the threshold, its seven values; the drive's model and amount
		for(const float px : {CompX, DriveX})
		{
			Hit open;
			open.r = {sx(px), sy(PanelTop), PanelW / 3 - 20, 13};
			open.click = [this] { showMasterDetail(true); };
			addHit(std::move(open));
		}
		const float onW = Painter::textWidth("off", Px{16}, 600) + WordGap + Painter::textWidth("on", Px{16}, 600);
		words("master_on", onOff, sx(CompX + PanelW - 14) - onW, sy(PanelTop + 28), look::sky);
		thresholdDrag({sx(CompX + 20), sy(PanelTop + 50), 80, 80});
		for(int i = 0; i < 7; ++i)
			thin(comp[i], compNames[i], sx(CompX + 20 + static_cast<float>(i % 3) * 112),
				sy(PanelTop + 360 + static_cast<float>(i / 3) * 70) - 4, 108.0f / 3, 46.0f / 3, 24, look::ink,
					Icon::None);
		words("master_drive_model", models, sx(DriveX + 20), sy(PanelTop + 356), look::magenta);
		thin("master_drive", "amount", sx(DriveX + 20), sy(PanelTop + 430) - 4, 108.0f / 3, 46.0f / 3, 24, look::ink,
			Icon::None);

		// The meters at the frame's rate, each holding its peak a second before it falls 20 dB a second
		watch({sx(8), sy(46), (MeterX + MeterW + 70) / 3, (PanelBottom - 46) / 3}, [this]
		{
			const auto now = juce::Time::getMillisecondCounter();
			uint64_t h = 0;
			for(int k = 0; k < Strips; ++k)
			{
				const float f = meterOf(meterPeak(k));
				// The peak and its time stay as they were caught: the line shown falls from them, not from itself
				auto& hold = m_meterHold[static_cast<size_t>(k)];
				const float fall = now - hold.at > 1000 ? static_cast<float>(now - hold.at - 1000) / 1000 * 20 / 66 : 0;
				hold.shown = std::max(f, hold.level - fall);
				if(f >= hold.shown)
					hold = {f, now, f};
				h = mix(h, static_cast<uint64_t>(f * 400));
				h = mix(h, static_cast<uint64_t>(hold.shown * 400));
			}
			for(int t = 0; t < 16; ++t)
				h = mixFloat(h, trackParameter("level", t)->getValue());
			return mixFloat(h, valueOf("master_volume"));
		});
		watch({sx(CompX + 280), sy(PanelTop + 40), 15, 100}, [this]
		{
			return choiceOf("master_on") ? static_cast<uint64_t>(-m_processor.masterReduction() * 10) : 0;
		});
		watch({sx(CompX), sy(PanelBottom - 40), PanelW / 3, 14}, [this]
		{
			return choiceOf("master_on") ? static_cast<uint64_t>(-m_processor.masterReduction() * 10) : 0;
		});
		watch({sx(CompX + 10), sy(PanelTop + 40), 90, 90}, [this]
		{
			return hashOf({m_processor.parameter("master_threshold"), m_processor.parameter("master_ratio"),
				m_processor.parameter("master_makeup"), m_processor.parameter("master_mix")});
		});
		watch({sx(DriveX), sy(PanelTop), PanelW / 3, 100}, [this]
		{
			return hashOf({m_processor.parameter("master_drive")});
		});
	}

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

	void Editor::drawMaster(Painter& _p)
	{
		drawTop(_p, "Master");
		const float mk = valueOf("master_makeup") * 7, mx = valueOf("master_mix");
		const Transfer tf{valueOf("master_threshold") * 60 - 60, 1 + valueOf("master_ratio") * 7.5f, mk, mx};
		const float gr = choiceOf("master_on") ? m_processor.masterReduction() : 0;
		// The transfer curve in a box: the diagonal grey, the curve white up to the threshold, its slope over it in
		// _slope, the threshold's point
		const auto curve = [&](const juce::Rectangle<float> _box, const juce::Colour _slope, const float _line)
		{
			const auto X = [&](const float _d) { return _box.getX() + (_d + 60) / 60 * _box.getWidth(); };
			const auto Y = [&](const float _d) { return _box.getBottom() - (_d + 60) / 60 * _box.getHeight(); };
			_p.line(X(-60), Y(-60), X(0), Y(0), look::low, 0.33f);
			_p.g.saveState();
			_p.g.reduceClipRegion(_box.expanded(1).getSmallestIntegerContainer());
			std::vector<juce::Point<float>> under, over;
			for(float d = -60; d <= 0; d += 0.5f)
				(d <= tf.threshold ? under : over).push_back({X(d), Y(tf.out(d))});
			if(!over.empty() && !under.empty())
				over.insert(over.begin(), under.back());
			_p.poly(under, look::ink, _line * 0.85f);
			_p.poly(over, _slope, _line);
			_p.g.restoreState();
			_p.dot(X(tf.threshold), juce::jlimit(_box.getY(), _box.getBottom(), Y(tf.out(tf.threshold))), 2,
				look::black,
				look::blue, 0.83f);
		};
		// The drive's curve: tanh bent by the amount
		const auto driveCurve = [&](const juce::Rectangle<float> _box)
		{
			const float k = 1 + valueOf("master_drive") * 9;
			_p.line(_box.getX(), _box.getBottom(), _box.getRight(), _box.getY(), look::low, 0.33f);
			std::vector<juce::Point<float>> p;
			for(int i = 0; i <= 60; ++i)
			{
				const float t = static_cast<float>(i) / 60;
				const float v = std::tanh((t - 0.5f) * k) / std::tanh(0.5f * k);
				p.push_back({_box.getX() + t * _box.getWidth(), _box.getCentreY() - v * _box.getHeight() / 2});
			}
			_p.poly(p, look::magenta, 0.8f);
		};

		if(m_masterDetail)
		{
			_p.text(sx(100), sy(31), "compressor and drive", Px{16}, look::ink, 600);
			_p.text(sx(270), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all strips"), Px{14}, look::mid);
			_p.text(sx(16), sy(100), "Compressor", Px{28}, look::ink, 600);
			curve({sx(220), sy(60), 760.0f / 3, 270.0f / 3}, look::green, 0.8f);
			// Gain reduction: a bar down from 0 to -24 dB, its value large beside it
			_p.frame(sx(1060), sy(60), 40.0f / 3, 90, look::hair, 0, 0.33f);
			const float down = 90 * juce::jlimit(0.0f, 1.0f, -gr / 24);
			if(down > 0)
				_p.rect(sx(1060), sy(60), 40.0f / 3, down, look::orange);
			_p.value(sx(1120), sy(140), reductionText(gr), "dB", Px{44}, look::ink, Px{16});
			_p.text(sx(1120), sy(170), "gain reduction", Px{12}, look::mid);
			return;
		}

		_p.text(sx(100), sy(31), "16 Tracks, 4 returns, Main", Px{14}, look::mid);
		const auto& seq = m_processor.sequencer();
		for(int k = 0; k < Strips; ++k)
		{
			const float y = stripY(k);
			// A Track's number in its box, the Track shown framed; a return's or Main's colour
			if(k < 16)
			{
				const float w = _p.box(sx(16), sy(y + 13), juce::String(k + 1), look::ink);
				if(k == m_track)
					_p.frame(sx(16) - 0.8f, sy(y + 4) - 0.8f, w + 1.6f, look::BoxH + 1.6f, look::ink, 0, 0.5f);
			}
			else
				_p.rect(sx(16), sy(y + 6), 10.0f / 3, 14.0f / 3, k < 20 ? ReturnColours[k - 16] : look::ink, 1);
			const auto* machine = k < 16 ? dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine",
				k)) : nullptr;
			// In sentence case, as the redesign writes every word: the machine's name as the host gives it, upper case
			juce::String name = k < 16 ? (machine ? machine->getCurrentChoiceName().toLowerCase() : juce::String())
				: k < 20 ? juce::String(ReturnNames[k - 16]) : juce::String("Main");
			if(k < 16 && name.isNotEmpty())
				name = name.substring(0, 1).toUpperCase() + name.substring(1);
			_p.text(sx(52), sy(y + 18), name, Px{14}, look::mid);
			// The meter across: green to -12 dB, yellow to -3, red above, its peak held as a line
			const float mx0 = sx(MeterX), mw = MeterW / 3, my = sy(y + 9), mh = 8.0f / 3;
			const float f = meterOf(meterPeak(k)), hold = m_meterHold[static_cast<size_t>(k)].shown;
			_p.rect(mx0, my, mw, mh, look::meterBack);
			float from = 0;
			for(const float to : {0.727f, 0.864f, 1.0f})
			{
				const float end = std::min(f, to);
				if(end > from)
					_p.rect(mx0 + mw * from, my, mw * (end - from), mh, zoneOf((from + end) / 2));
				from = to;
			}
			if(hold > 0)
				_p.rect(std::min(mx0 + mw * hold, mx0 + mw - 0.67f), my, 0.67f, mh, zoneOf(hold));
			// The value: a Track's level, a return's dB, Main's volume
			const juce::String value = k < 16 ? juce::String(juce::roundToInt(trackParameter("level",
				k)->getValue() * 127))
				: k < 20 ? returnDb(m_processor.returnPeak(k - 16)) : juce::String(choiceOf("master_volume"));
			_p.thin(sx(MeterX + MeterW + 16), sy(y + 19), value, Px{18}, look::ink);
			if(k < 16)
			{
				_p.text(sx(MeterX + MeterW + 70), sy(y + 18), "M", Px{14}, seq.mute(k) ? look::red : look::low,
					seq.mute(k) ? 600 : 500);
				_p.text(sx(MeterX + MeterW + 90), sy(y + 18), "S", Px{14}, seq.solo(k) ? look::orange : look::low,
					seq.solo(k) ? 600 : 500);
			}
			if(k == 20)
				_p.text(sx(MeterX + MeterW + 112) + 20.0f / 3, sy(y + 18), "1/2", Px{12}, look::mid, 500,
					Align::Centre);
		}

		// The compressor's panel: its colour, its name, its curve, its gain reduction's bar and value
		const auto panel = [&](const float _x, const float _w, const juce::Colour _colour, const juce::String& _name)
		{
			_p.rect(sx(_x), sy(PanelTop), _w / 3, (PanelBottom - PanelTop) / 3, juce::Colour(0xff0F0F10), 8.0f / 3);
			_p.rect(sx(_x + 12), sy(PanelTop + 12), 10.0f / 3, 20.0f / 3, _colour, 1);
			_p.text(sx(_x + 32), sy(PanelTop + 28), _name, Px{16}, look::ink);
		};
		panel(CompX, PanelW, look::sky, "compressor");
		curve({sx(CompX + 20), sy(PanelTop + 50), 80, 80}, look::blue, 0.8f);
		const float gx = sx(CompX + 290), gy = sy(PanelTop + 50), gw = 18.0f / 3;
		_p.frame(gx, gy, gw, 80, look::hair, 0, 0.33f);
		const float down = 80 * juce::jlimit(0.0f, 1.0f, -gr / 24);
		if(down > 0)
			_p.rect(gx, gy, gw, down, look::orange);
		_p.text(gx + gw / 2, sy(PanelTop + 310), "GR", Px{12}, look::mid, 500, Align::Centre);
		_p.text(sx(CompX + 20), sy(PanelBottom - 16), "gain reduction", Px{12}, look::mid);
		_p.value(sx(CompX + 120), sy(PanelBottom - 14), reductionText(gr), "dB", Px{20}, look::orange);

		// The drive's panel: its curve, whether it bends, its model's title
		panel(DriveX, PanelW - 4, look::magenta, "drive");
		const bool driving = valueOf("master_drive") > 0;
		_p.text(sx(DriveX + PanelW - 18), sy(PanelTop + 28), driving ? "on" : "off", Px{14}, driving ? look::ink
			: look::mid,
			driving ? 600 : 500, Align::Right);
		driveCurve({sx(DriveX + 20), sy(PanelTop + 60), 318.0f / 3, 220.0f / 3});
		_p.text(sx(DriveX + 20), sy(PanelTop + 330), "model", Px{12}, look::mid);
	}

	// ---- FX: the four send effects, as rows or one's detail (ticket 05, v17-fx.html) ----

	namespace
	{
		// FX in the v17 grammar (mockup concepts/v17-fx.html, in its pixels). The rows: an effect a row in its return's
		// colour, "name · type", its large value, its drawing, its first seven values. An effect's detail: the four as
		// thumbnails, the one shown framed; its name, its types in words; its drawing across; its values eight a page;
		// its output in words at the foot, its pages as dots
		const char* const FxNames[]{"delay", "reverb", "chorus", "phaser"};
		const char* const FxTypeIds[]{"delay_source", "reverb_source", "chorus_type", "phaser_mode"};
		const char* const FxOutputIds[]{"delay_output", "reverb_output", "chorus_output", "phaser_output"};
		const juce::StringArray FxTypes[]{{"dub echo", "stereo dly"}, {"gated verb", "lush verb", "dense verb"},
			{"classic", "vibrato", "slow sweep", "bucket brigade", "multi voice", "wide"},
			{"phaser", "flanger", "90s rack"}};
		constexpr float FxRowH = 156, FxRowY0 = 46;
		juce::Rectangle<float> fxRowBox(const int _effect)
		{
			return {sx(8), sy(FxRowY0 + static_cast<float>(_effect) * FxRowH), (1398.0f - 16) / 3, (FxRowH - 6) / 3};
		}
		juce::Rectangle<float> fxRowDrawing(const int _effect)
		{
			return {sx(180), sy(FxRowY0 + static_cast<float>(_effect) * FxRowH + 14), 240.0f / 3, (FxRowH - 28) / 3};
		}
		juce::Rectangle<float> fxRowValue(const int _effect, const int _i)
		{
			return {sx(452 + static_cast<float>(_i) * 132), sy(FxRowY0 + static_cast<float>(_effect) * FxRowH + 16),
				128.0f / 3, 60.0f / 3};
		}
		juce::Rectangle<float> fxThumb(const int _effect)
		{
			return {sx(292 + static_cast<float>(_effect) * 240), sy(44), 96.0f / 3, 88.0f / 3};
		}
		const juce::Rectangle<float> FxBack{sx(70), sy(17), 30, 7};
		const float FxTypeBase = sy(222);
		const juce::Rectangle<float> FxDrawing{sx(420), sy(160), 962.0f / 3, 180.0f / 3};
		juce::Rectangle<float> fxGridBox(const int _i)
		{
			const float cw = 1366.0f / 4;
			return {sx(16 + static_cast<float>(_i % 4) * cw), sy(380 + static_cast<float>(_i / 4) * 130), (cw - 20) / 3,
				120.0f / 3};
		}
		juce::StringArray lowerAll(juce::StringArray _words)
		{
			for(auto& w : _words)
				w = w.toLowerCase();
			return _words;
		}
	}

	juce::Rectangle<int> Editor::fxRowArea(const int _effect) const
	{
		return m_fxDetail ? juce::Rectangle<int>() : toPx(fxRowBox(juce::jlimit(0, 3, _effect)));
	}

	juce::Rectangle<int> Editor::fxThumbArea(const int _effect) const
	{
		return m_fxDetail ? toPx(fxThumb(juce::jlimit(0, 3, _effect))) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::fxPageArea(const int _page) const
	{
		const int pages = m_fxDetail ? fxPages(m_fx) : 0;
		return _page >= 0 && _page < pages ? toPx(pageDot(_page, pages)) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::fxBackArea() const
	{
		return m_fxDetail ? toPx(FxBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::fxTypeArea(const int _i) const
	{
		const auto& types = FxTypes[m_fx];
		if(!m_fxDetail || _i < 0 || _i >= types.size())
			return {};
		return toPx(Painter::wordBoxes(sx(16), FxTypeBase, types, Px{16}, WordGap)[static_cast<size_t>(_i)]);
	}

	int Editor::fxPages(const int _effect) const
	{
		int shown = 0;
		for(const auto& i : fxItems(_effect))
			shown += i.visible ? 1 : 0;
		return std::max(1, (shown + 7) / 8);
	}

	std::vector<Editor::SoundItem> Editor::fxItems(const int _effect) const
	{
		std::vector<SoundItem> items;
		const auto add = [&](const char* _id, const juce::String& _name, const Icon _icon, const bool _visible)
			-> SoundItem&
		{
			SoundItem i;
			i.parameter = m_processor.parameter(_id);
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
			const bool echo = choiceOf("delay_source") == 0, synced = choiceOf("delay_sync") != 0;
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
			const int source = choiceOf("reverb_source");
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
			const int type = choiceOf("chorus_type");
			const bool wide = type == 5, synced = choiceOf("chorus_sync") != 0;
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
			const bool rack = choiceOf("phaser_mode") == 2, synced = choiceOf("phaser_sync") != 0;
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

	size_t Editor::fxBig(const int _effect, const std::vector<SoundItem>& _items)
	{
		// The delay's time, the reverb's decay, the chorus's depth, the phaser's frequency: the first shown so named
		const juce::String name = _effect == 1 ? "decay" : _effect == 3 ? "freq" : "";
		size_t first = _items.size();
		for(size_t i = 0; i < _items.size(); ++i)
		{
			if(!_items[i].visible)
				continue;
			if(name.isEmpty() || _items[i].name == name)
				return i;
			first = std::min(first, i);
		}
		return first;
	}

	void Editor::buildFx()
	{
		// What an effect's drawing and its row's name depend on: its values and its type
		const auto watchEffect = [this](const int _effect, const juce::Rectangle<float> _r)
		{
			std::vector<const juce::RangedAudioParameter*> values{m_processor.parameter(FxTypeIds[_effect])};
			for(const auto& i : fxItems(_effect))
				values.push_back(i.parameter);
			watch(_r, [values]
			{
				uint64_t h = 0;
				for(const auto* p : values)
					h = mixFloat(h, p->getValue());
				return h;
			});
		};
		if(!m_fxDetail)
		{
			// The rows: a click on a row opens its effect; its large value, its first seven
			for(int e = 0; e < 4; ++e)
			{
				Hit open;
				open.r = fxRowBox(e);
				open.click = [this, e] { showFx(e); };
				addHit(std::move(open));
				const auto items = fxItems(e);
				const float y = FxRowY0 + static_cast<float>(e) * FxRowH;
				// Every effect shows a value whatever its type
				auto big = items[std::min(fxBig(e, items), items.size() - 1)];
				big.name = {};
				big.icon = Icon::None;
				addSoundCell(big, Look::Thin, {sx(40), sy(y + 130) - 4 - 44 * 1.25f / 3, 130.0f / 3,
					4 + 44 * 1.25f / 3}, look::ink, 44);
				int shown = 0;
				for(const auto& i : items)
					if(i.visible && shown < 7)
						addSoundCell(i, Look::Row, fxRowValue(e, shown++), ReturnColours[e]);
				watchEffect(e, fxRowBox(e));
			}
			return;
		}

		// An effect's detail: the four thumbnails, the way back, its types, its values eight a page, its output, its
		// pages
		const int e = m_fx;
		for(int i = 0; i < 4; ++i)
		{
			Hit go;
			go.r = fxThumb(i);
			go.click = [this, i] { showFx(i); };
			addHit(std::move(go));
			watchEffect(i, fxThumb(i));
		}
		{
			Hit back;
			back.r = FxBack;
			back.click = [this] { showFx(-1); };
			addHit(std::move(back));
		}
		const auto words = [&](const char* _id, const juce::StringArray& _labels, const float _baseline)
		{
			SoundItem item;
			item.parameter = m_processor.parameter(_id);
			item.section = "fx";
			item.labels = _labels;
			const auto boxes = Painter::wordBoxes(sx(16), _baseline, _labels, Px{16}, WordGap);
			addSoundCell(item, Look::Words, {sx(16), _baseline - Painter::capOf(Px{16}),
				boxes.back().getRight() - sx(16), 8}, ReturnColours[e]);
		};
		words(FxTypeIds[e], FxTypes[e], FxTypeBase);
		words(FxOutputIds[e], lowerAll(outputs()), sy(FootBase));
		const auto items = fxItems(e);
		const int pages = fxPages(e);
		m_fxPage = juce::jlimit(0, pages - 1, m_fxPage);
		int slot = 0;
		for(const auto& item : items)
		{
			// A value on another page, or hidden: its cell kept off the screen (a parameter still has its one control)
			const bool here = item.visible && slot / 8 == m_fxPage;
			auto cell = item;
			cell.visible = here;
			addSoundCell(cell, Look::Thin, fxGridBox(slot % 8), look::column(slot % 4), 52);
			slot += item.visible ? 1 : 0;
		}
		for(int p = 0; p < pages; ++p)
		{
			Hit dot;
			dot.r = pageDot(p, pages).expanded(1);
			dot.click = [this, e, p] { showFx(e, p); };
			addHit(std::move(dot));
		}
		watchEffect(e, FxDrawing);
	}

	void Editor::drawFxEffect(Painter& _p, const int _effect, const juce::Rectangle<float> _r, const int _style)
	{
		const auto col = ReturnColours[_effect];
		const float x = _r.getX(), w = _r.getWidth(), h = _r.getHeight(), bottom = _r.getBottom();
		const float width = _style == 0 ? 0.67f : _style == 1 ? 0.6f : 0.8f;
		// A curve, filled under it at 16 % in a row
		const auto curve = [&](const std::vector<juce::Point<float>>& _pts)
		{
			if(_style == 0)
			{
				juce::Path fill;
				fill.startNewSubPath(_pts.front().x, bottom);
				for(const auto& pt : _pts)
					fill.lineTo(pt);
				fill.lineTo(_pts.back().x, bottom);
				fill.closeSubPath();
				_p.g.setColour(col.withAlpha(0.16f));
				_p.g.fillPath(fill);
			}
			_p.poly(_pts, col, width);
		};
		const auto points = [&](const int _n, const std::function<float(float)>& _y)
		{
			std::vector<juce::Point<float>> pts;
			for(int k = 0; k <= _n; ++k)
			{
				const float u = static_cast<float>(k) / static_cast<float>(_n);
				pts.push_back({x + u * w, _y(u)});
			}
			return pts;
		};
		switch(_effect)
		{
		case 0:
		{
			// The echoes: a line at each repeat, as far apart as the time (RATE's period while it plays), each lower by
			// the feedback
			const bool echo = choiceOf("delay_source") == 0, synced = choiceOf("delay_sync") != 0;
			const auto* freeRate = m_processor.parameter("delay_free");
			const float hz = freeRate->convertFrom0to1(freeRate->getValue());
			const float time = !synced && hz > 0 ? juce::jlimit(0.0f, 1.0f, std::log2(1 / hz + 1) / 4)
				: valueOf(synced ? "delay_note" : echo ? "echo_time" : "delay_time");
			const float fb = std::min(valueOf(echo ? "echo_fb" : "delay_fdbk") * 1.6f, 0.95f);
			const float step = juce::jlimit(0.06f, 0.3f, 0.06f + time * 0.24f);
			for(int k = 0; k < 40; ++k)
			{
				const float xx = x + static_cast<float>(k) * step * w;
				if(xx > _r.getRight())
					break;
				const float hh = h * 0.9f * std::pow(fb, static_cast<float>(k));
				_p.rect(xx, bottom - hh, width, hh, col);
			}
			break;
		}
		case 1:
		{
			// The tail: the pre-delay flat, then the decay
			const int source = choiceOf("reverb_source");
			const char* const decay = source == 0 ? "gate_dec" : source == 1 ? "reverb_dec" : "reverb_dt2_dec";
			const char* const preDelay = source == 0 ? "gate_pred" : source == 1 ? "reverb_pre" : "reverb_dt2_pre";
			const float dc = 2 + (1 - valueOf(decay)) * 9, pre = valueOf(preDelay) * 0.2f;
			curve(points(300, [&](const float _u)
			{
				return _u < pre ? bottom : bottom - h * 0.9f * std::exp(-(_u - pre) * dc) * std::min(1.0f,
					(_u - pre) / 0.02f);
			}));
			break;
		}
		case 2:
		{
			// The sweep: as deep as DEPTH, as many cycles as the rate shown (Wide's own two)
			const bool wide = choiceOf("chorus_type") == 5;
			const char* const rate = wide ? "chorus_dt2_speed" : choiceOf("chorus_sync") != 0 ? "chorus_speed"
				: "chorus_rate";
			const float depth = valueOf(wide ? "chorus_dt2_depth" : "chorus_depth") * 0.9f + 0.1f;
			const float cycles = 1 + valueOf(rate) * 8;
			curve(points(400, [&](const float _u)
			{
				return _r.getCentreY() - std::sin(_u * 6.283f * cycles) * h * 0.45f * depth;
			}));
			break;
		}
		default:
		{
			// The notches: one per two stages, as deep as DEPTH
			const float dep = valueOf("phaser_depth");
			const float pw = 1.2f + valueOf(choiceOf("phaser_sync") != 0 ? "phaser_speed" : "phaser_rate");
			const float notches = static_cast<float>(choiceOf("phaser_stages"));
			curve(points(500, [&](const float _u)
			{
				const float c = std::abs(std::cos(std::pow(_u, pw) * juce::MathConstants<float>::pi
					* std::max(1.0f, notches / 2)));
				return bottom - 1 - (1 - dep * (1 - std::pow(c, 0.6f))) * (h - 2);
			}));
			break;
		}
		}
	}

	void Editor::drawFx(Painter& _p)
	{
		drawTop(_p, "FX");
		const auto typeOf = [this](const int _e) { return FxTypes[_e][choiceOf(FxTypeIds[_e])]; };
		if(!m_fxDetail)
		{
			_p.text(sx(60), sy(31), "the four send effects", Px{14}, look::mid);
			for(int e = 0; e < 4; ++e)
			{
				const float y = FxRowY0 + static_cast<float>(e) * FxRowH;
				const bool sel = e == m_fx;
				if(sel)
					_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, (FxRowH - 6) / 3, juce::Colour(0xff0F0F10), 8.0f / 3);
				_p.rect(sx(16), sy(y + 8), 10.0f / 3, (FxRowH - 22) / 3, ReturnColours[e].withAlpha(sel ? 1.0f : 0.7f),
					1);
				_p.text(sx(40), sy(y + 28), juce::String(FxNames[e]) + juce::String::fromUTF8("  \xc2\xb7  ")
					+ typeOf(e), Px{16}, sel ? look::ink : look::mid);
				drawFxEffect(_p, e, fxRowDrawing(e), 0);
			}
			return;
		}
		const int e = m_fx;
		_p.text(FxBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all effects"), Px{14}, look::mid);
		// The four as thumbnails, the one shown framed, each its name under it in its colour
		for(int i = 0; i < 4; ++i)
		{
			const auto b = fxThumb(i);
			if(i == e)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 2, 0.5f);
			drawFxEffect(_p, i, {b.getX() + 8.0f / 3, sy(52), 80.0f / 3, 40.0f / 3}, 1);
			_p.text(b.getCentreX(), sy(122), FxNames[i], Px{14}, i == e ? look::ink : ReturnColours[i], 500,
				Align::Centre);
		}
		_p.text(sx(16), sy(190), sentence(FxNames[e]), Px{28}, look::ink, 600);
		drawFxEffect(_p, e, FxDrawing, 2);
		_p.line(sx(420), sy(341), sx(1382), sy(341), look::hair, 0.5f);
		const int pages = fxPages(e);
		for(int p = 0; p < pages; ++p)
		{
			const auto d = pageDot(p, pages);
			_p.dot(d.getCentreX(), d.getCentreY(), 1.3f, p == m_fxPage ? look::mid : look::black, look::mid, 0.4f);
		}
	}

	// ---- Kits and Browse ----

	// Kits in the v17 grammar (ticket 06 of .scratch/lockstep-redesign, mockup concepts/v17-kits.html, in its pixels).
	// The rows: the Bank's 64 Slots sixteen a page, each its number, its name, PLAYING and EDITED for the Kit played,
	// its sixteen machines drawn small. A Slot's detail: its name large, its sixteen Tracks on four rows of four, and
	// at the right in words what can be done: the Kit's LOAD, SAVE, RENAME; the pattern playing's LOAD KIT, KEEP KIT,
	// its IMPORT and EXPORT; the Kit's file; the Track shown's sound; DELETE. What loses something asks a second click
	namespace
	{
		constexpr int KitRows = 16, KitPages = Processor::KitSlots / KitRows;
		constexpr float KitRowH = 37, KitRowY0 = 46, KitSideX = 1190;

		juce::Rectangle<float> kitRowBox(const int _row)
		{
			return {sx(8), sy(KitRowY0 + static_cast<float>(_row) * KitRowH), (1398.0f - 16) / 3, (KitRowH - 4) / 3};
		}
		const juce::Rectangle<float> KitBack{sx(160), sy(17), 22, 7};
		const juce::Rectangle<float> KitName{sx(16), sy(56), 160, 22};
		juce::Rectangle<float> kitTrackBox(const int _track)
		{
			return {sx(16 + static_cast<float>(_track % 4) * 290), sy(176 + static_cast<float>(_track / 4) * 92),
				240.0f / 3, 76.0f / 3};
		}

		juce::String slotNumber(const int _slot)
		{
			return juce::String(_slot + 1).paddedLeft('0', 2);
		}

		// A machine drawn by its type, small: a kick's falling sine, a snare's noise over a tone, a hat's short noise,
		// a clap's bursts, a tom's sine, a cymbal's long noise, a perc's ping, a synth's wave; nothing for none
		void drawMachine(const Painter& _p, const names::Type _type, const juce::Rectangle<float> _r,
			const juce::Colour _colour, const float _width)
		{
			const float x = _r.getX(), w = _r.getWidth(), c = _r.getCentreY(), a = _r.getHeight() / 2;
			const int n = std::max(24, juce::roundToInt(w * 4));
			const auto noise = [](const int _k)
			{
				const float s = std::sin(static_cast<float>(_k) * 12.9898f) * 43758.5453f;
				return (s - std::floor(s)) * 2 - 1;
			};
			const float tau = juce::MathConstants<float>::twoPi;
			std::vector<juce::Point<float>> pts;
			for(int k = 0; k <= n; ++k)
			{
				const float u = static_cast<float>(k) / static_cast<float>(n);
				float y = 0;
				switch(_type)
				{
				case names::Type::Kick: y = std::sin(tau * (6 * u - 4 * u * u)) * std::exp(-3 * u); break;
				case names::Type::Snare: y = (0.4f * std::sin(tau * 8 * u) + 0.6f * noise(k)) * std::exp(-5 * u); break;
				case names::Type::Hat: y = noise(k) * std::exp(-12 * u); break;
				case names::Type::Clap:
					y = noise(k) * (u < 0.3f ? std::exp(-30 * std::fmod(u, 0.1f)) : std::exp(-6 * (u - 0.3f)));
					break;
				case names::Type::Tom: y = std::sin(tau * 5 * u) * std::exp(-3 * u); break;
				case names::Type::Cymbal: y = noise(k) * std::exp(-1.5f * u); break;
				case names::Type::Perc: y = std::sin(tau * 10 * u) * std::exp(-8 * u); break;
				case names::Type::Synth:
				{
					const float p = std::fmod(u * 3, 1.0f);
					y = p < 0.5f ? p * 4 - 1 : 3 - p * 4;
					break;
				}
				case names::Type::Other: break;
				}
				pts.push_back({x + u * w, c - y * a * 0.9f});
			}
			_p.poly(pts, _colour, _width);
		}
	}

	juce::Rectangle<int> Editor::kitSlotArea(const int _slot) const
	{
		if(m_kitDetail || _slot / KitRows != m_kitPage || _slot < 0)
			return {};
		return toPx(kitRowBox(_slot % KitRows));
	}

	juce::Rectangle<int> Editor::kitActionArea(const int _action) const
	{
		if(m_kitDetail)
			for(const auto& w : kitWords())
				if(w.action == _action)
					return toPx(w.box);
		return {};
	}

	juce::Rectangle<int> Editor::kitBackArea() const
	{
		return m_kitDetail ? toPx(KitBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::kitPageArea(const int _page) const
	{
		return !m_kitDetail && _page >= 0 && _page < KitPages ? toPx(pageDot(_page, KitPages).expanded(1))
			: juce::Rectangle<int>();
	}

	void Editor::showKits(const int _slot)
	{
		m_kitDetail = _slot >= 0;
		if(m_kitDetail)
		{
			m_kitSel = juce::jlimit(0, Processor::KitSlots - 1, _slot);
			m_kitPage = m_kitSel / KitRows;
		}
		m_kitArmed = -1;
		layout();
		repaint();
	}

	void Editor::showKitPage(const int _page)
	{
		m_kitDetail = false;
		m_kitPage = juce::jlimit(0, KitPages - 1, _page);
		m_kitArmed = -1;
		layout();
		repaint();
	}

	std::vector<Editor::KitWord> Editor::kitWords() const
	{
		// An empty Slot: SAVE HERE and IMPORT, the pattern's and the Track's
		const bool empty = m_processor.kitSlot(m_kitSel).empty();
		std::vector<KitWord> words;
		const auto line = [&](const float _baseline, const std::vector<std::pair<int, juce::String>>& _words)
		{
			juce::StringArray labels;
			std::vector<int> actions;
			for(const auto& [a, label] : _words)
			{
				if(empty && (a == KitLoad || a == KitRename || a == KitDelete || a == KitExport || a == KitPatternLoad))
					continue;
				actions.push_back(a);
				labels.add(label);
			}
			const auto boxes = Painter::wordBoxes(sx(KitSideX), sy(_baseline), labels, Px{16}, WordGap);
			for(size_t i = 0; i < boxes.size(); ++i)
				words.push_back({actions[i], labels[static_cast<int>(i)], boxes[i], sy(_baseline)});
		};
		line(222, {{KitLoad, "load"}, {KitSave, empty ? "save here" : "save"}, {KitRename, "rename"}});
		line(302, {{KitPatternLoad, "load kit"}, {KitPatternKeep, "keep kit"}});
		line(328, {{KitPatternImport, "import"}, {KitPatternExport, "export"}});
		line(408, {{KitImport, "import"}, {KitExport, "export"}});
		line(488, {{KitSoundSave, "save"}, {KitSoundLoad, "load"}});
		line(560, {{KitDelete, "delete"}});
		return words;
	}

	void Editor::buildKits()
	{
		// Another instance's write, the sound changed, a Slot chosen, a word armed: the page again
		watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			uint64_t h = mix(0, static_cast<uint64_t>(m_processor.currentKit() + 1));
			h = mix(h, m_processor.kitDiffers() ? 1 : 0);
			h = mix(mix(h, static_cast<uint64_t>(m_kitSel)), static_cast<uint64_t>(m_kitArmed + 1));
			const int pattern = m_processor.currentPattern();
			h = mix(mix(h, static_cast<uint64_t>(pattern)), static_cast<uint64_t>(m_processor.patternKit(pattern) + 1));
			h = mix(mix(h, static_cast<uint64_t>(m_track)), m_processor.trackSounds().generation());
			for(int i = 0; i < Processor::KitSlots; ++i)
			{
				const auto& s = m_processor.kitSlot(i);
				h = mix(mix(h, static_cast<uint64_t>(s.size)), static_cast<uint64_t>(s.written.toMilliseconds()));
			}
			return h;
		});
		if(!m_kitDetail)
		{
			// The rows: a click opens the Slot, empty or not; the pages as dots
			for(int r = 0; r < KitRows; ++r)
			{
				Hit row;
				row.r = kitRowBox(r);
				row.click = [this, slot = m_kitPage * KitRows + r] { showKits(slot); };
				addHit(std::move(row));
			}
			for(int p = 0; p < KitPages; ++p)
			{
				Hit dot;
				dot.r = pageDot(p, KitPages).expanded(1);
				dot.click = [this, p] { showKitPage(p); };
				addHit(std::move(dot));
			}
			return;
		}
		{
			Hit back;
			back.r = KitBack;
			back.click = [this] { showKitPage(m_kitPage); };
			addHit(std::move(back));
		}
		// A word that loses something asks again: LOAD over a Kit played and edited, SAVE over another Slot's Kit,
		// IMPORT over a Kit, DELETE
		const auto again = [this](const int _action, const juce::String& _what)
		{
			if(m_kitArmed == _action)
			{
				m_kitArmed = -1;
				return false;
			}
			m_kitArmed = _action;
			toast("Click again to " + _what);
			return true;
		};
		const auto act = [this, again](const int _action)
		{
			const int slot = m_kitSel;
			const auto& kit = m_processor.kitSlot(slot);
			if(m_kitArmed != _action)
				m_kitArmed = -1;
			switch(_action)
			{
			case KitLoad:
				if(m_processor.currentKit() >= 0 && m_processor.kitDiffers()
					&& again(_action, "load " + kit.name + " over the edits"))
					return;
				m_kitArmed = -1;
				if(m_processor.loadKit(slot))
					toast("Loaded " + m_processor.kitSlot(slot).name);
				return;
			case KitSave:
				if(!kit.empty() && slot != m_processor.currentKit() && again(_action, "save over " + kit.name))
					return;
				m_kitArmed = -1;
				toast(m_processor.saveKit(slot) ? "Saved in slot " + slotNumber(slot)
					: "Slot " + slotNumber(slot) + " could not be written");
				return;
			case KitRename:
				renameKit(slot);
				return;
			case KitDelete:
				if(again(_action, "empty slot " + slotNumber(slot)))
					return;
				if(m_processor.clearKit(slot))
					toast("Slot " + slotNumber(slot) + " emptied");
				return;
			case KitImport:
				if(!kit.empty() && again(_action, "import over " + kit.name))
					return;
				m_kitArmed = -1;
				chooseFile("Import a kit into slot " + slotNumber(slot), "*.edkit", false, [this, slot](const juce::File& _f)
				{
					toast(m_processor.importKit(slot, _f) ? "Imported " + m_processor.kitSlot(slot).name + " in slot "
						+ slotNumber(slot) : _f.getFileName() + " is not a kit");
				});
				return;
			case KitExport:
				chooseFile("Export kit " + slotNumber(slot), "*.edkit", true, [this, slot](const juce::File& _f)
				{
					const auto file = _f.withFileExtension(".edkit");
					toast(m_processor.exportKit(slot, file) ? "Exported to " + file.getFileName()
						: file.getFileName() + " could not be written");
				});
				return;
			case KitPatternLoad:
			{
				const int pattern = m_processor.currentPattern();
				m_processor.setPatternKit(pattern, slot);
				toast("Pattern " + juce::String(pattern + 1) + " loads slot " + slotNumber(slot) + " at its start");
				return;
			}
			case KitPatternKeep:
			{
				const int pattern = m_processor.currentPattern();
				m_processor.setPatternKit(pattern, -1);
				toast("Pattern " + juce::String(pattern + 1) + " keeps the kit playing");
				return;
			}
			case KitPatternImport:
			{
				const int pattern = m_processor.currentPattern();
				chooseFile("Import into pattern " + juce::String(pattern + 1), "*.edpattern", false,
					[this, pattern](const juce::File& _f)
					{
						toast(m_processor.importPattern(pattern, _f) ? "Imported " + _f.getFileNameWithoutExtension()
							+ " in pattern " + juce::String(pattern + 1) : _f.getFileName() + " is not a pattern");
					});
				return;
			}
			case KitPatternExport:
			{
				const int pattern = m_processor.currentPattern();
				chooseFile("Export pattern " + juce::String(pattern + 1), "*.edpattern", true,
					[this, pattern](const juce::File& _f)
					{
						const auto file = _f.withFileExtension(".edpattern");
						toast(m_processor.exportPattern(pattern, file) ? "Exported to " + file.getFileName()
							: file.getFileName() + " could not be written");
					});
				return;
			}
			case KitSoundSave:
				saveTrackSound();
				return;
			case KitSoundLoad:
			{
				// The first 32 of the Library, eight a column; Browse lists them all
				juce::StringArray names;
				std::vector<juce::File> files;
				for(const auto& e : m_processor.trackSounds().entries())
				{
					if(names.size() == 32)
						break;
					names.add(e.name);
					files.push_back(e.file);
				}
				if(names.isEmpty())
				{
					toast("No track sound saved yet");
					return;
				}
				for(const auto& w : kitWords())
					if(w.action == KitSoundLoad)
						openSelector(w.box.getX(), w.box.getY(), names, {}, [this, files](const int _i)
						{
							loadTrackSound(m_track, files[static_cast<size_t>(_i)]);
						});
				return;
			}
			default:
				return;
			}
		};
		for(const auto& w : kitWords())
		{
			Hit word;
			word.r = w.box;
			word.click = [act, a = w.action] { act(a); };
			addHit(std::move(word));
		}
	}

	void Editor::placeRename(const juce::Rectangle<float> _mm)
	{
		m_rename.setBounds(toPx(_mm));
		auto font = Painter::fontPx(Px{40}, 500);
		font.setHeight(font.getHeight() * scale());
		m_rename.applyFontToAllText(font, true);
	}

	void Editor::renameKit(const int _slot)
	{
		// In place, over the Kit's name; a Kit's name keeps 16 characters
		placeRename(KitName);
		startRename(m_processor.kitSlot(_slot).name, [this, _slot](const juce::String& _name)
		{
			if(!m_processor.renameKit(_slot, _name.substring(0, 16)))
				toast("Slot " + slotNumber(_slot) + " could not be renamed");
		});
	}

	void Editor::drawKits(Painter& _p)
	{
		drawTop(_p, "Kits");
		const int played = m_processor.currentKit();
		const bool edited = played >= 0 && m_processor.kitDiffers();
		const auto* machine = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine", 0));
		const auto& machines = m_processor.machines();
		const auto typeOf = [&](const int _choice)
		{
			return _choice >= 0 && _choice < static_cast<int>(machines.size())
				? names::type(machines[static_cast<size_t>(_choice)]) : names::Type::Other;
		};
		if(!m_kitDetail)
		{
			int used = 0;
			for(int i = 0; i < Processor::KitSlots; ++i)
				used += m_processor.kitSlot(i).empty() ? 0 : 1;
			_p.text(sx(70), sy(31), "Bank, 64 Slots, " + juce::String(used) + (used == 1 ? " Kit" : " Kits"), Px{14},
				look::mid);
			for(int r = 0; r < KitRows; ++r)
			{
				const int slot = m_kitPage * KitRows + r;
				const auto& kit = m_processor.kitSlot(slot);
				const float y = KitRowY0 + static_cast<float>(r) * KitRowH;
				const bool sel = slot == m_kitSel;
				if(sel)
					_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, (KitRowH - 4) / 3, juce::Colour(0xff0F0F10), 2);
				_p.text(sx(16), sy(y + 22), slotNumber(slot), Px{14}, kit.empty() ? look::low : look::mid);
				_p.text(sx(60), sy(y + 22), kit.empty() ? juce::String("empty") : kit.name, Px{16}, kit.empty()
					? look::low : look::ink);
				if(slot == played)
				{
					_p.text(sx(250), sy(y + 22), "playing", Px{12}, look::orange);
					if(edited)
						_p.text(sx(310), sy(y + 22), "edited", Px{12}, look::mid);
				}
				if(kit.empty())
					continue;
				for(int t = 0; t < 16; ++t)
					drawMachine(_p, typeOf(m_processor.kitMachine(slot, t)), {sx(420 + static_cast<float>(t) * 58),
						sy(y + 6), 46.0f / 3, 20.0f / 3}, sel ? look::ink : look::mid.withMultipliedAlpha(0.6f), 0.47f);
			}
			for(int p = 0; p < KitPages; ++p)
			{
				const auto d = pageDot(p, KitPages);
				_p.dot(d.getCentreX(), d.getCentreY(), 1.3f, p == m_kitPage ? look::mid : look::black, look::mid, 0.4f);
			}
			return;
		}

		const int slot = m_kitSel;
		const auto& kit = m_processor.kitSlot(slot);
		_p.text(sx(70), sy(31), "Slot " + slotNumber(slot), Px{14}, look::mid);
		_p.text(KitBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all Kits"), Px{14}, look::mid);
		if(!m_rename.isVisible())
			_p.thin(sx(16), sy(110), kit.empty() ? juce::String("empty") : kit.name, Px{64}, kit.empty() ? look::low
				: look::ink);
		if(kit.empty())
			_p.text(sx(16), sy(140), "An empty Slot: save the Kit playing here, or import a Kit's file.", Px{14},
				look::mid);
		else
		{
			const auto state = slot != played ? juce::String("not playing")
				: edited ? juce::String::fromUTF8("playing \xc2\xb7 edited") : juce::String("playing");
			_p.text(sx(16), sy(140), state, Px{14}, slot == played ? look::orange : look::mid);
		}
		// The sixteen Tracks: box, machine, its drawing
		if(!kit.empty())
			for(int t = 0; t < 16; ++t)
			{
				const auto b = kitTrackBox(t);
				const int choice = m_processor.kitMachine(slot, t);
				_p.box(b.getX(), b.getY() + 14.0f / 6, juce::String(t + 1), look::ink);
				const auto name = machine && choice >= 0 && choice < machine->choices.size()
					? sentence(machine->choices[choice]) : juce::String();
				_p.text(b.getX() + 34.0f / 3, b.getY() + 14.0f / 3, name, Px{16}, look::ink);
				drawMachine(_p, typeOf(choice), {b.getX(), b.getY() + 30.0f / 3, b.getWidth(), 44.0f / 3}, look::mid,
					0.53f);
			}
		// The words, their groups' names over them; a pattern's Kit chosen underlined
		const int pattern = m_processor.currentPattern(), loads = m_processor.patternKit(pattern);
		_p.text(sx(KitSideX), sy(196), "kit", Px{12}, look::mid);
		// Another Slot the pattern loads, named: neither word is its
		_p.text(sx(KitSideX), sy(276), "pattern " + juce::String(pattern + 1) + (loads >= 0 && loads != slot
			? juce::String::fromUTF8(" \xc2\xb7 loads ") + slotNumber(loads) : juce::String()), Px{12}, look::mid);
		_p.text(sx(KitSideX), sy(382), "kit file", Px{12}, look::mid);
		_p.text(sx(KitSideX), sy(462), "track " + juce::String(m_track + 1) + " sound", Px{12}, look::mid);
		for(const auto& w : kitWords())
		{
			const bool armed = m_kitArmed == w.action;
			const bool chosen = (w.action == KitPatternLoad && loads == slot)
				|| (w.action == KitPatternKeep && loads < 0);
			const auto c = armed || w.action == KitDelete ? look::red : chosen ? look::ink : look::mid;
			// An armed word's "?" after its box, which keeps its place
			_p.text(w.box.getX(), w.baseline, armed ? w.label + "?" : w.label, Px{16}, c, chosen ? 600 : 500);
			if(chosen)
				_p.rect(w.box.getX(), w.baseline + 1, w.box.getWidth(), 2.5f / 3, look::ink);
		}
	}

	// Browse in the v17 grammar (ticket 07 of .scratch/lockstep-redesign, mockup concepts/v17-browse.html, in its
	// pixels). The header names the libraries in words; under it the library's categories in words (the types; the
	// Locker's sources, then ADD FOLDER and IMPORT PACK; Machines' types, families and sources on three lines), LISTEN
	// WHILE CHOOSING at the right. The list: its columns' titles, a click sorting by one, a second the other way; a row
	// an entry, a play triangle at its head (two bars and a head on its drawing while it plays), a click opening its
	// detail, a double-click putting it on the Track shown, a drag onto a Track there. The detail: its name large, a
	// large play, its drawing, its facts in thin numerals, PUT ON TRACK. A source of the Locker chosen again opens its
	// card: its path, its samples, its space, RENAME and REMOVE
	namespace
	{
		const juce::StringArray BrowseLibraries{"Kits", "Track sounds", "Locker", "Machines", "Samples by type"};
		constexpr int BrowseFolderSegments = 7;
		constexpr float BrowseRowH = 40, BrowseLineA = 70, BrowseLineB = 94, BrowseLineC = 118;
		const juce::StringArray MachineSources{"all", "synthesis", "samples"};
		const juce::StringArray LockerGestures{"add folder", "import pack"};
		const juce::Rectangle<float> BrowseBack{sx(210), sy(17), 40, 7};
		const juce::Rectangle<float> BrowseDrawing{sx(420), sy(72), 962.0f / 3, 260.0f / 3};
		const juce::Rectangle<float> BrowsePlay{sx(16), sy(186), 56.0f / 3, 56.0f / 3};
		const juce::Rectangle<float> BrowseName{sx(16), sy(58), 128, 22};
		constexpr float BrowsePutX = 16, BrowseWordsX = 900;

		juce::Rectangle<float> libraryBox(const int _tree)
		{
			return Painter::wordBoxes(sx(130), sy(31), BrowseLibraries, Px{14}, WordGap)[static_cast<size_t>(_tree)];
		}

		// A fact's place in the detail's grid of eight
		juce::Rectangle<float> factBox(const int _i)
		{
			const float cw = 1366.0f / 4;
			return {sx(16 + static_cast<float>(_i % 4) * cw), sy(380 + static_cast<float>(_i / 4) * 130), (cw - 20) / 3,
				120.0f / 3};
		}

		juce::String lengthText(const int64_t _frames, const double _rate)
		{
			const double s = _rate > 0 ? static_cast<double>(_frames) / _rate : 0;
			return s < 1 ? juce::String(juce::roundToInt(s * 1000)) + " ms" : juce::String(s, 2) + " s";
		}

		juce::String bytesText(const int64_t _bytes)
		{
			const double kb = static_cast<double>(_bytes) / 1024;
			return kb < 1000 ? juce::String(juce::roundToInt(kb)) + " KB" : juce::String(kb / 1024, 1) + " MB";
		}

		// What an audition played, _w mm wide about _mid, _h high: min and max a column, 0.5 mm wide
		void drawWave(const Painter& _p, const float _x, const float _mid, const float _w, const float _h,
			const std::vector<int16_t>& _pcm, const juce::Colour _colour)
		{
			const int columns = static_cast<int>(_w / 0.5f);
			for(int col = 0; col < columns; ++col)
			{
				const size_t a = _pcm.size() * static_cast<size_t>(col) / static_cast<size_t>(columns);
				const size_t b = std::max(a + 1, _pcm.size() * static_cast<size_t>(col + 1) / static_cast<size_t>(columns));
				int lo = 0, hi = 0;
				for(size_t n = a; n < b && n < _pcm.size(); ++n)
				{
					lo = std::min(lo, static_cast<int>(_pcm[n]));
					hi = std::max(hi, static_cast<int>(_pcm[n]));
				}
				const float px = _x + static_cast<float>(col) * 0.5f + 0.25f;
				_p.line(px, _mid - static_cast<float>(hi) / 32768.0f * _h / 2, px, _mid - static_cast<float>(lo) / 32768.0f
					* _h / 2 + 0.2f, _colour, 0.4f);
			}
		}

		// A text cut to _w mm with an ellipsis
		juce::String cut(juce::String _text, const Px _size, const float _w, const int _weight = 500)
		{
			if(Painter::textWidth(_text, _size, _weight) <= _w)
				return _text;
			while(_text.length() > 1 && Painter::textWidth(_text + "...", _size, _weight) > _w)
				_text = _text.dropLastCharacters(1);
			return _text + "...";
		}
	}

	float Editor::browseTitleY() const
	{
		return m_browseTree == 3 ? BrowseLineC + 30 : BrowseLineA + 30;
	}

	int Editor::browseRowsShown() const
	{
		return static_cast<int>((674 - (browseTitleY() + 14)) / BrowseRowH);
	}

	juce::Rectangle<float> Editor::browseRowBox(const int _row) const
	{
		return {sx(8), sy(browseTitleY() + 14 + static_cast<float>(_row) * BrowseRowH), (1398.0f - 16) / 3,
			(BrowseRowH - 4) / 3};
	}

	juce::Rectangle<int> Editor::browseRowsArea() const
	{
		return toPx(browseRowBox(0).getUnion(browseRowBox(browseRowsShown() - 1)));
	}

	juce::Rectangle<int> Editor::browseTreeArea(const int _tree) const
	{
		return toPx(libraryBox(juce::jlimit(0, 4, _tree)));
	}

	juce::Rectangle<int> Editor::browseRowArea(const int _row) const
	{
		return m_browseDetail ? juce::Rectangle<int>() : toPx(browseRowBox(_row));
	}

	juce::Rectangle<int> Editor::browsePlayArea(const int _row) const
	{
		if(m_browseDetail)
			return toPx(BrowsePlay);
		const auto r = browseRowBox(_row);
		return toPx({r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3});
	}

	juce::Rectangle<int> Editor::browseSortArea(const int _column) const
	{
		const auto columns = browseColumns();
		if(m_browseDetail || _column < 0 || _column >= static_cast<int>(columns.size()))
			return {};
		const auto& c = columns[static_cast<size_t>(_column)];
		return toPx({sx(c.x), sy(browseTitleY()) - 4, Painter::textWidth(c.title + " ^", Px{12}, 600) + 1, 5});
	}

	juce::Rectangle<int> Editor::browseBackArea() const
	{
		return m_browseDetail ? toPx(BrowseBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::browseListenArea() const
	{
		return m_browseDetail ? juce::Rectangle<int>() : toPx(listenBox());
	}

	juce::Rectangle<float> Editor::listenBox() const
	{
		const float w = Painter::textWidth("listen while choosing off", Px{14}, 600) + 1;
		return {sx(1382) - w, sy(BrowseLineA) - 4.5f, w, 6};
	}

	std::vector<juce::Rectangle<float>> Editor::categoryBoxes() const
	{
		return Painter::wordBoxes(sx(16), sy(BrowseLineA), browseFilters(), Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> Editor::gestureBoxes() const
	{
		const auto cats = categoryBoxes();
		const float x = cats.empty() ? sx(16) : cats.back().getRight() + 30.0f / 3;
		return Painter::wordBoxes(x, sy(BrowseLineA), LockerGestures, Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> Editor::familyBoxes() const
	{
		juce::StringArray families{"all"};
		for(const auto& f : machineFamilies())
			families.add(f.toLowerCase());
		return Painter::wordBoxes(sx(16), sy(BrowseLineB), families, Px{14}, WordGap);
	}

	juce::Rectangle<int> Editor::machineFamilyArea(const int _chip) const
	{
		const auto boxes = familyBoxes();
		return m_browseDetail || m_browseTree != 3 || _chip < 0 || _chip >= static_cast<int>(boxes.size())
			? juce::Rectangle<int>() : toPx(boxes[static_cast<size_t>(_chip)]);
	}

	juce::Rectangle<int> Editor::machineSourceArea(const int _chip) const
	{
		const auto boxes = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
		return m_browseDetail || m_browseTree != 3 || _chip < 0 || _chip > 2 ? juce::Rectangle<int>()
			: toPx(boxes[static_cast<size_t>(_chip)]);
	}

	std::vector<juce::String> Editor::machineFamilies() const
	{
		std::vector<juce::String> families;
		for(const auto& m : m_processor.machines())
			if(const char* f = names::family(m); f && std::find(families.begin(), families.end(), f) == families.end())
				families.emplace_back(f);
		return families;
	}

	std::vector<int> Editor::machineList() const
	{
		const auto& machines = m_processor.machines();
		const auto families = machineFamilies();
		const juce::String family = m_machineFamily >= 0 && m_machineFamily < static_cast<int>(families.size())
			? families[static_cast<size_t>(m_machineFamily)] : juce::String();
		std::vector<int> list;
		for(size_t i = 0; i < machines.size(); ++i)
		{
			const auto& m = machines[i];
			if(m_browseFilter > 0 && static_cast<int>(names::type(m)) != m_browseFilter - 1)
				continue;
			if(family.isNotEmpty() && family != juce::String(names::family(m)))
				continue;
			if(m_machineSource && (m.family == Family::Off || names::playsSamples(m) != (m_machineSource == 2)))
				continue;
			list.push_back(static_cast<int>(i));
		}
		return list;
	}

	juce::Rectangle<int> Editor::browseButtonArea(const BrowseButton _button) const
	{
		const auto word = [&](const std::vector<BrowseWord>& _words, const int _action)
		{
			for(const auto& w : _words)
				if(w.action == _action)
					return toPx(w.box);
			return juce::Rectangle<int>();
		};
		switch(_button)
		{
		case BrowseButton::AddFolder:
		case BrowseButton::ImportPack:
			if(m_browseDetail || m_browseTree != 2)
				return {};
			return toPx(gestureBoxes()[_button == BrowseButton::AddFolder ? 0 : 1]);
		case BrowseButton::Type:
			return m_browseDetail && browseSamples() && m_browseItem >= 0 ? toPx(factBox(4)) : juce::Rectangle<int>();
		case BrowseButton::Rename: return m_browseDetail ? word(browseWords(), 0) : juce::Rectangle<int>();
		case BrowseButton::Remove: return m_browseDetail ? word(browseWords(), 1) : juce::Rectangle<int>();
		case BrowseButton::Load: return m_browseDetail ? word(browseWords(), 2) : juce::Rectangle<int>();
		}
		return {};
	}

	juce::Rectangle<int> Editor::browseSegmentArea(const int _segment) const
	{
		const auto boxes = categoryBoxes();
		return m_browseDetail || _segment < 0 || _segment >= static_cast<int>(boxes.size()) ? juce::Rectangle<int>()
			: toPx(boxes[static_cast<size_t>(_segment)]);
	}

	juce::Rectangle<int> Editor::voiceArea() const
	{
		return toPx(DetailDrawing);
	}

	juce::Rectangle<int> Editor::sliceGridArea() const
	{
		return toPx(sliceGrid());
	}

	juce::Rectangle<int> Editor::selectorItemArea(const int _item) const
	{
		float cw = 0;
		const auto box = selectorBox(cw);
		return toPx({box.getX() + static_cast<float>(_item / 8) * cw, box.getY() + static_cast<float>(_item % 8) * 7.6f, cw,
			7.6f});
	}

	std::vector<int> Editor::browseList() const
	{
		std::vector<int> list;
		if(m_browseTree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				if(!m_processor.kitSlot(i).empty())
					list.push_back(i);
			return list;
		}
		if(m_browseTree == 1)
		{
			const auto& sounds = m_processor.trackSounds().entries();
			for(size_t i = 0; i < sounds.size(); ++i)
				if(m_browseSearch.isEmpty() || sounds[i].name.containsIgnoreCase(m_browseSearch)
					|| m_processor.trackSoundMachine(sounds[i]).containsIgnoreCase(m_browseSearch))
					list.push_back(static_cast<int>(i));
			return list;
		}
		if(m_browseTree == 3)
			return machineList();
		// The sources' entries, then FACTORY's, then IN THIS SET's (browseEntry): ALL and the types hold the first two
		const auto& entries = m_processor.sampleLibrary().entries();
		const auto& factory = m_processor.factorySamples();
		const int segment = lockerSegment();
		const auto add = [&](const SampleLibrary::Entry& _e, const size_t _index)
		{
			if(m_browseSearch.isEmpty() || _e.name.containsIgnoreCase(m_browseSearch))
				list.push_back(static_cast<int>(_index));
		};
		if(segment == SetSegment)
		{
			const auto& set = m_processor.setSamples();
			for(size_t i = 0; i < set.size(); ++i)
				add(set[i], entries.size() + factory.size() + i);
			return list;
		}
		for(size_t i = 0; i < entries.size() + factory.size(); ++i)
		{
			const auto& e = i < entries.size() ? entries[i] : factory[i - entries.size()];
			if(m_browseTree == 4 ? m_browseFilter > 0 && static_cast<int>(e.type) != m_browseFilter - 1
				: segment != AllSegment && e.folder != (segment == FactorySegment ? SampleLibrary::FactoryFolder : segment))
				continue;
			add(e, i);
		}
		return list;
	}

	std::vector<int> Editor::lockerSegments() const
	{
		std::vector<int> segments{AllSegment};
		const int sources = static_cast<int>(m_processor.sampleLibrary().sources().size());
		for(int s = 0; s < std::min(sources, BrowseFolderSegments); ++s)
			segments.push_back(s);
		if(!m_processor.factorySamples().empty())
			segments.push_back(FactorySegment);
		if(!m_processor.setSamples().empty())
			segments.push_back(SetSegment);
		return segments;
	}

	int Editor::lockerSegment() const
	{
		if(m_browseTree != 2)
			return AllSegment;
		const auto segments = lockerSegments();
		return m_browseFilter >= 0 && m_browseFilter < static_cast<int>(segments.size())
			? segments[static_cast<size_t>(m_browseFilter)] : AllSegment;
	}

	const SampleLibrary::Entry& Editor::browseEntry(const int _index) const
	{
		const auto& entries = m_processor.sampleLibrary().entries();
		const auto& factory = m_processor.factorySamples();
		const auto i = static_cast<size_t>(_index);
		return i < entries.size() ? entries[i] : i < entries.size() + factory.size() ? factory[i - entries.size()]
			: m_processor.setSamples()[i - entries.size() - factory.size()];
	}

	juce::StringArray Editor::browseFilters() const
	{
		juce::StringArray filters;
		if(m_browseTree == 3)
		{
			filters.add("all");
			for(int t = 0; t < names::Types; ++t)
				filters.add(juce::String(names::typeName(static_cast<names::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_browseTree == 4)
		{
			filters.add("all");
			for(int t = 0; t < SampleLibrary::Types; ++t)
				filters.add(juce::String(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_browseTree != 2)
			return filters;
		// A source's name cut to 16 characters: the line holds several
		const auto& sources = m_processor.sampleLibrary().sources();
		for(const int s : lockerSegments())
			filters.add(s == AllSegment ? juce::String("all") : s == FactorySegment ? juce::String("factory")
				: s == SetSegment ? juce::String("in this set") : sources[static_cast<size_t>(s)].name.substring(0,
					16));
		return filters;
	}

	std::vector<Editor::BrowseColumn> Editor::browseColumns() const
	{
		switch(m_browseTree)
		{
		case 0: return {{"name", 52}, {"slot", 420}, {"saved", 520}, {"state", 840}};
		case 1: return {{"name", 52}, {"machine", 420}, {"saved", 680}};
		case 3: return {{"name", 52}, {"type", 420}, {"family", 520}, {"plays", 680}, {"on Track", 1150}};
		default: return {{"name", 52}, {"type", 420}, {"source", 520}, {"length", 840}, {"rate", 940}, {"channels",
			1030},
			{"on Track", 1150}};
		}
	}

	std::vector<Editor::BrowseRow> Editor::browseRows() const
	{
		const double text = std::numeric_limits<double>::quiet_NaN();
		std::vector<BrowseRow> rows;
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine"));
		const auto& machines = m_processor.machines();
		const auto& library = m_processor.sampleLibrary();
		for(const int entry : browseList())
		{
			BrowseRow r;
			r.entry = entry;
			switch(m_browseTree)
			{
			case 0:
			{
				const auto& s = m_processor.kitSlot(entry);
				const bool played = entry == m_processor.currentKit();
				r.cells = {s.name, slotNumber(entry), s.written.toString(true, true, false), played
					? (m_processor.kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
						: juce::String("playing"))
					: juce::String()};
				r.keys = {text, static_cast<double>(entry), static_cast<double>(s.written.toMilliseconds()), played
					? 0.0 : 1.0};
				break;
			}
			case 1:
			{
				const auto& e = m_processor.trackSounds().entries()[static_cast<size_t>(entry)];
				r.cells = {e.name, sentence(m_processor.trackSoundMachine(e)), e.written.toString(true, true, false)};
				r.keys = {text, text, static_cast<double>(e.written.toMilliseconds())};
				break;
			}
			case 3:
			{
				const auto& m = machines[static_cast<size_t>(entry)];
				const char* family = names::family(m);
				r.cells = {choice ? sentence(choice->choices[entry]) : juce::String(), m.family == Family::Off
					? juce::String() : juce::String(names::typeName(names::type(m))).toLowerCase(),
					family ? juce::String(family).toLowerCase() : juce::String(), m.family == Family::Off
						? juce::String()
					: names::playsSamples(m) ? juce::String("samples") : juce::String("synthesis"), juce::String()};
				r.keys = {text, text, text, text, 99.0};
				for(int t = 0; t < 16; ++t)
					if(choiceOf(*trackParameter("machine", t)) == entry)
					{
						r.track = t;
						r.keys[4] = t;
						break;
					}
				break;
			}
			default:
			{
				const auto& e = browseEntry(entry);
				const auto source = e.folder == SampleLibrary::FactoryFolder ? juce::String("factory")
					: e.folder == SampleLibrary::SetFolder ? juce::String("in this set")
					: library.sources()[static_cast<size_t>(e.folder)].name;
				r.cells = {e.name, juce::String(SampleLibrary::typeName(e.type)).toLowerCase(), source,
					lengthText(e.length, e.rate), juce::String(e.rate / 1000, 1) + " kHz", e.channels == 1
					? juce::String("mono") : e.channels == 2 ? juce::String("stereo") : juce::String(e.channels),
					juce::String()};
				r.keys = {text, text, text, e.rate > 0 ? static_cast<double>(e.length) / e.rate : 0, e.rate,
					static_cast<double>(e.channels), 99.0};
				for(int t = 0; t < 16; ++t)
					if(m_processor.sampleFingerprint(t) == e.fingerprint)
					{
						r.track = t;
						r.keys[6] = t;
						break;
					}
				break;
			}
			}
			rows.push_back(std::move(r));
		}
		// A column chosen: its numbers in order, its words alphabetically; the list's own order breaks ties
		if(m_browseSort >= 0 && !rows.empty() && m_browseSort < rows.front().cells.size())
		{
			const auto k = static_cast<size_t>(m_browseSort);
			std::stable_sort(rows.begin(), rows.end(), [this, k](const BrowseRow& _a, const BrowseRow& _b)
			{
				const double a = _a.keys[k], b = _b.keys[k];
				const int d = std::isnan(a) || std::isnan(b)
					? _a.cells[static_cast<int>(k)].compareNatural(_b.cells[static_cast<int>(k)])
					: (a < b ? -1 : a > b ? 1 : 0);
				return m_browseSortUp ? d < 0 : d > 0;
			});
		}
		return rows;
	}

	bool Editor::browsePlayable() const
	{
		return m_browseTree == 1 || m_browseTree == 3 || browseSamples();
	}

	bool Editor::browseValid(const int _entry) const
	{
		if(_entry < 0)
			return m_browseTree == 2;
		switch(m_browseTree)
		{
		case 0: return _entry < Processor::KitSlots && !m_processor.kitSlot(_entry).empty();
		case 1: return _entry < static_cast<int>(m_processor.trackSounds().entries().size());
		case 3: return _entry < static_cast<int>(m_processor.machines().size());
		default:
			return _entry < static_cast<int>(m_processor.sampleLibrary().entries().size()
				+ m_processor.factorySamples().size() + m_processor.setSamples().size());
		}
	}

	bool Editor::browsePlaying(const int _entry) const
	{
		if(m_processor.auditionProgress() < 0 || !browsePlayable())
			return false;
		if(m_browseTree == 3)
			return m_auditionRef == "machine:" + juce::String(_entry);
		if(m_browseTree == 1)
			return m_auditionFile == m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file;
		const auto& e = browseEntry(_entry);
		return e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file;
	}

	const Sample* Editor::browseSound(const int _entry) const
	{
		// A machine's rendered apart (ticket 08); another's, what the audition played of it
		if(m_browseTree == 3)
			return m_processor.machinePreview(_entry);
		const auto* heard = m_processor.auditioned();
		if(!heard || heard->pcm.empty() || !browsePlayable())
			return nullptr;
		if(m_browseTree == 1)
			return m_auditionFile == m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file ? heard
				: nullptr;
		const auto& e = browseEntry(_entry);
		return (e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file) ? heard : nullptr;
	}

	std::vector<int> Editor::machinesWanted() const
	{
		// The machine opened first, then the rows shown, then the rest in the rows' order
		std::vector<int> wanted;
		if(m_browseDetail && m_browseItem >= 0)
			wanted.push_back(m_browseItem);
		const int shown = browseRowsShown();
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(m_rows.size()); ++i)
			wanted.push_back(m_rows[static_cast<size_t>(m_browseScroll + i)].entry);
		for(const auto& r : m_rows)
			wanted.push_back(r.entry);
		return wanted;
	}

	void Editor::browsePlay(const int _entry)
	{
		if(!browsePlayable())
			return;
		// A second press on what plays stops it
		if(browsePlaying(_entry))
		{
			m_processor.stopAudition();
			repaint();
			return;
		}
		if(m_browseTree == 3)
		{
			if(!m_processor.auditionMachine(_entry))
			{
				toast(m_processor.machinePreview(_entry) ? "No sound at its defaults" : "Its sound is on its way");
				return;
			}
			m_auditionRef = "machine:" + juce::String(_entry);
			m_auditionFile = juce::File();
			repaint();
		}
		else if(m_browseTree == 1)
			auditionSound(m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
		else
			audition(browseEntry(_entry));
	}

	void Editor::browsePut(const int _entry)
	{
		switch(m_browseTree)
		{
		case 0:
			if(m_processor.loadKit(_entry))
				toast("Loaded " + m_processor.kitSlot(_entry).name);
			return;
		case 1:
			loadTrackSound(m_track, m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = trackParameter("machine");
			setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			toast(sentence(machineName(m_track)) + " on Track " + juce::String(m_track + 1));
			return;
		}
		default:
		{
			const auto e = browseEntry(_entry);
			if(m_pickStep >= 0)
				lockPicked(e);
			else if(m_pickLayer)
				layerPicked(e);
			else
				loadSample(m_track, e);
			return;
		}
		}
	}

	void Editor::browseDropped(const int _entry)
	{
		const auto at = unitOf(m_press.last);
		const int k = trackAt(at);
		if(k < 0)
			return;
		switch(m_browseTree)
		{
		case 0:
			return;
		case 1:
			loadTrackSound(k, m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = trackParameter("machine", k);
			setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			toast(sentence(machineName(k)) + " on Track " + juce::String(k + 1));
			return;
		}
		default:
		{
			// On a step's strip, a Lock of it there (ticket 08); on a Track's pad or keys, its sample, which gives up
			// choosing the layer's (a Rytm sound imported)
			const auto e = browseEntry(_entry);
			if(onStrip(at))
				lockDropped(m_stepPage * 16 + k, e);
			else
			{
				m_pickLayer = false;
				loadSample(k, e);
			}
			return;
		}
		}
	}

	void Editor::showBrowseLibrary(const int _tree)
	{
		m_browseTree = juce::jlimit(0, 4, _tree);
		m_browseItem = -1;
		m_browseScroll = m_browseFilter = 0;
		m_machineFamily = -1;
		m_machineSource = 0;
		m_removeArmed = AllSegment;
		m_browseDetail = false;
		m_browseSort = -1;
		m_browseSortUp = true;
		layout();
		repaint();
	}

	void Editor::showBrowseEntry(const int _entry)
	{
		m_browseItem = _entry;
		m_browseDetail = _entry >= 0 || m_browseTree == 2;
		layout();
		repaint();
	}

	std::vector<Editor::BrowseWord> Editor::browseWords() const
	{
		// 0 RENAME, 1 REMOVE SOURCE or KEEP IN LOCKER, 2 PUT ON TRACK (or LOAD KIT, LOCK ON STEP, LOAD ON LAYER)
		std::vector<BrowseWord> words;
		const auto add = [&](const int _action, const juce::String& _label, const float _x, const Px _size)
		{
			const auto box = Painter::wordBoxes(sx(_x), sy(692 - 18), {_label}, _size, WordGap)[0];
			words.push_back({_action, _label, box});
		};
		if(!m_browseDetail)
			return words;
		if(m_browseItem < 0)
		{
			// A source's card: RENAME a folder's; REMOVE a folder's, FACTORY's where the Locker keeps it
			const int s = lockerSegment();
			if(s >= 0)
				add(0, "rename", BrowsePutX, Px{16});
			if(s >= 0 || (s == FactorySegment && m_processor.libraryFromWords()))
				add(1, m_removeArmed == s ? "remove source?" : "remove source", s >= 0 ? 110 : BrowsePutX, Px{16});
			return words;
		}
		const juce::String put = m_browseTree == 0 ? "load kit" : m_pickStep >= 0 && browseSamples()
			? "lock on step " + juce::String(m_pickStep + 1) : m_pickLayer && browseSamples() ? "load on layer"
			: "put on Track";
		add(2, put, BrowsePutX, Px{20});
		if(browseSamples())
		{
			const bool set = browseEntry(m_browseItem).folder == SampleLibrary::SetFolder;
			if(!set)
				add(0, "rename", BrowseWordsX, Px{16});
			else
				add(1, "keep in Locker", BrowseWordsX, Px{16});
		}
		return words;
	}

	void Editor::buildBrowse()
	{
		for(int tree = 0; tree < 5; ++tree)
		{
			Hit library;
			library.r = libraryBox(tree);
			library.click = [this, tree] { showBrowseLibrary(tree); };
			addHit(std::move(library));
		}
		// The Locker scanned once Browse shows it
		if(browseSamples())
			m_processor.sampleLibrary().scanOnce();
		if(m_browseDetail && !browseValid(m_browseItem))
			m_browseDetail = false;
		// What the page shows changes: the Kits, the audition and where it stands, the Track's sample and machine, the
		// Locker's scan and import
		watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			uint64_t h = mix(0, static_cast<uint64_t>(m_processor.currentKit() + 1));
			h = mix(h, m_processor.kitDiffers() ? 1 : 0);
			h = mix(h, reinterpret_cast<uintptr_t>(m_processor.auditioned()));
			h = mix(h, m_processor.auditionProgress() < 0 ? 0 : 1);
			for(int t = 0; t < 16; ++t)
			{
				h = mix(h, static_cast<uint64_t>(m_processor.sampleFingerprint(t).hashCode64()));
				h = mix(h, static_cast<uint64_t>(choiceOf(*trackParameter("machine", t))));
			}
			h = mix(h, m_processor.sampleLibrary().scanning() ? 1 : 0);
			h = mix(h, static_cast<uint64_t>(m_processor.importing() ? 1 : 0));
			h = mix(h, m_processor.sampleLibrary().generation());
			if(m_browseTree == 3)
				for(int i = 0; i < static_cast<int>(m_processor.machines().size()); ++i)
					h = mix(h, reinterpret_cast<uintptr_t>(m_processor.machinePreview(i)));
			for(int i = 0; i < Processor::KitSlots; ++i)
				h = mix(h, static_cast<uint64_t>(m_processor.kitSlot(i).written.toMilliseconds()));
			return h;
		});

		// Where the audition stands, a frame each: the rows' drawings, or the detail's play and drawing
		const auto progress = [this] { return static_cast<uint64_t>(juce::roundToInt(m_processor.auditionProgress()
			* 400) + 1); };
		if(m_browseDetail)
		{
			watch(BrowsePlay.getUnion(BrowseDrawing), progress);
			{
				Hit back;
				back.r = BrowseBack;
				back.click = [this] { m_browseDetail = false; m_removeArmed = AllSegment; };
				addHit(std::move(back));
			}
			for(const auto& w : browseWords())
			{
				Hit word;
				word.r = w.box;
				switch(w.action)
				{
				case 0:
					word.click = [this]
					{
						placeRename(BrowseName);
						if(m_browseItem >= 0)
						{
							const auto fingerprint = browseEntry(m_browseItem).fingerprint;
							startRename(browseEntry(m_browseItem).name, [this, fingerprint](const juce::String& _name)
							{
								if(!m_processor.sampleLibrary().renameSample(fingerprint, _name))
									toast("The name could not be kept");
							});
							return;
						}
						const int s = lockerSegment();
						startRename(m_processor.sampleLibrary().sources()[static_cast<size_t>(s)].name,
							[this, s](const juce::String& _n)
							{
								if(!m_processor.sampleLibrary().renameSource(s, _n))
									toast("The name could not be kept");
							});
					};
					break;
				case 1:
					word.click = [this]
					{
						if(m_browseItem >= 0)
						{
							// KEEP IN LOCKER one of the set
							const auto& e = browseEntry(m_browseItem);
							const auto name = e.name;
							juce::String error;
							if(!m_processor.keepInLocker(e.fingerprint, error))
							{
								toast(error);
								return;
							}
							m_browseFilter = m_browseScroll = 0;
							m_browseItem = -1;
							m_browseDetail = false;
							toast(name + " kept in the Locker, in FROM SETS");
							return;
						}
						// REMOVE SOURCE, a second click where it erases the Locker's copy
						const int s = lockerSegment();
						auto& library = m_processor.sampleLibrary();
						const bool erases = s == FactorySegment
							|| library.sources()[static_cast<size_t>(s)].kind == SampleLibrary::Kind::Imported;
						if(erases && m_removeArmed != s)
						{
							m_removeArmed = s;
							return;
						}
						m_removeArmed = AllSegment;
						const auto name = s == FactorySegment ? juce::String("factory")
							: library.sources()[static_cast<size_t>(s)].name;
						const bool removed = s == FactorySegment ? m_processor.removeFactory()
							: library.removeSource(s);
						if(!removed)
						{
							toast(name + " could not be removed");
							return;
						}
						m_browseFilter = m_browseScroll = 0;
						m_browseDetail = false;
						toast(erases ? name + " left the Locker, its copy erased"
							: name + " left the Locker, its files stay on the disk");
					};
					break;
				default:
					word.click = [this] { browsePut(m_browseItem); };
					break;
				}
				addHit(std::move(word));
			}
			if(m_browseItem < 0)
				return;
			// The large play, the drawing replays; a sample's TYPE: a click opens the types, the one chosen kept as the
			// user's, by fingerprint, a factory sample's too; one of the set has no file to keep it by
			if(browsePlayable())
			{
				for(const auto& r : {BrowsePlay, BrowseDrawing})
				{
					Hit play;
					play.r = r;
					play.click = [this] { browsePlay(m_browseItem); };
					addHit(std::move(play));
				}
			}
			if(browseSamples() && browseEntry(m_browseItem).folder != SampleLibrary::SetFolder)
			{
				const auto fingerprint = browseEntry(m_browseItem).fingerprint;
				Hit type;
				type.r = factBox(4);
				type.click = [this, fingerprint]
				{
					juce::StringArray types;
					for(int t = 0; t < SampleLibrary::Types; ++t)
						types.add(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t)));
					const auto b = factBox(4);
					openSelector(b.getX() + 20, b.getY() + 6, types, [this, fingerprint](const int _t)
					{
						const auto* e = m_processor.sampleLibrary().find(fingerprint);
						for(const auto& f : m_processor.factorySamples())
							if(f.fingerprint == fingerprint)
								e = &f;
						return e && static_cast<int>(e->type) == _t;
					}, [this, fingerprint](const int _t)
					{
						if(!m_processor.sampleLibrary().setType(fingerprint, static_cast<SampleLibrary::Type>(_t)))
							toast("The type could not be kept");
					});
				};
				addHit(std::move(type));
			}
			return;
		}

		// The categories: a click chooses; the Locker's source chosen again opens its card
		const auto cats = categoryBoxes();
		for(size_t i = 0; i < cats.size(); ++i)
		{
			Hit cat;
			cat.r = cats[i];
			cat.click = [this, i = static_cast<int>(i)]
			{
				if(m_browseTree == 2 && m_browseFilter == i && i > 0)
				{
					m_browseItem = -1;
					m_browseDetail = true;
					return;
				}
				m_browseFilter = i;
				m_browseScroll = 0;
				m_removeArmed = AllSegment;
			};
			addHit(std::move(cat));
		}
		if(m_browseTree == 2)
		{
			const auto gestures = gestureBoxes();
			for(int i = 0; i < 2; ++i)
			{
				Hit gesture;
				gesture.r = gestures[static_cast<size_t>(i)];
				gesture.click = [this, i] { chooseFolder(i == 1); };
				addHit(std::move(gesture));
			}
		}
		if(m_browseTree == 3)
		{
			const auto families = familyBoxes();
			for(size_t i = 0; i < families.size(); ++i)
			{
				Hit family;
				family.r = families[i];
				family.click = [this, i] { m_machineFamily = static_cast<int>(i) - 1; m_browseScroll = 0; };
				addHit(std::move(family));
			}
			const auto sources = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
			for(int i = 0; i < 3; ++i)
			{
				Hit source;
				source.r = sources[static_cast<size_t>(i)];
				source.click = [this, i] { m_machineSource = i; m_browseScroll = 0; };
				addHit(std::move(source));
			}
		}
		{
			Hit listen;
			listen.r = listenBox();
			listen.click = [this] { m_listenChoosing = !m_listenChoosing; repaint(); };
			addHit(std::move(listen));
		}
		// The columns' titles: a click sorts by one, a second the other way
		const auto columns = browseColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			Hit sort;
			sort.r = {sx(columns[static_cast<size_t>(c)].x), sy(browseTitleY()) - 4,
				Painter::textWidth(columns[static_cast<size_t>(c)].title + " ^", Px{12}, 600) + 1, 5};
			sort.click = [this, c]
			{
				m_browseSortUp = m_browseSort == c ? !m_browseSortUp : true;
				m_browseSort = c;
				m_browseScroll = 0;
			};
			addHit(std::move(sort));
		}
		// The rows: a click opens the entry (and plays it while LISTEN WHILE CHOOSING is on), a double-click puts it on
		// the Track shown, a drag onto a Track there. Choosing a step's sample (pickStep): the pointer over a row
		// plays it. The play triangle plays it without leaving the list
		// The rows, built once a layout (but the wheel's, which keeps them): a frame draws them as they are
		if(!m_scrolling)
			m_rows = browseRows();
		const auto& rows = m_rows;
		const bool picking = m_pickStep >= 0 && browseSamples();
		watch({sx(250), sy(browseTitleY() + 14), 140.0f / 3, static_cast<float>(browseRowsShown()) * BrowseRowH / 3},
			progress);
		const int shown = browseRowsShown();
		m_browseScroll = juce::jlimit(0, std::max(0, static_cast<int>(rows.size()) - shown), m_browseScroll);
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(rows.size()); ++i)
		{
			const int entry = rows[static_cast<size_t>(m_browseScroll + i)].entry;
			Hit row;
			row.r = browseRowBox(i);
			row.click = [this, entry]
			{
				m_browseOpener = entry;
				if(m_listenChoosing && !browsePlaying(entry))
					browsePlay(entry);
				showBrowseEntry(entry);
			};
			if(picking)
				row.hover = [this, entry]
				{
					if(m_browseItem == entry)
						return;
					m_browseItem = entry;
					browsePlay(entry);
				};
			row.doubleClick = [this, entry] { browsePut(entry); };
			if(m_browseTree != 0)
			{
				row.drag = [this, entry](float, float) { m_browseDrag = entry; };
				row.end = [this, entry]
				{
					m_browseDrag = -1;
					browseDropped(entry);
				};
			}
			addHit(std::move(row));
			if(browsePlayable())
			{
				Hit play;
				const auto r = browseRowBox(i);
				play.r = {r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3};
				play.click = [this, entry] { m_browseItem = entry; browsePlay(entry); };
				if(picking)
					play.hover = [this, entry]
					{
						if(m_browseItem == entry)
							return;
						m_browseItem = entry;
						browsePlay(entry);
					};
				addHit(std::move(play));
			}
		}
	}

	void Editor::drawBrowse(Painter& _p)
	{
		drawTop(_p, "Browse");
		const auto accent = look::blue;
		if(m_browseDetail && browseValid(m_browseItem))
		{
			drawBrowseDetail(_p);
			return;
		}
		_p.words(sx(130), sy(31), BrowseLibraries, m_browseTree, Px{14}, accent, WordGap);
		// The categories, the Locker's gestures, Machines' families and sources
		const auto cats = browseFilters();
		if(!cats.isEmpty())
			_p.words(sx(16), sy(BrowseLineA), cats, m_browseFilter, Px{14}, accent, WordGap);
		if(m_browseTree == 2)
		{
			const auto g = gestureBoxes();
			const bool reading = m_processor.importing();
			_p.words(g[0].getX(), sy(BrowseLineA), reading ? juce::StringArray{"reading the folder"} : LockerGestures,
				-1,
				Px{14}, accent, WordGap);
		}
		if(m_browseTree == 3)
		{
			juce::StringArray families{"all"};
			for(const auto& f : machineFamilies())
				families.add(f.toLowerCase());
			_p.words(sx(16), sy(BrowseLineB), families, m_machineFamily + 1, Px{14}, accent, WordGap);
			_p.words(sx(16), sy(BrowseLineC), MachineSources, m_machineSource, Px{14}, accent, WordGap);
		}
		{
			const auto b = listenBox();
			const auto on = m_listenChoosing ? juce::String("on") : juce::String("off");
			const float w = Painter::textWidth(on, Px{14}, 600);
			_p.text(b.getRight() - w, sy(BrowseLineA), on, Px{14}, look::ink, 600);
			_p.text(b.getRight() - w - 4.0f / 3, sy(BrowseLineA), "listen while choosing", Px{14}, look::mid, 500,
				Align::Right);
		}
		// The columns' titles, the one sorted by in ink with its way
		const float hy = browseTitleY();
		const auto columns = browseColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			const bool on = c == m_browseSort;
			const auto title = columns[static_cast<size_t>(c)].title + (on ? juce::String::fromUTF8(m_browseSortUp
				? " \xe2\x96\xb4" : " \xe2\x96\xbe") : juce::String());
			_p.text(sx(columns[static_cast<size_t>(c)].x), sy(hy), title, Px{12}, on ? look::ink : look::mid,
				on ? 600 : 500);
		}
		_p.line(sx(8), sy(hy + 8), sx(1390), sy(hy + 8), look::hair, 0.33f);

		const auto& rows = m_rows;
		const int shown = browseRowsShown();
		const float progress = m_processor.auditionProgress();
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(rows.size()); ++i)
		{
			const auto& row = rows[static_cast<size_t>(m_browseScroll + i)];
			const auto b = browseRowBox(i);
			const float y = b.getY();
			const bool sel = row.entry == m_browseItem, playing = browsePlaying(row.entry);
			if(sel)
				_p.rect(b.getX(), y, b.getWidth(), b.getHeight(), juce::Colour(0xff0F0F10), 2);
			// The play triangle, or two bars while it plays
			if(browsePlayable())
			{
				if(playing)
				{
					_p.rect(b.getX() + 12.0f / 3, y + 11.0f / 3, 4.0f / 3, 14.0f / 3, accent);
					_p.rect(b.getX() + 20.0f / 3, y + 11.0f / 3, 4.0f / 3, 14.0f / 3, accent);
				}
				else
				{
					juce::Path tri;
					tri.addTriangle(b.getX() + 12.0f / 3, y + 10.0f / 3, b.getX() + 25.0f / 3, y + 18.0f / 3,
						b.getX() + 12.0f / 3, y + 26.0f / 3);
					_p.g.setColour(sel ? look::ink : look::mid);
					_p.g.fillPath(tri);
				}
			}
			_p.text(sx(52), y + 24.0f / 3, cut(row.cells[0], Px{16}, (240.0f - 52) / 3), Px{16}, look::ink);
			// Its drawing: what the audition played of it, a head where it plays
			if(const auto* sound = browseSound(row.entry); sound && !sound->pcm.empty())
			{
				drawWave(_p, sx(250), y + 18.0f / 3, 140.0f / 3, 24.0f / 3, sound->pcm,
					sel || playing ? accent : look::mid);
				if(playing)
					_p.rect(sx(250) + 140.0f / 3 * progress, y + 4.0f / 3, 2.0f / 3, 28.0f / 3, look::ink);
			}
			for(int c = 1; c < static_cast<int>(columns.size()); ++c)
			{
				const float x = sx(columns[static_cast<size_t>(c)].x);
				if(columns[static_cast<size_t>(c)].title == "on Track")
				{
					if(row.track >= 0)
						_p.box(x, y + 18.0f / 3, juce::String(row.track + 1), look::ink);
					continue;
				}
				const float next = c + 1 < static_cast<int>(columns.size()) ? sx(columns[static_cast<size_t>(c + 1)].x)
					: sx(1382);
				_p.text(x, y + 24.0f / 3, cut(row.cells[c], Px{14}, next - x - 3), Px{14}, look::mid);
			}
		}
		if(rows.empty())
		{
			const auto& library = m_processor.sampleLibrary();
			const juce::String why = m_browseTree == 0 ? "No Kit saved: save one on the Kits page."
				: m_browseTree == 1 ? (m_browseSearch.isNotEmpty() ? "Nothing matches."
					: "No sound saved: save the Track's sound on the Kits page.")
				: m_browseTree == 3 ? "No machine of these."
				: library.sources().empty() && m_processor.factorySamples().empty()
					? "Drop a folder of samples here, or add folder." : library.scanning() ? "Scanning the Locker."
				: m_browseSearch.isEmpty() ? "No WAV, AIFF or FLAC file here." : "Nothing matches.";
			_p.text(sx(52), sy(hy + 40), why, Px{14}, look::mid);
		}
	}

	void Editor::drawBrowseDetail(Painter& _p)
	{
		const auto accent = look::blue;
		const auto library = BrowseLibraries[m_browseTree];
		_p.text(sx(110), sy(31), library, Px{16}, look::ink, 600);
		_p.text(BrowseBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all ") + library, Px{14}, look::mid);
		const auto words = browseWords();
		for(const auto& w : words)
		{
			const bool put = w.action == 2;
			_p.text(w.box.getX(), sy(692 - 18), w.label, put ? Px{20} : Px{16}, w.label.endsWith("?") ? look::red
				: put ? look::ink : look::mid, put ? 600 : 500);
			if(put)
			{
				_p.box(w.box.getRight() + 12.0f / 3, sy(692 - 25), juce::String(m_track + 1), look::ink);
				_p.text(w.box.getRight() + 52.0f / 3, sy(692 - 18), m_browseTree == 0
					? "a double-click on a row loads it too"
						: "a double-click on a row, or a drag onto a Track, does it too",
					Px{14}, look::mid);
			}
		}
		// A fact in the grid of eight: its drawing, its name, its value in thin numerals cut to its column
		const auto fact = [&](const int _i, const Icon _icon, const juce::String& _name, const juce::String& _value,
			const juce::String& _unit = {})
		{
			const auto b = factBox(_i);
			const auto col = look::column(_i % 4);
			_p.icon(_icon, b.getX(), b.getY(), 44.0f / 3, 0.5f, col);
			_p.text(b.getX() + 20, b.getY() + 16.0f / 3, _name, Px{14}, look::mid);
			int px = 52;
			while(px > 20 && Painter::thinWidth(_value, Px{px}) > b.getWidth() - 58.0f / 3 - 6)
				px -= 4;
			_p.value(b.getX() + 58.0f / 3, b.getY() + static_cast<float>(28 + px) / 3, _value, _unit, Px{px}, col,
				Px{16});
		};
		const auto playButton = [&](const juce::String& _sub)
		{
			const auto c = BrowsePlay.getCentre();
			_p.g.setColour(accent);
			_p.g.drawEllipse(c.x - 28.0f / 3, c.y - 28.0f / 3, 56.0f / 3, 56.0f / 3, 2.5f / 3);
			if(browsePlaying(m_browseItem))
			{
				_p.rect(c.x - 7.0f / 3, c.y - 8.0f / 3, 4.0f / 3, 16.0f / 3, accent);
				_p.rect(c.x + 3.0f / 3, c.y - 8.0f / 3, 4.0f / 3, 16.0f / 3, accent);
			}
			else
			{
				juce::Path tri;
				tri.addTriangle(c.x - 8.0f / 3, c.y - 14.0f / 3, c.x + 12.0f / 3, c.y, c.x - 8.0f / 3, c.y + 14.0f / 3);
				_p.g.fillPath(tri);
			}
			_p.text(sx(88), sy(210), browsePlaying(m_browseItem) ? "stop" : "play", Px{16}, look::ink, 600);
			_p.text(sx(88), sy(230), _sub, Px{14}, look::mid);
		};
		const auto drawing = [&]
		{
			const auto r = BrowseDrawing;
			if(const auto* sound = browseSound(m_browseItem); sound && !sound->pcm.empty())
			{
				drawWave(_p, r.getX(), r.getCentreY(), r.getWidth(), r.getHeight(), sound->pcm, accent);
				if(browsePlaying(m_browseItem))
					_p.rect(r.getX() + r.getWidth() * m_processor.auditionProgress(), r.getY(), 2.0f / 3, r.getHeight(),
						look::ink);
			}
			else
				_p.text(r.getCentreX(), r.getCentreY(), m_browseTree != 3 ? "play to see its sound"
					: browseSound(m_browseItem) ? "no sound at its defaults" : "its sound on its way", Px{14},
						look::low,
					500, Align::Centre);
			_p.line(sx(420), sy(341), sx(1382), sy(341), look::hair, 0.5f);
		};
		// The name large, up to the drawing where there is one
		const auto large = [&](const juce::String& _name, const juce::String& _sub)
		{
			const bool drawn = m_browseItem >= 0 && browsePlayable();
			const float w = (drawn ? 400.0f - 16 : 1382.0f - 16) / 3;
			auto name = _name;
			while(name.length() > 1 && Painter::thinWidth(name, Px{64}) > w)
				name = name.dropLastCharacters(1);
			if(!m_rename.isVisible())
				_p.thin(sx(16), sy(112), name, Px{64}, look::ink);
			_p.text(sx(16), sy(142), _sub, Px{14}, look::mid);
		};

		if(m_browseItem < 0)
		{
			// A source's card
			const auto& lib = m_processor.sampleLibrary();
			const int s = lockerSegment();
			std::array<int, SampleLibrary::Types> types{};
			int64_t bytes = 0;
			const auto list = browseList();
			for(const int i : list)
			{
				const auto& e = browseEntry(i);
				++types[static_cast<size_t>(e.type)];
				bytes += e.bytes;
			}
			juce::StringArray typeText;
			for(int n = 0; n < 3; ++n)
			{
				const auto most = std::max_element(types.begin(), types.end());
				if(*most == 0)
					break;
				const auto type = static_cast<SampleLibrary::Type>(most - types.begin());
				typeText.add(juce::String(SampleLibrary::typeName(type)).toLowerCase() + " " + juce::String(*most));
				*most = 0;
			}
			const auto* source = s >= 0 ? &lib.sources()[static_cast<size_t>(s)] : nullptr;
			const bool erases = s == FactorySegment || (source && source->kind == SampleLibrary::Kind::Imported);
			const juce::String name = s == AllSegment ? "Locker" : s == FactorySegment ? "factory" : s == SetSegment
				? "in this set" : source->name;
			const juce::String kind = s == FactorySegment ? (m_processor.libraryFromWords()
				? "the factory bank, kept by the Locker" : "the factory bank, read from your flash image")
				: s == SetSegment ? "the samples this set holds; keep one in the Locker from its detail"
				: s == AllSegment ? "every source" : erases ? "imported: the Locker keeps a copy"
				: "linked: its files stay where they are";
			large(name, kind);
			const int64_t space = s == FactorySegment ? m_processor.factoryBytes() : bytes;
			fact(0, Icon::Wave, "samples", juce::String(static_cast<int>(list.size())));
			fact(1, Icon::Level, "space", bytesText(space));
			fact(2, Icon::Choice, "types", typeText.joinIntoString("  "));
			if(source)
				fact(4, Icon::Choice, "path", source->folder.getFullPathName());
			if(m_removeArmed == s && erases)
				_p.text(sx(16), sy(692 - 46), "Remove source again erases " + bytesText(space) + " from the Locker.",
					Px{14}, look::red);
			return;
		}

		switch(m_browseTree)
		{
		case 0:
		{
			const auto& s = m_processor.kitSlot(m_browseItem);
			const bool played = m_browseItem == m_processor.currentKit();
			large(s.name, played ? (m_processor.kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
				: juce::String("playing")) : juce::String("not playing"));
			fact(0, Icon::Choice, "slot", slotNumber(m_browseItem));
			fact(1, Icon::Delay, "saved", s.written.toString(true, true, false));
			break;
		}
		case 1:
		{
			const auto& e = m_processor.trackSounds().entries()[static_cast<size_t>(m_browseItem)];
			large(e.name, sentence(m_processor.trackSoundMachine(e)));
			playButton("as it was saved");
			drawing();
			fact(0, Icon::Choice, "machine", sentence(m_processor.trackSoundMachine(e)));
			fact(1, Icon::Delay, "saved", e.written.toString(true, true, false));
			fact(2, Icon::Choice, "file", e.file.getFileName());
			break;
		}
		case 3:
		{
			// Its Hit rendered apart (ticket 08): at its defaults, velocity 127
			const auto& m = m_processor.machines()[static_cast<size_t>(m_browseItem)];
			const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine"));
			const char* family = names::family(m);
			large(choice ? sentence(choice->choices[m_browseItem]) : juce::String(),
				family ? juce::String(family).toLowerCase() : juce::String());
			playButton("at its defaults, velocity 127");
			drawing();
			if(const auto* sound = m_processor.machinePreview(m_browseItem); sound && !sound->pcm.empty())
			{
				int peak = 0;
				for(const auto v : sound->pcm)
					peak = std::max(peak, std::abs(static_cast<int>(v)));
				const double ms = 1000.0 * static_cast<double>(sound->pcm.size()) / sound->rate;
				fact(4, Icon::Decay, "length", juce::String(juce::roundToInt(ms)), "ms");
				fact(5, Icon::Level, "peak", peak > 0 ? juce::String(20 * std::log10(peak / 32768.0), 1)
					: juce::String::fromUTF8("\xe2\x88\x92inf"), "dB");
			}
			fact(0, Icon::Choice, "type", m.family == Family::Off ? juce::String("\xe2\x80\x93")
				: juce::String(names::typeName(names::type(m))).toLowerCase());
			fact(1, Icon::Choice, "family", family ? juce::String(family).toLowerCase() : juce::String("\xe2\x80\x93"));
			fact(2, Icon::Wave, "plays", m.family == Family::Off ? juce::String("\xe2\x80\x93")
				: names::playsSamples(m) ? juce::String("samples") : juce::String("synthesis"));
			juce::StringArray on;
			for(int t = 0; t < 16; ++t)
				if(choiceOf(*trackParameter("machine", t)) == m_browseItem)
					on.add(juce::String(t + 1));
			fact(3, Icon::Choice, "plays on", on.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93")
				: on.joinIntoString(" "));
			break;
		}
		default:
		{
			const auto& e = browseEntry(m_browseItem);
			const auto& lib = m_processor.sampleLibrary();
			const bool set = e.folder == SampleLibrary::SetFolder, factory = e.folder == SampleLibrary::FactoryFolder;
			const auto source = factory ? juce::String("factory") : set ? juce::String("in this set")
				: lib.sources()[static_cast<size_t>(e.folder)].name;
			large(e.name, juce::String(SampleLibrary::typeName(e.type)).toLowerCase() + juce::String::fromUTF8(
				"  \xc2\xb7  ") + source);
			playButton("as the Locker holds it");
			drawing();
			const double seconds = e.rate > 0 ? static_cast<double>(e.length) / e.rate : 0;
			fact(0, Icon::Decay, "length", seconds < 1 ? juce::String(juce::roundToInt(seconds * 1000))
				: juce::String(seconds, 2), seconds < 1 ? "ms" : "s");
			fact(1, Icon::Bit, "rate", juce::String(e.rate / 1000, 1), "kHz");
			fact(2, Icon::Choice, "channels", e.channels == 1 ? "mono" : e.channels == 2 ? "stereo"
				: juce::String(e.channels));
			fact(3, Icon::Level, "size", bytesText(e.bytes));
			// Guessed by its name or its sound until the user sets it, a click on it
			fact(4, Icon::Choice, e.typeFrom == SampleLibrary::TypeFrom::User ? "type" : "type, guessed",
				juce::String(SampleLibrary::typeName(e.type)).toLowerCase());
			fact(5, Icon::Choice, "source", source);
			juce::StringArray on;
			for(int t = 0; t < 16; ++t)
				if(m_processor.sampleFingerprint(t) == e.fingerprint)
					on.add(juce::String(t + 1));
			fact(6, Icon::Choice, "plays on", on.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93")
				: on.joinIntoString(" "));
			fact(7, Icon::Choice, "file", factory ? "slot " + e.fingerprint.fromFirstOccurrenceOf(":", false, false)
				: set ? juce::String("none, the set holds it") : e.file.getFileName());
			break;
		}
		}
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
