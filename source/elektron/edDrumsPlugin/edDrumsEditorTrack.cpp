#include "edDrumsEditorTrack.h"

#include <cmath>

#include "edDrumsAnalog.h"
#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"
#include "sophieMachine.h"

// The Track page: the head, the tiles or a section's focus or the machine list, the pads; their cells, their drawings,
// their areas for tests. Positions in the v25 mockup's pixels (v25-four-pages.html), 0.4 mm each
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	namespace
	{
		constexpr int SVoice = 0, SLayer = 1, SFilter = 2, SAmp = 3, SEq = 4;
		constexpr int SDrive = 5, SLfo1 = 6, SLfo2 = 7, SSends = 8;
		const char* const SectionNames[]{"voice", "layer", "filter", "amp", "eq", "drive", "lfo 1", "lfo 2", "sends"};

		// The mockup's pixels in the pages' mm (the unit's mm less ui::PageDX and PageDY)
		float vx(const float _px) { return v25(_px) - PageDX; }
		float vy(const float _px) { return v25(_px) - PageDY; }
		// Its grid: twelve columns of 116 from 16, 16 apart
		constexpr float M = 16, C = 116, G = 16;
		constexpr float colX(const int _i) { return M + static_cast<float>(_i) * (C + G); }
		constexpr float span(const int _n) { return static_cast<float>(_n) * C + static_cast<float>(_n - 1) * G; }
		// Its greys beyond ui::look's: a word that does nothing now, an off stage's rule, a pad's frame, a gauge's back
		const juce::Colour Dim{0xff767672}, OffRule{0xff2A2A28};

		// The tiles, in the order of the sound, on three rows (TileRows): their section, the drive's tile (-1 another),
		// first column, columns, top and lines of values. A tile's head: its rule, its name at 22, its choices at 42;
		// its values a line of 56 each from 48
		struct Tile
		{
			int section, drive, col, cols;
			float y;
			int lines;
		};
		constexpr float TileHead = 48, ValueLine = 56;
		constexpr Tile Tiles[]{{SVoice, -1, 0, 7, 96, 3}, {SLayer, -1, 7, 5, 96, 3},
			{SFilter, -1, 0, 5, 332, 2}, {SAmp, -1, 5, 4, 332, 2}, {SEq, -1, 9, 3, 332, 2},
			{SDrive, 0, 0, 2, 512, 2}, {SDrive, 1, 2, 2, 512, 2}, {SSends, -1, 4, 2, 512, 2},
			{SLfo1, -1, 6, 3, 512, 2}, {SLfo2, -1, 9, 3, 512, 2}};
		const Tile& tileOf(const int _section, const int _drive)
		{
			for(const auto& t : Tiles)
				if(t.section == _section && (t.drive < 0 || t.drive == _drive))
					return t;
			return Tiles[0];
		}
		juce::String tileTitle(const Tile& _t)
		{
			return _t.drive < 0 ? juce::String(SectionNames[_t.section]).toUpperCase()
				: "DRIVE " + juce::String(_t.drive + 1);
		}
		// Where a tile's choices line and its value _slot sit, in the pages' mm
		juce::Rectangle<float> slotBox(const Tile& _t, const int _slot)
		{
			const float x = colX(_t.col + _slot % _t.cols), y = _t.y + TileHead + static_cast<float>(_slot / _t.cols)
				* ValueLine;
			return {vx(x - 6), vy(y), v25(C + 12), v25(ValueLine - 2)};
		}
		juce::Rectangle<float> tileBox(const Tile& _t)
		{
			return {vx(colX(_t.col)), vy(_t.y), v25(span(_t.cols)),
				v25(TileHead + static_cast<float>(_t.lines) * ValueLine)};
		}
		// A word on a tile's line: the box a Choice or a Kind cell takes for its text at _x, _baseline, _w mm wide at
		// _px, its text in the middle of its height
		juce::Rectangle<float> wordCell(const float _x, const float _baseline, const float _w, const float _px)
		{
			const float h = v25(26);
			return {_x, _baseline - v25Cap(_px) / 2 - h / 2, std::max(_w, v25(28)), h};
		}
		// What a list's word writes: its value in lower case (the redesign writes no capitals)
		juce::String wordOf(const Cell& _c, const int _index)
		{
			return _c.valueText(_c.normalisedOf(_index)).toLowerCase();
		}

		// The head (render(): the Track's box, the machine's arrows and its name, its family, its colour), in px
		constexpr float HeadBase = 78, ArrowBase = 79, ColourBase = 77, MachineX = M + 76;
		const juce::Rectangle<float> NumberBox{M, 64, 24, 18};
		juce::Rectangle<float> arrowBox(const int _direction)
		{
			return {vx(_direction < 0 ? M + 30 : M + 50), vy(ArrowBase - 7.7f - 13), v25(20), v25(26)};
		}
		juce::Rectangle<float> colourBox(const juce::String& _name)
		{
			return wordHitV25(vx(colX(3)), vy(ColourBase), v25(62) + Painter::widthV25(_name, 13, 600), 13);
		}

		// The focus (focus()): its rule at 96, its name at 126, its choices at 158; its values eight a page, four on
		// each of two lines 112 apart from 192, each three columns wide; its words at 430; its drawing from 448 to 688
		constexpr float FocusTop = 96, FocusTitle = 126, FocusChoices = 158, FocusFoot = 430;
		juce::Rectangle<float> focusBox(const int _i)
		{
			return {vx(colX(_i % 4 * 3)), vy(192 + static_cast<float>(_i / 4) * 112), v25(span(3)), v25(100)};
		}
		const juce::Rectangle<float> FocusDrawing{vx(16), vy(448), v25(1568), v25(240)};
		// A page's dot, at the title line's right
		juce::Rectangle<float> focusDot(const int _page, const int _pages)
		{
			return {vx(1584 - static_cast<float>(_pages - _page) * 22 + 4), vy(FocusTitle - 13), v25(14), v25(14)};
		}
		// The words at the focus' foot from x _x in px: their boxes
		std::vector<juce::Rectangle<float>> footWords(const float _x, const juce::StringArray& _words)
		{
			return Painter::wordBoxes(vx(_x), vy(FocusFoot), _words, Px{16}, WordGap);
		}
		const juce::StringArray GrainWords{"12-bit", "vintage", "clean"}, LayerWords{"load", "clear"};
		const juce::StringArray ShapeWords{"tri", "sin", "sqr", "saw", "exp", "rmp", "rnd"};
		// SLICE's GRID, in the voice's drawing's bottom right corner
		juce::Rectangle<float> sliceGrid()
		{
			return {FocusDrawing.getRight() - 12, FocusDrawing.getBottom() - 5.4f, 11, 4.4f};
		}

		// The machine list (machineList()), in the tiles' place: a family a column of 20 at most, its name at 128, its
		// machines from 156, 26 apart; a short family under the one before it when both fit in a column
		constexpr int ListRows = 20;
		constexpr float ListTop = 104, ListLine = 26;

		// The pads (trackPad()), on the steps' columns: 68 high from 760
		constexpr float PadY = 760, PadH = 68, StepW = (1568.0f - 15 * 8) / 16;
		// The steps of the page shown, in the pads' columns (render()'s stepX): a cell of 28 at 700; the band of their
		// numbers, 16 high, as far from the steps as from the pads (the mockup's at 732 sat 4 from the steps, 12 from
		// the pads); the head's steps' pages and length on its line
		constexpr float StepsY = 700, StepH = 28, StepsHeadBase = 77, NumberH = 16;
		constexpr float NumbersY = StepsY + StepH + (PadY - StepsY - StepH - NumberH) / 2;
		juce::Rectangle<float> stepBox(const int _i)
		{
			return {vx(M + static_cast<float>(_i) * (StepW + 8)), vy(StepsY), v25(StepW), v25(StepH)};
		}
		juce::String stepPageLabel(const int _page)
		{
			return juce::String(_page * 16 + 1) + "-" + juce::String(_page * 16 + 16);
		}

		// Where the engine adds a machine's TUNE and its NOTE as one pitch, PITCH tunes it alone and TUNE is hidden
		// (ticket 39 of the v2 map, ticket 40: one control): TUNE's Machine (slot, from 0), the value at which the
		// machine plays its NOTE as it is (reference, -1 where TUNE stays its own control) and the semitones a value of
		// TUNE adds. Syntakt: note - offset + TUNE, the offset 64 but BD MODERN's 88 and CY ALLOY's 40
		// (stFastBdModern.cpp, stFastCyAlloy.cpp); FM DRUMS' PTCH about 64; the Sampler's CLEAN grain TUNE - 64 + note
		// - 60, its VINTAGE grain (PTCH - 64) x 3/8 + note - 60 (vintage::semitones); SOPHIE's TUNE, Machine 2,
		// (v - 64) / 2 + note - 60 (Engine::playSophie); the Syntakt analog kicks' TUNE, word 1 at v << 8, which
		// pitchWord weighs as the note's semitones (edDrumsTunePitchTest: the same samples either way). TUNE stays
		// where a part of the voice follows NOTE and not TUNE: FM KICK's modulator, OPEN DRUM's
		struct TuneFold
		{
			int slot = 0;
			int reference = -1;
			double semitones = 1;
			int bound = 0;	// the semitones from C4 it plays at most, TUNE and NOTE together (0: NOTE's whole range)
		};

		TuneFold tuneFold(const Machine& _machine, const int _grain)
		{
			if(_machine.family == Family::Syntakt)
				return {0, _machine.id == 0 ? 88 : _machine.id == 2 ? 40 : 64};
			if(_machine.family == Family::FmDrums || (_machine == Sampler && vintage::isDt2(_grain)))
				return {0, 64};
			if(_machine == Sampler && vintage::isVintage(_grain))
				return {0, 64, 3.0 / 8, 24};
			if(_machine.family == Family::Sophie)
				return {SOPHIE_TUNE, 64, 0.5, 24};
			const auto analogKick = static_cast<analog::Machine>(_machine.id);
			if(_machine.family == Family::SyntaktAnalog && analogKick <= analog::Machine::KickAcoustic
				&& analogKick != analog::Machine::KickFm)
				return {0, 64};
			return {};
		}

		// A Machinedrum voice plays no NOTE (Engine::setNote): TUNE, its Machine 1, tunes it, NOTE reaching only the
		// filter's and the layer's key track. The Sampler's grains play it
		bool keyOnly(const Machine& _machine)
		{
			return _machine.family == Family::Machinedrum && !(_machine == Sampler);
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
	}

	namespace
	{
		// A value chosen among words (a list, CHOKES), which a tile writes on its choices line
		bool isWord(const SoundItem& _i)
		{
			return !_i.labels.isEmpty() || _i.format == Format::Chokes
				|| dynamic_cast<const juce::AudioParameterChoice*>(_i.parameter)
				|| dynamic_cast<const juce::AudioParameterBool*>(_i.parameter);
		}
		// The type a tile plays, written after its name: the filter's, the amp's mode, the EQ's, a drive's
		bool isKind(const SoundItem& _i)
		{
			if(!_i.parameter)
				return false;
			const auto id = _i.parameter->getParameterID();
			for(const char* k : {"_flt_type", "_amp_mode", "_band_type", "_drv1_type", "_drv2_type"})
				if(id.endsWith(k))
					return true;
			return false;
		}
		// The widest word a list writes at _px, so that a word never runs into the next as its value changes
		float wordWidth(const SoundItem& _i, const float _px)
		{
			if(_i.format == Format::Chokes)
				return Painter::widthV25("1,2,3,4", _px, 600);
			Cell c;
			c.parameter = _i.parameter;
			c.labels = _i.labels;
			float w = 0;
			for(int k = 0; k < c.count(); ++k)
				w = std::max(w, Painter::widthV25(wordOf(c, k), _px, 600));
			return w;
		}
	}

	// ---- the Track page: the head, the tiles or a focus or the machine list, the pads (ticket 02, v25) ----

	juce::Rectangle<int> TrackPage::titleArea(const int _section, const int _drive) const
	{
		if(m_section >= 0)
			return _section == m_section ? m_host.toPx(m_focusTitle) : juce::Rectangle<int>();
		return m_host.toPx(m_titles[static_cast<size_t>(&tileOf(_section, _drive) - Tiles)]);
	}

	juce::Rectangle<int> TrackPage::machineArrowArea(const int _direction) const
	{
		return m_host.toPx(arrowBox(_direction));
	}

	juce::Rectangle<int> TrackPage::machineNameArea() const
	{
		return m_host.toPx(m_machineName);
	}

	juce::Rectangle<int> TrackPage::machineEntryArea(const int _choice) const
	{
		for(const auto& [choice, r] : m_entries)
			if(choice == _choice)
				return m_host.toPx(r);
		return {};
	}

	juce::Rectangle<int> TrackPage::colourArea() const
	{
		return m_host.toPx(m_colour);
	}

	juce::Rectangle<int> TrackPage::padArea(const int _track) const
	{
		return m_host.toPx(padBox(juce::jlimit(0, 15, _track)));
	}

	juce::Rectangle<int> TrackPage::stepArea(const int _i) const
	{
		return m_host.toPx(stepBox(juce::jlimit(0, 15, _i)));
	}

	juce::Rectangle<int> TrackPage::lockSampleArea() const
	{
		const bool sampler = choiceOf(*trackParameter("machine")) == processor().samplerChoice();
		if(m_machines || !((m_section == SVoice && sampler) || m_section == SLayer))
			return {};
		const auto words = m_section == SVoice ? voiceFoot() : layerFoot();
		if(!words.contains("lock sample"))
			return {};
		return m_host.toPx(footWords(16, words).back());
	}

	std::vector<int> TrackPage::chosenHere() const
	{
		std::vector<int> steps;
		for(const auto& [t, s] : m_host.chosenSteps())
			if(t == track())
				steps.push_back(s);
		return steps;
	}

	juce::StringArray TrackPage::voiceFoot() const
	{
		auto words = GrainWords;
		if(!chosenHere().empty())
			words.add("lock sample");
		return words;
	}

	juce::StringArray TrackPage::layerFoot() const
	{
		auto words = processor().sampleName(Processor::layerSlot(track())).isEmpty() ? juce::StringArray{"load"}
			: LayerWords;
		if(!chosenHere().empty())
			words.add("lock sample");
		return words;
	}

	juce::Rectangle<int> TrackPage::stepPageArea(const int _page) const
	{
		return m_host.toPx(m_stepPages[static_cast<size_t>(juce::jlimit(0, 3, _page))]);
	}

	juce::Rectangle<int> TrackPage::doubleArea() const
	{
		return m_host.toPx(m_double);
	}

	juce::Rectangle<int> TrackPage::valueSlotArea(const int _section, const int _slot, const int _drive) const
	{
		return m_host.toPx(slotBox(tileOf(_section, _drive), _slot));
	}

	juce::Rectangle<int> TrackPage::machinePageArea(const int _page) const
	{
		return m_section < 0 ? juce::Rectangle<int>() : m_host.toPx(focusDot(_page, pages(m_section)).expanded(1));
	}

	juce::Rectangle<int> TrackPage::grainArea(const int _i) const
	{
		return m_host.toPx(footWords(16, GrainWords)[static_cast<size_t>(juce::jlimit(0, 2, _i))]);
	}

	juce::Rectangle<int> TrackPage::assignArea(const int _lfo) const
	{
		return m_host.toPx(m_assign[static_cast<size_t>(juce::jlimit(0, 1, _lfo))]);
	}

	juce::Rectangle<int> TrackPage::layerBlockArea() const
	{
		if(m_section == SLayer)
			return m_host.toPx(FocusDrawing);
		return m_section < 0 && !m_machines ? m_host.toPx(tileBox(tileOf(SLayer, -1))) : juce::Rectangle<int>();
	}

	juce::Rectangle<float> TrackPage::voiceDropBox() const
	{
		if(m_section == SVoice)
			return FocusDrawing;
		return m_section < 0 && !m_machines ? tileBox(tileOf(SVoice, -1)) : juce::Rectangle<float>();
	}

	juce::Rectangle<int> TrackPage::voiceArea() const
	{
		return m_host.toPx(FocusDrawing);
	}

	juce::Rectangle<int> TrackPage::sliceGridArea() const
	{
		return m_host.toPx(sliceGrid());
	}

	void TrackPage::show(const int _section, const int _page)
	{
		m_section = juce::jlimit(-1, Sections - 1, _section);
		// The voice's page is Machine's (machinePage); another section's too, kept while it shows
		m_page = m_section < 0 ? 0 : juce::jlimit(0, pages(m_section) - 1, _page);
		if(m_section >= 0)
			m_machines = false;
	}

	void TrackPage::showMachines(const bool _open)
	{
		m_machines = _open;
		if(_open)
			m_section = -1;
	}

	int TrackPage::machinePages() const
	{
		return std::max(1, (machineParameters(m_host.trackMachine(track())) + 7) / 8);
	}

	bool TrackPage::tileOff(const int _section, const int _drive) const
	{
		const auto off = [this](const char* _suffix) { return choiceOf(*trackParameter(_suffix)) == 0; };
		switch(_section)
		{
		case SLayer: return off("layer_on");
		case SDrive: return off(_drive ? "drv2_type" : "drv1_type");
		case SLfo1: return off("lfo1_target");
		case SLfo2: return off("lfo2_target");
		default: return false;
		}
	}

	juce::String TrackPage::key() const
	{
		juce::String key;
		key << m_page << "/" << m_section << "/" << (m_machines ? 1 : 0);
		return key;
	}

	juce::String TrackPage::contentKey() const
	{
		// A stage turned off or on hides or shows its tile's values; the length moves DOUBLE
		juce::String key;
		for(const auto& t : Tiles)
			key << (tileOff(t.section, t.drive) ? 1 : 0);
		key << "/" << trackLength();
		return key;
	}

	int TrackPage::pages(const int _section) const
	{
		if(_section == SVoice)
			return machinePages() + 1;
		int shown = 0;
		for(const auto& i : soundItems(_section))
			shown += i.visible && !isWord(i) ? 1 : 0;
		return std::max(1, (shown + 7) / 8);
	}

	TrackPage::TileItems TrackPage::tileItems(const int _section, const int _drive) const
	{
		TileItems t;
		for(auto i : soundItems(_section))
		{
			// A Machine its machine does not use is not its machine's
			if(i.off)
				continue;
			if(_drive >= 0)
			{
				// The drive's own, named without its number
				if(!i.parameter->getParameterID().contains(_drive ? "_drv2_" : "_drv1_"))
					continue;
				i.name = i.name.upToLastOccurrenceOf(" ", false, false);
			}
			const int k = static_cast<int>(t.items.size());
			t.items.push_back(i);
			if(isKind(i))
				t.kind = k;
			else if(isWord(i))
				t.choices.push_back(k);
			else
				t.values.push_back(k);
		}
		// An LFO's TARGET first on its line: what turns the stage on stays on its tile
		const auto target = std::find_if(t.choices.begin(), t.choices.end(), [&t](const int _k)
		{
			return t.items[static_cast<size_t>(_k)].parameter->getParameterID().endsWith("_target")
				&& t.items[static_cast<size_t>(_k)].parameter->getParameterID().contains("_lfo");
		});
		if(target != t.choices.end())
			std::rotate(t.choices.begin(), target, target + 1);
		return t;
	}

	void TrackPage::build()
	{
		m_texts.clear();
		m_rules.clear();
		m_entries.clear();
		m_titles.fill({});
		m_assign.fill({});
		m_grainBox = m_layerBox = m_focusTitle = {};
		buildHead();
		if(m_machines)
			buildMachines();
		else if(m_section >= 0)
			buildFocus();
		else
			buildTiles();
		buildSteps();
		buildPads();
	}

	void TrackPage::buildHead()
	{
		// The machine's parameter, its one control, hidden: its arrows step through the list's order, its name opens
		// the list
		SoundItem machine;
		machine.parameter = trackParameter("machine");
		machine.visible = false;
		m_host.addSoundCell(machine, Look::Name, {}, look::ink);
		for(const int d : {-1, 1})
		{
			Hit arrow;
			arrow.r = arrowBox(d);
			arrow.click = [this, d]
			{
				const auto order = machineOrder();
				auto* p = trackParameter("machine");
				const int n = static_cast<int>(order.size());
				const auto at = std::find(order.begin(), order.end(), screen::choiceOf(*p));
				// From a machine the list leaves out (OFF), its first or its last
				const int i = at != order.end() ? static_cast<int>(at - order.begin()) : d > 0 ? -1 : 0;
				const int next = order[static_cast<size_t>((i + d + n) % n)];
				m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(next)));
			};
			m_host.addHit(std::move(arrow));
		}
		m_machineName = wordHitV25(vx(MachineX), vy(HeadBase), Painter::widthV25(m_host.machineName(track()), 18, 600),
			18);
		{
			Hit name;
			name.r = m_machineName;
			name.click = [this] { showMachines(!m_machines); m_host.pageChanged(); };
			m_host.addHit(std::move(name));
		}
		// Its colour: a click lists the colours
		const int colour = processor().trackColour(track());
		m_colour = colourBox(sentence(trackColourNames()[colour]));
		{
			Hit hit;
			hit.r = m_colour;
			hit.click = [this] { m_host.chooseColour(track(), m_colour.getX(), m_colour.getBottom()); };
			m_host.addHit(std::move(hit));
		}
		m_host.watch(m_colour.getUnion({vx(NumberBox.getX()), vy(NumberBox.getY()), v25(NumberBox.getWidth()),
			v25(NumberBox.getHeight())}), [this] { return static_cast<uint64_t>(processor().trackColour(track())); });
	}

	void TrackPage::buildTiles()
	{
		for(size_t n = 0; n < std::size(Tiles); ++n)
		{
			const auto& t = Tiles[n];
			const auto items = tileItems(t.section, t.drive);
			const bool off = tileOff(t.section, t.drive);
			const auto hue = familyColour(t.section);
			const float x = vx(colX(t.col)), width = v25(span(t.cols));
			const float titleBase = vy(t.y + 22), lineBase = vy(t.y + 42);
			// Its rule and its name: a click on the name gives its section the tiles' place
			const auto title = tileTitle(t);
			const float titleW = Painter::widthV25(title, 14, 600);
			m_rules.push_back({{x, vy(t.y), width, v25(2)}, off ? OffRule : hue});
			m_texts.push_back({title, x, titleBase, 14, off ? Dim : look::ink, 600});
			m_titles[n] = wordHitV25(x, titleBase, titleW, 14);
			{
				Hit open;
				open.r = m_titles[n];
				open.cursor = juce::MouseCursor::PointingHandCursor;
				open.click = [this, s = t.section] { m_host.showFocus(s, 0); m_host.assign(m_host.press().assign); };
				open.keepsLocks = true;
				m_host.addHit(std::move(open));
			}
			// Its kind after its name: the type it plays, the Sampler's grain, the layer's sample
			const float kindX = x + titleW + v25(10);
			if(items.kind >= 0)
			{
				const auto& kind = items.items[static_cast<size_t>(items.kind)];
				m_host.addSoundCell(kind, Look::Kind, wordCell(kindX, titleBase, wordWidth(kind, 13), 13), hue, 13);
			}
			else if(t.section == SVoice && choiceOf(*trackParameter("machine")) == processor().samplerChoice())
			{
				float w = 0;
				for(const auto& g : GrainWords)
					w = std::max(w, Painter::widthV25(g, 13, 500));
				m_grainBox = wordCell(kindX, titleBase, w, 13);
				Hit grain;
				grain.r = m_grainBox;
				grain.click = [this]
				{
					m_host.select(m_grainBox.getX(), m_grainBox.getBottom(), GrainWords,
						[this](const int _i)
						{
							return static_cast<int>(vintage::grainOf(m_host.trackGrain(track()))) == _i;
						},
						[this](const int _i) { setGrain(_i); });
				};
				m_host.addHit(std::move(grain));
				m_host.watch(m_grainBox, [g = trackParameter("m9")] { return mixFloat(0, g->getValue()); });
			}
			else if(t.section == SLayer)
			{
				const auto name = processor().sampleName(Processor::layerSlot(track()));
				m_layerBox = wordCell(kindX, titleBase, Painter::widthV25(name.isEmpty() ? juce::String("no sample")
					: name, 13, 500), 13);
				Hit sample;
				sample.r = m_layerBox;
				sample.click = [this] { m_host.chooseSample(Processor::layerSlot(track())); };
				m_host.addHit(std::move(sample));
			}
			// An LFO's ASSIGN at its tile's right
			if((t.section == SLfo1 || t.section == SLfo2) && !off)
			{
				const int l = t.section == SLfo2 ? 1 : 0;
				const float w = Painter::widthV25("assign", 12, 600);
				m_assign[static_cast<size_t>(l)] = wordHitV25(x + width - w, titleBase, w, 12);
				Hit assign;
				assign.r = m_assign[static_cast<size_t>(l)];
				assign.click = [this, l] { m_host.assign(m_host.press().assign == l ? -1 : l); m_host.redraw(); };
				m_host.addHit(std::move(assign));
			}
			// Its values, a slot each in their order (a hidden one keeps its own); an off stage shows none. The
			// Sampler's grain is its kind, its Machine 9 kept off the slots
			const int capacity = t.cols * t.lines;
			const auto* grain = m_grainBox.isEmpty() ? nullptr : trackParameter("m9");
			int slot = 0;
			for(const int v : items.values)
			{
				auto item = items.items[static_cast<size_t>(v)];
				if(item.parameter == grain)
				{
					item.visible = false;
					m_host.addSoundCell(item, Look::Value, slotBox(t, 0), hue, 26);
					continue;
				}
				item.visible = item.visible && !off && slot < capacity;
				m_host.addSoundCell(item, Look::Value, slotBox(t, std::min(slot, capacity - 1)), hue, 26);
				++slot;
			}
			const int over = off ? 0 : std::max(0, slot - capacity);
			// Its choices on the line under its name, as many as its width holds, the rest behind "+n more" with the
			// values it has no slot for: their name, then their word
			float cx = 0;
			int more = 0;
			for(size_t c = 0; c < items.choices.size(); ++c)
			{
				auto item = items.items[static_cast<size_t>(items.choices[c])];
				const float wd = Painter::widthV25(item.name, 13, 500) + choiceGap(13) + wordWidth(item, 13);
				const int after = static_cast<int>(items.choices.size() - c - 1) + over;
				const float room = after > 0
					? Painter::widthV25("+" + juce::String(after + 1) + " more", 13, 500) + v25(16) : 0;
				if(more > 0 || cx + wd > width - room)
				{
					++more;
					item.visible = false;
				}
				m_host.addSoundCell(item, Look::Choice, wordCell(x + cx, lineBase, wd, 13), hue, 13);
				if(item.visible)
					cx += wd + v25(16);
			}
			more += over;
			if(more > 0)
			{
				const auto text = "+" + juce::String(more) + " more";
				m_texts.push_back({text, x + cx, lineBase, 13, look::mid, 500});
				Hit open;
				open.r = wordHitV25(x + cx, lineBase, Painter::widthV25(text, 13, 500), 13);
				open.click = [this, s = t.section] { m_host.showFocus(s, 0); m_host.assign(m_host.press().assign); };
				open.keepsLocks = true;
				m_host.addHit(std::move(open));
			}
		}
	}

	void TrackPage::buildFocus()
	{
		// The section's rule and name, a click on which brings the tiles back; its kind; all its choices; its values
		// eight a page, its pages' dots; its drawing. Moving between the tiles and a focus keeps ASSIGN armed and the
		// steps in edit, the value they aim at being in another section
		const int s = m_section;
		const auto hue = familyColour(s);
		const auto items = soundItems(s);
		const auto title = juce::String(SectionNames[s]).toUpperCase();
		const float titleW = Painter::widthV25(title, 22, 600), titleBase = vy(FocusTitle);
		m_rules.push_back({{vx(M), vy(FocusTop), v25(1568), v25(2)}, hue});
		m_texts.push_back({title, vx(M), titleBase, 22, look::ink, 600});
		m_focusTitle = wordHitV25(vx(M), titleBase, titleW, 22);
		{
			Hit back;
			back.r = m_focusTitle;
			back.click = [this] { m_host.showTiles(); m_host.assign(m_host.press().assign); };
			back.keepsLocks = true;
			m_host.addHit(std::move(back));
		}
		const int pages = this->pages(s);
		// A machine of fewer pages put on the Track shows its last
		m_page = juce::jlimit(0, pages - 1, m_page);
		std::vector<size_t> order;		// the grid's items in their slots: the voice's machine pages as they are
		float cx = 0, lineBase = vy(FocusChoices);
		for(size_t i = 0; i < items.size(); ++i)
		{
			const auto& item = items[i];
			// The kind after the name; the drive's two types, which have no one name, among its choices
			if(isKind(item) && s != SDrive)
				m_host.addSoundCell(item, Look::Kind, wordCell(vx(M) + titleW + v25(14), titleBase,
					wordWidth(item, 18), 18), hue, 18);
			else if(isWord(item))
			{
				const float wd = Painter::widthV25(item.name, 15, 500) + choiceGap(15) + wordWidth(item, 15);
				if(cx > 0 && cx + wd > v25(1568))
				{
					cx = 0;
					lineBase += v25(22);
				}
				m_host.addSoundCell(item, Look::Choice, wordCell(vx(M) + cx, lineBase, wd, 15), hue, 15);
				cx += wd + v25(24);
			}
			else if(s == SVoice ? static_cast<int>(i) < machinePages() * 8 || item.visible : item.visible)
				order.push_back(i);
			else
			{
				// Hidden: its one control kept off the screen
				auto hidden = item;
				hidden.visible = false;
				m_host.addSoundCell(hidden, Look::Thin, focusBox(0), hue);
			}
		}
		for(size_t k = 0; k < order.size(); ++k)
		{
			auto item = items[order[k]];
			const auto box = focusBox(static_cast<int>(k % 8));
			item.visible = item.visible && static_cast<int>(k / 8) == m_page;
			m_host.addSoundCell(item, Look::Thin, box, hue, 55);
		}
		for(int p = 0; p < pages && pages > 1; ++p)
		{
			Hit dot;
			dot.r = focusDot(p, pages).expanded(1);
			dot.click = [this, s, p] { m_host.showFocus(s, p); m_host.assign(m_host.press().assign); };
			dot.keepsLocks = true;
			m_host.addHit(std::move(dot));
		}
		// What its drawing depends on: its values', and the voice's Hit and samples
		{
			std::vector<const juce::RangedAudioParameter*> values;
			for(const auto& i : items)
				if(i.parameter)
					values.push_back(i.parameter);
			m_host.watch(FocusDrawing, [this, s, values]
			{
				uint64_t h = static_cast<uint64_t>(s);
				for(const auto* p : values)
					h = mixFloat(h, p->getValue());
				if(s == SVoice || s == SLayer)
				{
					const auto preview = processor().trackPreview();
					h = mix(h, (preview ? preview->serial : 0) * 2 + (processor().previewPending() ? 1 : 0));
					h = mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(track())));
					h = mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(Processor::layerSlot(track()))));
					h = mix(h, static_cast<uint64_t>(processor().sophieSound(track()) + 1));
					const auto& sl = processor().slices(track());
					h = mix(h, static_cast<uint64_t>(sl.count));
					for(int i = 0; i < sl.count; ++i)
						h = mix(h, sl.marks[static_cast<size_t>(i)]);
				}
				return h;
			});
		}

		if(s == SVoice)
		{
			const int choice = choiceOf(*trackParameter("machine"));
			// The Sampler: GRAIN's three words at the foot, LOCK SAMPLE after them
			if(choice == processor().samplerChoice())
			{
				const auto boxes = footWords(16, voiceFoot());
				for(int i = 0; i < 3; ++i)
				{
					Hit grain;
					grain.r = boxes[static_cast<size_t>(i)];
					grain.click = [this, i] { setGrain(i); };
					m_host.addHit(std::move(grain));
				}
				if(boxes.size() > 3)
				{
					Hit lock;
					lock.r = boxes[3];
					lock.keepsLocks = true;
					lock.click = [this] { m_host.pickSample(chosenHere(), SampleLock); };
					m_host.addHit(std::move(lock));
				}
				m_host.watch(boxes[0].getUnion(boxes[2]),
					[g = trackParameter("m9")] { return mixFloat(0, g->getValue()); });
			}
			// SOPHIE: its 16 factory sounds, a click on the drawing lists them (Machine 1-20 as each sets them)
			if(choice == processor().sophieChoice())
			{
				Hit sound;
				sound.r = FocusDrawing;
				sound.click = [this]
				{
					juce::StringArray names;
					for(const char* n : sophie::SoundNames)
						names.add(n);
					m_host.select(FocusDrawing.getX(), 0, names,
						[this](const int _i) { return processor().sophieSound(track()) == _i; },
						[this](const int _i) { processor().setSophieSound(track(), _i); m_host.redraw(); });
					// In the drawing's place, which shows the sound: its sounds from its top left (ticket 40)
					m_host.selectInPlace("sound", FocusDrawing.getX(), FocusDrawing.getY() + 4, 12, FocusDrawing);
				};
				m_host.addHit(std::move(sound));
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
					const float gridX = FocusDrawing.getRight() - 1.5f - Painter::textWidth("grid", Px{12});
					m_host.select(gridX, 0, {"2", "4", "8", "16", "32", "64"},
						[](int) { return false; }, [this](const int _i) { setEvenSlices(2 << _i); m_host.redraw(); });
					// Dropped from GRID, its word kept where the drawing writes it (ticket 40)
					m_host.selectInPlace("grid", gridX, FocusDrawing.getBottom() - 1.8f, 12, sliceGrid());
				};
				Hit edit;
				edit.r = FocusDrawing;
				edit.cursor = juce::MouseCursor::IBeamCursor;
				edit.press = [this] { m_sliceMark = sliceMarkAt(m_host.press().down.x); };
				edit.click = [this]
				{
					auto sl = processor().slices(track());
					if(m_sliceMark >= 0)
						return;
					if(sl.count >= Slices::Max - 1)
					{
						m_host.toast(juce::String(Slices::Max) + " slices at most", true);
						return;
					}
					sl.marks[static_cast<size_t>(sl.count++)] = sliceFrameAt(m_host.press().down.x);
					processor().setSlices(track(), sl);
					m_host.redraw();
				};
				edit.drag = [this](float, float)
				{
					if(m_sliceMark < 0)
						return;
					auto sl = processor().slices(track());
					const auto i = static_cast<size_t>(m_sliceMark);
					const uint32_t low = m_sliceMark > 0 ? sl.marks[i - 1] + 1 : 1;
					const uint32_t high = m_sliceMark + 1 < sl.count ? sl.marks[i + 1] - 1
						: std::numeric_limits<uint32_t>::max();
					sl.marks[i] = std::clamp(sliceFrameAt(m_host.press().last.x), low, std::max(low, high));
					processor().setSlices(track(), sl);
				};
				edit.end = [this] { m_sliceMark = -1; };
				edit.doubleClick = [this]
				{
					const int at = sliceMarkAt(m_host.press().down.x);
					if(at < 0)
						return;
					auto sl = processor().slices(track());
					std::copy(sl.marks.begin() + at + 1, sl.marks.begin() + sl.count, sl.marks.begin() + at);
					--sl.count;
					processor().setSlices(track(), sl);
					m_host.redraw();
				};
				m_host.addHit(std::move(edit));
				m_host.addHit(std::move(grid));
			}
			// Elsewhere a click plays the Hit drawn (ticket 37)
			else
			{
				Hit listen;
				listen.r = FocusDrawing;
				listen.click = [this] { processor().auditionPreview(); };
				m_host.addHit(std::move(listen));
			}
		}
		// The layer: LOAD and CLEAR at the foot
		if(s == SLayer)
		{
			const int slot = Processor::layerSlot(track());
			const auto words = layerFoot();
			const auto boxes = footWords(16, words);
			Hit load;
			load.r = boxes[0];
			load.click = [this, slot] { m_host.chooseSample(slot); };
			m_host.addHit(std::move(load));
			if(words.contains("clear"))
			{
				Hit clear;
				clear.r = boxes[1];
				clear.click = [this, slot] { processor().clearSample(slot); m_host.pageChanged(); };
				m_host.addHit(std::move(clear));
			}
			if(words.contains("lock sample"))
			{
				Hit lock;
				lock.r = boxes.back();
				lock.keepsLocks = true;
				lock.click = [this] { m_host.pickSample(chosenHere(), SampleLayerLock); };
				m_host.addHit(std::move(lock));
			}
		}
		// An LFO's ASSIGN at the foot
		if(s == SLfo1 || s == SLfo2)
		{
			const int l = s == SLfo2 ? 1 : 0;
			m_assign[static_cast<size_t>(l)] = footWords(16, {"assign"})[0];
			Hit assign;
			assign.r = m_assign[static_cast<size_t>(l)];
			assign.click = [this, l] { m_host.assign(m_host.press().assign == l ? -1 : l); m_host.redraw(); };
			m_host.addHit(std::move(assign));
		}
	}

	std::vector<int> TrackPage::machineOrder() const
	{
		// Each family in the order its first machine comes, its machines in theirs; Off and the machines without a
		// name left out
		const auto& machines = processor().machines();
		std::vector<juce::String> families;
		for(const auto& m : machines)
			if(const char* f = names::family(m); f && names::machine(m)
				&& std::find(families.begin(), families.end(), f) == families.end())
				families.emplace_back(f);
		std::vector<int> order;
		for(const auto& f : families)
			for(size_t i = 0; i < machines.size(); ++i)
			{
				const char* family = names::family(machines[i]);
				if(family && names::machine(machines[i]) && f == family)
					order.push_back(static_cast<int>(i));
			}
		return order;
	}

	juce::String TrackPage::holds(const int _track) const
	{
		const auto& machine = m_host.trackMachine(_track);
		if(machine == Sampler)
			return processor().sampleName(_track);
		const char* family = names::family(machine);
		return family ? juce::String(family) : juce::String();
	}

	void TrackPage::buildMachines()
	{
		// A family's name over its machines, a column of twenty at most; a short family under the one before it,
		// two lines on, where both fit in a column. The one played underlined; a click loads one and closes the list
		const auto& machines = processor().machines();
		const int played = choiceOf(*trackParameter("machine"));
		m_rules.push_back({{vx(M), vy(ListTop), v25(1568), v25(2)}, look::ink});
		const auto order = machineOrder();
		int col = 0, row = 0, lastCol = -1, lastRows = 0;
		bool lastWide = true;
		for(size_t i = 0; i < order.size();)
		{
			const juce::String family = names::family(machines[static_cast<size_t>(order[i])]);
			size_t end = i;
			while(end < order.size() && family == names::family(machines[static_cast<size_t>(order[end])]))
				++end;
			const int count = static_cast<int>(end - i), cols = (count + ListRows - 1) / ListRows;
			if(!lastWide && cols == 1 && lastRows + 2 + count <= ListRows)
			{
				col = lastCol;
				row = lastRows + 2;
			}
			else
			{
				col = lastCol + 1;
				row = 0;
			}
			m_texts.push_back({family, vx(colX(col)), vy(ListTop + 24 + static_cast<float>(row) * ListLine), 12,
				look::mid, 600});
			for(int k = 0; k < count; ++k)
			{
				const int choice = order[i + static_cast<size_t>(k)];
				const float x = colX(col + k / ListRows), base = ListTop + 52 + static_cast<float>(row + k % ListRows)
					* ListLine;
				const bool on = choice == played;
				m_texts.push_back({names::machine(machines[static_cast<size_t>(choice)]), vx(x), vy(base), 13,
					look::ink, on ? 600 : 500});
				if(on)
					m_rules.push_back({{vx(x), vy(base + 3), Painter::widthV25(m_texts.back().text, 13, 600), v25(1)},
						look::ink});
				const juce::Rectangle<float> r{vx(x - 6), vy(base - 18), v25(C + 12), v25(ListLine)};
				m_entries.emplace_back(choice, r);
				Hit pick;
				pick.r = r;
				pick.click = [this, choice]
				{
					auto* p = trackParameter("machine");
					m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(choice)));
					showMachines(false);
					m_host.pageChanged();
				};
				m_host.addHit(std::move(pick));
			}
			lastCol = col + cols - 1;
			lastRows = row + std::min(count, ListRows);
			lastWide = cols > 1;
			i = end;
		}
	}

	void TrackPage::buildPads()
	{
		// A press on a pad selects its Track, which every page then shows; what it shows changes without a layout
		for(int k = 0; k < 16; ++k)
		{
			Hit pad;
			pad.r = padBox(k);
			pad.press = [this, k] { m_host.showTrack(k); };
			m_host.addHit(std::move(pad));
			m_host.watch(padBox(k), [this, k, machine = m_host.trackParameter("machine", k)]
			{
				uint64_t h = mix(0, k == track() ? 1 : 0);
				h = mix(h, m_host.sounding(k) ? 1 : 0);
				h = mix(h, static_cast<uint64_t>(processor().trackColour(k)));
				h = mix(h, static_cast<uint64_t>(choiceOf(*machine)));
				return mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(k)));
			});
		}
	}

	int TrackPage::trackLength() const
	{
		return m_host.pattern().trackLength[static_cast<size_t>(track())];
	}

	void TrackPage::buildSteps()
	{
		// The head: the pages of 16 steps, a click showing one, and lengthening the Track to its end where it is past
		// the length; DOUBLE, the steps played again after themselves with all they hold, up to 64
		float x = vx(colX(7)) + Painter::widthV25("steps", 13, 500) + v25(12);
		for(int pg = 0; pg < 4; ++pg)
		{
			const float w = Painter::widthV25(stepPageLabel(pg), 13, 600);
			m_stepPages[static_cast<size_t>(pg)] = wordHitV25(x, vy(StepsHeadBase), w, 13);
			Hit page;
			page.r = m_stepPages[static_cast<size_t>(pg)];
			// A right click: COPY its 16 steps, PASTE those copied over them, each step with its Locks (ticket 40 of
			// the v2 map: a pattern grown by a page copied)
			page.right = true;
			page.press = [this, pg, r = page.r]
			{
				if(!m_host.press().mods.isPopupMenu())
					return;
				juce::StringArray items{"copy page"};
				if(m_pageClip)
					items.add("paste page");
				m_host.select(r.getX(), r.getBottom(), items, [](int) { return false; }, [this, pg](const int _i)
				{
					if(_i == 0)
					{
						m_pageClip = std::make_unique<Pattern>(m_host.pattern());
						m_pageClipTrack = track();
						m_pageClipPage = pg;
						m_host.toast("Steps " + juce::String(pg * 16 + 1) + "-" + juce::String(pg * 16 + 16)
							+ " of Track " + juce::String(track() + 1) + " copied");
						return;
					}
					const Pattern from = *m_pageClip;
					const int to = track();
					m_host.editPattern([&](Pattern& _p)
					{
						_p.copyStepsFrom(from, m_pageClipTrack, m_pageClipPage * 16, to, pg * 16, 16);
						auto& length = _p.trackLength[static_cast<size_t>(to)];
						length = std::max<int>(length, pg * 16 + 16);
					});
				});
			};
			page.click = [this, pg]
			{
				if(m_host.press().mods.isPopupMenu())
					return;
				if(pg * 16 >= trackLength())
					m_host.editPattern([&](Pattern& _p)
					{
						_p.trackLength[static_cast<size_t>(track())] = pg * 16 + 16;
					});
				m_host.showStepPage(pg);
			};
			m_host.addHit(std::move(page));
			x += w + v25(14);
		}
		const int length = trackLength();
		m_double = wordHitV25(vx(colX(10) + 86) + Painter::widthV25(juce::String(length), 13, 600) + v25(12),
			vy(StepsHeadBase), Painter::widthV25("double", 13, 600), 13);
		if(length * 2 <= SeqSteps)
		{
			Hit twice;
			twice.r = m_double;
			twice.click = [this]
			{
				const int t = track();
				m_host.editPattern([t](Pattern& _p) { _p.doubleTrack(t); });
			};
			m_host.addHit(std::move(twice));
		}

		// The steps of the page shown: a press sets or clears the trig and a drag paints the same over the cells it
		// crosses; the right button chooses the step for Locks, and a drag several, or releases them. Each repainted
		// when what it shows changes: its trig, the length, chosen, playing, the sections it locks
		for(int i = 0; i < 16; ++i)
		{
			Hit step;
			step.r = stepBox(i);
			step.keepsLocks = true;
			step.right = true;
			step.press = [this, i]
			{
				const int n = m_host.stepPage() * 16 + i;
				const bool lock = m_host.press().mods.isPopupMenu();
				m_paint = {lock, lock ? !m_host.stepChosen(track(), n) : !m_host.pattern().step(track(), n).trig, i};
				paintStep(n);
			};
			step.drag = [this](float, float)
			{
				const float x0 = vx(M), pitch = v25(StepW + 8);
				const int q = juce::jlimit(0, 15, static_cast<int>((m_host.press().last.x - x0) / pitch));
				for(int j = std::min(q, m_paint.last); j <= std::max(q, m_paint.last); ++j)
					paintStep(m_host.stepPage() * 16 + j);
				m_paint.last = q;
			};
			m_host.addHit(std::move(step));
			// (The steps chosen and the length are the layout's: a change of either lays out again)
			m_host.watch(stepBox(i).expanded(v25(4)), [this, i]
			{
				const int n = m_host.stepPage() * 16 + i, t = track();
				uint64_t h = mix(0, m_host.pattern().step(t, n).trig ? 1 : 0);
				h = mix(h, processor().playingStep(t) == n ? 1 : 0);
				return mix(h, lockedSections(n));
			});
		}
	}

	void TrackPage::paintStep(const int _step)
	{
		if(m_paint.lock)
		{
			m_host.chooseStep(track(), _step, m_paint.to);
			return;
		}
		if(m_host.pattern().step(track(), _step).trig == m_paint.to)
			return;
		// A trig set has the highest velocity (t-ui-spec, direct trig editing)
		m_host.editPattern([&](Pattern& _p) { _p.setTrig(track(), _step, m_paint.to, 127); });
	}

	int TrackPage::lockSection(const int _parameter) const
	{
		// Built at the first call, from the sections' values by their IDs' suffix, the same on every Track; a suffix
		// no section lists (Machine 1-24 and a machine's own) the voice's
		if(m_sections.empty())
		{
			std::map<juce::String, int> bySuffix;
			for(int s = 0; s < Sections; ++s)
				for(const auto& item : soundItems(s))
					if(item.parameter)
						bySuffix[item.parameter->getParameterID().fromFirstOccurrenceOf("_", false, false)] = s;
			const auto& all = processor().getParameters();
			m_sections.assign(all.size(), -1);
			for(int i = 0; i < all.size(); ++i)
			{
				const auto* p = dynamic_cast<const juce::RangedAudioParameter*>(all[i]);
				const auto id = p ? p->getParameterID() : juce::String();
				if(!id.startsWithChar('t') || !id.containsChar('_'))
					continue;
				const auto s = bySuffix.find(id.fromFirstOccurrenceOf("_", false, false));
				m_sections[static_cast<size_t>(i)] = static_cast<int8_t>(s != bySuffix.end() ? s->second : SVoice);
			}
		}
		return _parameter >= 0 && _parameter < static_cast<int>(m_sections.size())
			? m_sections[static_cast<size_t>(_parameter)] : -1;
	}

	uint32_t TrackPage::lockedSections(const int _step) const
	{
		return screen::lockedSections(m_host.pattern(), track(), _step, m_host);
	}

	void TrackPage::drawSteps(Painter& _p)
	{
		// The head: STEPS and its pages, the one shown underlined, those past the length dim; the length; DOUBLE,
		// dim where the steps would pass 64
		const int length = trackLength(), shown = m_host.stepPage();
		_p.textV25(vx(colX(7)), vy(StepsHeadBase), "steps", 13, look::mid);
		for(int pg = 0; pg < 4; ++pg)
		{
			const auto label = stepPageLabel(pg);
			const bool on = pg == shown, used = pg * 16 < length;
			const float x = m_stepPages[static_cast<size_t>(pg)].getX();
			_p.textV25(x, vy(StepsHeadBase), label, 13, on || used ? look::ink : look::low, on ? 600 : 500);
			if(on)
				_p.rect(x, vy(StepsHeadBase + 3), Painter::widthV25(label, 13, 600), v25(1), look::ink);
		}
		_p.textV25(vx(colX(10) + 40), vy(StepsHeadBase), "length", 13, look::mid);
		_p.textV25(vx(colX(10) + 86), vy(StepsHeadBase), juce::String(length), 13, look::ink, 600);
		_p.textV25(m_double.getX(), vy(StepsHeadBase), "double", 13, length * 2 <= SeqSteps ? look::mid : look::low,
			600);

		// The steps: a trig filled, an empty step outlined, past the length dim; chosen for Locks a red bar across its
		// top, as a pad carries its Track's colour; a mark for each section the step locks, in its family's colour;
		// under them a band for each beat of four and the numbers; the step playing half lit, a green line under it
		const auto& pattern = m_host.pattern();
		const int t = track(), playing = processor().playingStep(t);
		const juce::Colour filled{0xffF2F2EE}, filledPast{0xff5A5A58}, edge{0xff5A5A58}, lit{0xff3A3A38};
		for(int i = 0; i < 16; ++i)
		{
			const int n = shown * 16 + i;
			const auto b = stepBox(i);
			if(i % 4 == 0)
				_p.rect(b.getX(), vy(NumbersY), v25(4 * StepW + 3 * 8), v25(NumberH), look::hair, v25(2));
			_p.textV25(b.getCentreX(), vy(NumbersY + 12), juce::String(n + 1), 13, look::mid, 600, Align::Centre);
			if(_p.misses(b.expanded(v25(3))))
				continue;
			const bool past = n >= length;
			if(pattern.step(t, n).trig)
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), past ? filledPast : filled, v25(3));
			else
			{
				if(n == playing)
					_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), lit, v25(3));
				const auto r = b.reduced(v25(0.5f));
				_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(), past ? OffRule : edge, v25(3), v25(1));
			}
			if(m_host.stepChosen(t, n))
				_p.rect(b.getX(), b.getY(), b.getWidth(), v25(4), colour::lock, v25(1.5f));
			const auto sections = lockedSections(n);
			for(int s = 0, k = 0; s < Sections; ++s)
				if(sections & 1u << s)
					_p.rect(b.getX() + v25(6 + 14 * static_cast<float>(k++)), vy(StepsY + 20), v25(10), v25(3),
						familyColour(s));
			if(n == playing)
				_p.rect(b.getX(), vy(StepsY + 29), b.getWidth(), v25(2), look::green);
		}
	}

	void TrackPage::setGrain(const int _grain)
	{
		// Machine 9 in the middle of each third
		auto& g = *trackParameter("m9");
		const bool toClean = _grain == 2 && !vintage::isDt2(m_host.trackGrain(track()));
		m_host.setNormalised(g, g.convertTo0to1(static_cast<float>(vintage::GrainValues[static_cast<size_t>(_grain)])));
		// CLEAN from another grain starts in ONESHOT: Machine 3 was the ROM player's HOLD, which a set may hold above
		// 0, where it would read as another MODE
		if(toClean)
			m_host.setNormalised(*trackParameter("m3"), 0);
		// A Sampler saved before the grains holds 0 there: 6 bits, linear, 100 Hz. VINTAGE takes the new Sampler's
		// values instead, in the same click
		const char* own[]{"m10", "m11", "m12"};
		bool unset = true;
		for(const char* id : own)
			unset = unset && trackParameter(id)->getValue() == 0.0f;
		if(_grain == 1 && unset)
		{
			const auto d = allDefaults(Sampler);
			for(int k = 0; k < 3; ++k)
			{
				auto& p = *trackParameter(own[k]);
				m_host.setNormalised(p, p.convertTo0to1(static_cast<float>(d[static_cast<size_t>(vintage::BitsSlot + k)])));
			}
		}
		m_host.redraw();
	}

	void TrackPage::draw(Painter& _p)
	{
		// The head: the Track's number in its colour; the machine's arrows, its name (underlined while its list is
		// open) and its family; its colour
		const int colour = processor().trackColour(track());
		const auto trackInk = trackHue(colour).c[0];
		{
			const auto b = juce::Rectangle<float>(vx(NumberBox.getX()), vy(NumberBox.getY()), v25(NumberBox.getWidth()),
				v25(NumberBox.getHeight()));
			_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), trackInk);
			_p.textV25(b.getCentreX(), b.getCentreY() + v25Cap(13) / 2, juce::String(track() + 1), 13, look::black, 600,
				Align::Centre);
		}
		_p.textV25(vx(M + 36), vy(ArrowBase), juce::String::fromUTF8("\xe2\x80\xb9"), 22, look::mid);
		_p.textV25(vx(M + 54), vy(ArrowBase), juce::String::fromUTF8("\xe2\x80\xba"), 22, look::mid);
		const auto machine = m_host.machineName(track());
		_p.textV25(vx(MachineX), vy(HeadBase), machine, 18, look::ink, 600);
		if(m_machines)
			_p.rect(vx(MachineX), vy(HeadBase + 3), Painter::widthV25(machine, 18, 600), v25(1), look::ink);
		// After it what it holds, as its pad says
		if(const auto held = holds(track()); held != machine)
		{
			const float x = vx(MachineX) + Painter::widthV25(machine, 18, 600) + v25(10);
			_p.textV25(x, vy(HeadBase), fit(held, 13, vx(colX(3) - 16) - x), 13, look::mid);
		}
		_p.textV25(vx(colX(3)), vy(ColourBase), "colour", 13, look::mid);
		_p.rect(vx(colX(3) + 46), vy(68), v25(10), v25(10), trackInk, v25(2));
		_p.textV25(vx(colX(3) + 62), vy(ColourBase), sentence(trackColourNames()[colour]), 13, look::ink, 600);

		// What build laid out: rules and words
		for(const auto& r : m_rules)
			_p.rect(r.r.getX(), r.r.getY(), r.r.getWidth(), r.r.getHeight(), r.colour);
		for(const auto& t : m_texts)
			_p.textV25(t.x, t.baseline, t.text, t.px, t.colour, t.weight);
		// The kinds that are no parameter's word: the Sampler's grain, the layer's sample
		const auto kindBase = [](const juce::Rectangle<float>& _r) { return _r.getCentreY() + v25Cap(13) / 2; };
		if(!m_grainBox.isEmpty())
			_p.textV25(m_grainBox.getX(), kindBase(m_grainBox),
				GrainWords[static_cast<int>(vintage::grainOf(m_host.trackGrain(track())))], 13, familyColour(SVoice));
		if(!m_layerBox.isEmpty())
		{
			const auto name = processor().sampleName(Processor::layerSlot(track()));
			_p.textV25(m_layerBox.getX(), kindBase(m_layerBox), name.isEmpty() ? juce::String("no sample") : name, 13,
				tileOff(SLayer, -1) ? Dim : familyColour(SLayer));
		}
		// ASSIGN, lit while armed
		for(int l = 0; l < 2; ++l)
		{
			const auto& r = m_assign[static_cast<size_t>(l)];
			if(r.isEmpty())
				continue;
			const bool armed = m_host.assigning() == l;
			if(m_section < 0)
			{
				const float w = Painter::widthV25("assign", 12, 600), base = r.getCentreY() + v25Cap(12) / 2;
				_p.textV25(r.getCentreX() - w / 2, base, "assign", 12, armed ? familyColour(SLfo1) : look::mid,
					armed ? 600 : 500);
				if(armed)
					_p.rect(r.getCentreX() - w / 2, base + v25(3), w, v25(1), familyColour(SLfo1));
			}
			else
				_p.words(vx(16), vy(FocusFoot), {"assign"}, armed ? 0 : -1, Px{16}, familyColour(m_section), WordGap);
		}

		if(m_section >= 0 && !m_machines)
		{
			const int s = m_section;
			drawSoundSection(_p, s, FocusDrawing);
			// The words at the foot that are not a parameter's: GRAIN, LOAD and CLEAR
			if(s == SVoice && choiceOf(*trackParameter("machine")) == processor().samplerChoice())
				_p.words(vx(16), vy(FocusFoot), voiceFoot(),
					static_cast<int>(vintage::grainOf(m_host.trackGrain(track()))), Px{16}, familyColour(s), WordGap);
			if(s == SLayer)
				_p.words(vx(16), vy(FocusFoot), layerFoot(), -1, Px{16}, familyColour(s), WordGap);
			const int pages = this->pages(s);
			for(int p = 0; p < pages && pages > 1; ++p)
			{
				const auto d = focusDot(p, pages);
				_p.dot(d.getCentreX(), d.getCentreY(), v25(5), p == m_page ? look::mid : look::black, look::mid,
					v25(1));
			}
		}

		drawSteps(_p);

		// The pads: a frame; the Track's colour on top, full for the Track selected; its number and its light, lit
		// while its voice sounds; its machine; what it holds (its sample, else its machine's family)
		for(int k = 0; k < 16; ++k)
			drawPad(_p, m_host, k, false);
	}

	std::vector<TrackPage::SoundItem> TrackPage::soundItems(const int _section) const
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
			// amount, REPEAT GAP's sync and note (the Sampler's Machine 8, a CRUNCH 12 machine's Machine 7). What
			// does nothing is not shown (ticket 40): a Machine its machine does not use; a Machinedrum voice's NOTE,
			// which plays no pitch of it (Engine::setNote), KEY where the filter's or the layer's key track reads it
			const auto& machine = m_host.trackMachine(track());
			const auto fold = tuneFold(machine, m_host.trackGrain(track()));
			const bool key = keyOnly(machine);
			const bool keyRead = choiceOf(*t("flt_key")) != 0
				|| (choiceOf(*t("layer_on")) != 0 && choiceOf(*t("layer_note")) != 0);
			const bool gaps = Engine::repeatsInNotes(machine), sync = choiceOf(*t("gap_sync")) != 0;
			const int gapSlot = machine == Sampler ? 8 : 7;
			for(int page = 0; page < machinePages(); ++page)
			{
				const auto labels = machineLabels(machine, page, m_host.samplerPage(track()));
				for(int i = 0; i < 8; ++i)
				{
					const int n = page * 8 + i + 1;
					const auto& l = labels[static_cast<size_t>(i)];
					auto& item = add("m" + juce::String(n), l.isEmpty() ? "m" + juce::String(n) : l.toLowerCase(),
						n == 1 ? Icon::Tune : Icon::Level, "m");
					item.off = l.isEmpty();
					item.visible = !item.off && !(n == fold.slot + 1 && fold.reference >= 0)
						&& !(gaps && sync && n == gapSlot);
				}
			}
			auto& pitch = add("note", key ? "key" : "pitch", Icon::Tune, "m");
			pitch.format = Format::Pitch;
			pitch.visible = !key || keyRead;
			if(fold.reference >= 0)
			{
				// TUNE's distance from its reference in whole semitones; what is left of it, which TUNE keeps once
				// PITCH is touched (half a semitone of SOPHIE's, under one of VINTAGE's 3/8)
				pitch.tune = t("m" + juce::String(fold.slot + 1));
				const int d = choiceOf(*pitch.tune) - fold.reference;
				pitch.shift = juce::roundToInt(d * fold.semitones);
				pitch.tuneTo = fold.reference + juce::roundToInt(d - pitch.shift / fold.semitones);
				pitch.tuneReference = fold.reference;
				pitch.bound = fold.bound;
			}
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
			const auto type = static_cast<FilterType>(m_host.choiceOf(t("flt_type")->getParameterID()));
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
			add("flt_type", "type", Icon::Choice, "f");	// on the first page (ticket 40)
			add("fenv_depth", "env amt", Icon::Depth, "f");
			const char* ids[]{"fenv_delay", "fenv_attack", "fenv_decay", "fenv_sustain", "fenv_release"};
			const char* names[]{"delay", "attack", "decay", "sustain", "release"};
			const Icon icons[]{Icon::Delay, Icon::Attack, Icon::Decay, Icon::Sustain, Icon::Release};
			for(int i = 0; i < 5; ++i)
				add(ids[i], names[i], icons[i], "fe");
			add("fenv_reset", "env retrig", Icon::Choice, "f");
			break;
		}
		case SAmp:
		{
			// The times its mode has (AHD or ADSR), the others hidden, greyed while AMP ENV is off: a Machinedrum
			// voice keeps its own
			add("level", "level", Icon::Level, "a");
			add("pan", "pan", Icon::Pan, "a").format = Format::Pan;
			add("accent", "accent", Icon::Level, "a");
			add("amp_on", "amp env", Icon::Choice, "a");
			const bool adsr = m_host.choiceOf(t("amp_mode")->getParameterID()) == 1;
			const char* ids[]{"amp_attack", "amp_hold", "amp_decay", "amp_sustain", "amp_release"};
			const char* names[]{"attack", "hold", "decay", "sustain", "release"};
			const Icon icons[]{Icon::Attack, Icon::Hold, Icon::Decay, Icon::Sustain, Icon::Release};
			const bool ahd[]{true, true, true, false, false}, adsrs[]{true, false, true, true, true};
			for(int i = 0; i < 5; ++i)
				add(ids[i], names[i], icons[i], "ae").visible = adsr ? adsrs[i] : ahd[i];
			auto& mode = add("amp_mode", "mode", Icon::Choice, "ae");
			mode.labels = {"ahd", "adsr"};
			break;
		}
		case SEq:
		{
			// The values its type has, named by it (3 BAND's six)
			const int type = m_host.choiceOf(t("band_type")->getParameterID());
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
			// the Track it aims at; LFO 2 aims at no LFO), its shape and SYNC; greyed while it aims nowhere, TARGET
			// staying live, being what turns it on
			const int l = _section == SLfo2 ? 1 : 0;
			const juce::String pre = "lfo" + juce::String(l + 1) + "_", sec = "l" + juce::String(l + 1);
			const bool sync = m_host.choiceOf(t(pre + "sync")->getParameterID()) != 0;
			add(pre + "speed", "rate", Icon::Tune, sec).visible = sync;
			add(pre + "hz", "rate", Icon::Tune, sec).visible = !sync;
			add(pre + "feel", "feel", Icon::Choice, sec);
			add(pre + "mode", "trig mode", Icon::Choice, sec);
			add(pre + "depth", "depth", Icon::Depth, sec);
			auto& track = add(pre + "track", "on track", Icon::Choice, sec);
			track.labels.add("own");
			for(int i = 1; i <= 16; ++i)
				track.labels.add(juce::String(i));
			const auto aim = static_cast<LfoTarget>(m_host.choiceOf(t(pre + "target")->getParameterID()));
			track.visible = !(!l && aimsAtLfo(aim));
			auto& target = add(pre + "target", "target", Icon::Cutoff, "");
			const int aimed = m_host.choiceOf(t(pre + "track")->getParameterID()) - 1;
			target.labels = targetLabels(*dynamic_cast<const juce::AudioParameterChoice*>(target.parameter),
				m_host.trackMachine(aimed < 0 ? m_host.track() : aimed),
				m_host.samplerPage(aimed < 0 ? m_host.track() : aimed));
			if(l)
				target.labels.removeRange(static_cast<int>(LfoTarget::Lfo2Speed), 2);
			auto& shape = add(pre + "shape", "wave", Icon::Shape, sec);
			shape.labels = ShapeWords;
			auto& syncWords = add(pre + "sync", "sync", Icon::Choice, "");
			syncWords.labels = {"hz", "sync"};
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


	bool TrackPage::slicing() const
	{
		const auto* sample = processor().trackSample(track());
		if(!sample || sample->pcm.empty()
			|| m_host.choiceOf(trackParameter("machine")->getParameterID()) != processor().samplerChoice())
			return false;
		const auto page = m_host.samplerPage(track());
		return vintage::isDt2(page.grain) && Dt2Player::modeOf(page.mode) == Dt2Player::SliceMode;
	}

	uint32_t TrackPage::sliceFrameAt(const float _x) const
	{
		const auto frames = static_cast<uint32_t>(processor().trackSample(track())->pcm.size());
		const float u = std::clamp((_x - FocusDrawing.getX()) / FocusDrawing.getWidth(), 0.0f, 1.0f);
		return std::clamp(static_cast<uint32_t>(std::lround(u * static_cast<float>(frames))), 1u,
			std::max(1u, frames - 1));
	}

	int TrackPage::sliceMarkAt(const float _x) const
	{
		const auto frames = static_cast<float>(processor().trackSample(track())->pcm.size());
		const auto& s = processor().slices(track());
		int best = -1;
		float nearest = 1.0f;	// mm
		for(int i = 0; i < s.count; ++i)
		{
			const float x = FocusDrawing.getX()
				+ static_cast<float>(s.marks[static_cast<size_t>(i)]) / frames * FocusDrawing.getWidth();
			if(std::abs(x - _x) <= nearest)
			{
				nearest = std::abs(x - _x);
				best = i;
			}
		}
		return best;
	}

	void TrackPage::setEvenSlices(const int _slices)
	{
		const auto frames = static_cast<uint64_t>(processor().trackSample(track())->pcm.size());
		Slices s;
		for(int k = 1; k < _slices && k < Slices::Max; ++k)
			s.marks[static_cast<size_t>(s.count++)] = static_cast<uint32_t>(frames * static_cast<uint64_t>(k)
				/ static_cast<uint64_t>(_slices));
		processor().setSlices(track(), s);
	}

	void TrackPage::drawSoundSection(Painter& _p, const int _section, const juce::Rectangle<float> _r)
	{
		const auto col = familyColour(_section);
		const auto v = [this](const juce::String& _s) { return trackParameter(_s)->getValue(); };
		const float x = _r.getX(), y = _r.getY(), w = _r.getWidth(), h = _r.getHeight(), cy = _r.getCentreY();
		const bool big = h > 20;	// the focus' drawing, which holds texts
		const auto curve = [&](const std::vector<juce::Point<float>>& _pts) { _p.poly(_pts, col, 0.73f); };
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
			if(m_host.choiceOf(trackParameter("machine")->getParameterID()) == processor().samplerChoice())
			{
				sample = processor().trackSample(track());
				const auto grain = vintage::grainOf(m_host.trackGrain(track()));
				if(grain == vintage::Grain::Vintage)
					span = Dt2Player::Span{vintage::startOf(plain("m5")), vintage::endOf(plain("m6"))};
				else if(grain == vintage::Grain::Dt2 && sample)
					span = Dt2Player::span(plain("m3") << 8, plain("m4") << 8, plain("m5") << 8, plain("m6") << 8,
						&processor().slices(track()), static_cast<uint32_t>(sample->pcm.size()));
			}
			else if(plain("layer_on") != 0)
			{
				sample = processor().trackSample(Processor::layerSlot(track()));
				span = Dt2Player::span(0, plain("layer_loop") << 8, plain("layer_start") << 8,
					plain("layer_length") << 8);
			}
			samples(sample, span);
			// The Sampler's file in the drawing's corner, or what it lacks (a factory sample without the image)
			if(big && m_host.choiceOf(trackParameter("machine")->getParameterID()) == processor().samplerChoice())
			{
				const auto name = processor().sampleName(track());
				_p.text(x, y + Painter::capOf(Px{12}), name.isEmpty() ? juce::String("no sample") : name, Px{12},
					name.isEmpty() ? look::mid : col, 500);
			}
			if(big && sample && slicing())
			{
				const auto& sl = processor().slices(track());
				for(int i = 0; i < sl.count; ++i)
				{
					const float mx = x + static_cast<float>(sl.marks[static_cast<size_t>(i)])
						/ static_cast<float>(sample->pcm.size()) * w;
					_p.line(mx, y, mx, _r.getBottom(), look::mid, 0.2f);
				}
				_p.text(_r.getRight() - 1.5f, _r.getBottom() - 1.8f, "grid", Px{12}, look::ink, 500, Align::Right);
			}
			if(const auto preview = processor().trackPreview(); preview && !preview->mid.empty())
			{
				const auto& mid = preview->mid;
				const float a = h / 2 - 0.5f;
				const size_t columns = static_cast<size_t>(std::max(1, juce::roundToInt(w / 0.4f)));
				const auto ink = processor().previewPending() ? look::low : col;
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
			if(big && m_host.choiceOf(trackParameter("machine")->getParameterID()) == processor().sophieChoice())
			{
				const int sound = processor().sophieSound(track());
				_p.text(_r.getCentreX(), cy + 2, sound < 0 ? juce::String("edited")
					: sentence(sophie::SoundNames[static_cast<size_t>(sound)]), Px{20}, look::ink, 600, Align::Centre);
			}
			break;
		}
		case SLayer:
			if(!samples(processor().trackSample(Processor::layerSlot(track())),
				Dt2Player::span(0, plain("layer_loop") << 8, plain("layer_start") << 8, plain("layer_length") << 8)))
				_p.line(x, cy, x + w, cy, look::low, 0.33f);
			break;
		case SFilter:
		{
			const auto type = static_cast<FilterType>(m_host.choiceOf(trackParameter("flt_type")->getParameterID()));
			const auto f = response(20 * std::pow(1000.0f, v("flt_freq")), 0.6f + v("flt_res") * 9, type,
				m_host.choiceOf(trackParameter("flt_mode")->getParameterID()));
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
			const bool adsr = m_host.choiceOf(trackParameter("amp_mode")->getParameterID()) == 1;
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
			const int type = m_host.choiceOf(trackParameter("band_type")->getParameterID());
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
			const int shape = m_host.choiceOf(trackParameter(pre + "shape")->getParameterID());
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

}
