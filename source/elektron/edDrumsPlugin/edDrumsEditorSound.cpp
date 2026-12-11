#include "edDrumsEditorSound.h"

#include <cmath>

#include "edDrumsAnalog.h"
#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"
#include "sophieMachine.h"

// The Sound page: a Track's sections as rows or one's detail, its cells, its drawings, its areas for tests.
// Positions in mm from t_assets/t.js (sound())
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	namespace
	{
		// Sound in the v17 grammar (ticket 02 of .scratch/lockstep-redesign, mockup concepts/v17-sound.html, in its
		// pixels). The rows: a section a row, six a page (voice, layer, filter, amp, EQ, drive; then LFO 1, LFO 2,
		// sends last, ticket 40), its colour, its name, its first value large, its drawing, its next seven values. A
		// section's detail: the nine as a chain of drawings, the one shown framed; its drawing across; its values eight
		// a page on two rows of four; what it chooses in words at the foot, its pages as dots
		constexpr int SVoice = 0, SLayer = 1, SFilter = 2, SAmp = 3, SEq = 4;
		constexpr int SDrive = 5, SLfo1 = 6, SLfo2 = 7, SSends = 8;
		const char* const SoundNames[]{"voice", "layer", "filter", "amp", "eq", "drive", "lfo 1", "lfo 2", "sends"};
		const int RowsPage[2][6]{{SVoice, SLayer, SFilter, SAmp, SEq, SDrive}, {SLfo1, SLfo2, SSends, -1, -1, -1}};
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

	// ---- Sound: the Track's sections, as rows or one's detail (ticket 02, v17-sound.html) ----

	juce::Rectangle<int> SoundPage::machinePageArea(const int _page) const
	{
		return m_host.toPx(pageDot(_page, pages(SVoice)));
	}

	juce::Rectangle<int> SoundPage::soundChainArea(const int _section) const
	{
		return m_host.toPx(chainBox(_section));
	}

	juce::Rectangle<int> SoundPage::grainArea(const int _i) const
	{
		return m_host.toPx(footWords(16, GrainWords)[static_cast<size_t>(juce::jlimit(0, 2, _i))]);
	}

	juce::Rectangle<int> SoundPage::shapeArea(const int, const int _shape) const
	{
		return m_host.toPx(footWords(16, ShapeWords)[static_cast<size_t>(juce::jlimit(0, 6, _shape))]);
	}

	juce::Rectangle<int> SoundPage::assignArea(const int) const
	{
		return m_host.toPx(assignBox());
	}

	juce::Rectangle<int> SoundPage::colourArea() const
	{
		return m_host.toPx(ColourBox);
	}

	juce::Rectangle<int> SoundPage::layerBlockArea() const
	{
		// The layer's row, or its detail's drawing
		if(m_section == SLayer)
			return m_host.toPx(DetailDrawing);
		return m_section < 0 && m_rows == 0 ? m_host.toPx(rowBox(1)) : juce::Rectangle<int>();
	}

	juce::Rectangle<float> SoundPage::voiceDropBox() const
	{
		if(m_section == SVoice)
			return DetailDrawing;
		return m_section < 0 && m_rows == 0 ? rowBox(0) : juce::Rectangle<float>();
	}

	void SoundPage::show(const int _section, const int _page)
	{
		m_section = juce::jlimit(-1, Sections - 1, _section);
		// The voice's page is Machine's (machinePage); another section's too, kept while it shows
		m_page = m_section < 0 ? 0 : juce::jlimit(0, pages(m_section) - 1, _page);
	}

	void SoundPage::showRows(const int _page)
	{
		m_section = -1;
		m_rows = juce::jlimit(0, 1, _page);
	}

	int SoundPage::machinePages() const
	{
		return std::max(1, (machineParameters(m_host.trackMachine(track())) + 7) / 8);
	}

	juce::String SoundPage::key() const
	{
		juce::String key;
		key << m_page << "/" << m_section << "/" << m_rows;
		return key;
	}

	int SoundPage::pages(const int _section) const
	{
		if(_section == SVoice)
			return machinePages() + 1;
		int shown = 0;
		for(const auto& i : soundItems(_section))
			shown += i.visible && !i.foot ? 1 : 0;
		return std::max(1, (shown + 7) / 8);
	}

	std::vector<SoundPage::SoundItem> SoundPage::soundItems(const int _section) const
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
			// voice keeps its own; MODE in words at the foot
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
			mode.foot = true;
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
			// the Track it aims at; LFO 2 aims at no LFO); its shape and SYNC in words at the foot; greyed while it
			// aims nowhere, TARGET staying live, being what turns it on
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

	void SoundPage::build()
	{
		{
			Hit colourHit;
			colourHit.r = ColourBox;
			colourHit.click = [this]
			{
				m_host.chooseColour(track(), ColourBox.getX() + 12, ColourBox.getY());
				m_host.selectInPlace("colour", ColourBox.getX(), sy(31), 12, ColourBox);
			};
			m_host.addHit(std::move(colourHit));
		}
		// The Track's machine in the header, a click on which opens Browse's machines (cellUp)
		{
			SoundItem machine;
			machine.parameter = trackParameter("machine");
			machine.section = "m";
			m_host.addSoundCell(machine, Look::Name, {sx(124), sy(31) - Painter::capOf(Px{16}), 50, 7}, look::ink);
		}
		// What a section's drawing depends on: its values', and the voice's Hit and samples
		const auto watchDrawing = [this](const int _section, const juce::Rectangle<float> _r)
		{
			std::vector<const juce::RangedAudioParameter*> values;
			for(const auto& i : soundItems(_section))
				if(i.parameter)
					values.push_back(i.parameter);
			m_host.watch(_r, [this, _section, values]
			{
				uint64_t h = static_cast<uint64_t>(_section);
				for(const auto* p : values)
					h = mixFloat(h, p->getValue());
				if(_section == SVoice || _section == SLayer)
				{
					const auto preview = processor().trackPreview();
					h = mix(h, (preview ? preview->serial : 0) * 2 + (processor().previewPending() ? 1 : 0));
					h = mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(track())));
					h = mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(Processor::layerSlot(track()))));
					h = mix(h, static_cast<uint64_t>(processor().sophieSound(track()) + 1));
					const auto& s = processor().slices(track());
					h = mix(h, static_cast<uint64_t>(s.count));
					for(int i = 0; i < s.count; ++i)
						h = mix(h, s.marks[static_cast<size_t>(i)]);
				}
				return h;
			});
		};

		if(m_section < 0)
		{
			// The rows: a click on a row opens its section; its first value large, its next seven
			for(int r = 0; r < 6; ++r)
			{
				const int s = RowsPage[m_rows][r];
				if(s < 0)
					continue;
				Hit open;
				open.r = rowBox(r);
				open.click = [this, s] { m_host.showSoundSection(s, 0); m_host.assign(m_host.press().assign); };
				open.keepsLocks = true;
				m_host.addHit(std::move(open));
				auto items = soundItems(s);
				// The voice's large value its PITCH, its seven its machine's first; a Machinedrum voice's its TUNE, its
				// machine's first, which tunes it; another's, its first and next
				std::vector<SoundItem> shown;
				if(s == SVoice)
				{
					const auto& machine = m_host.trackMachine(track());
					if(!keyOnly(machine))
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
				m_host.addSoundCell(big, Look::Thin,
					{sx(40), sy(y + 80) - 4 - 46 * 1.25f / 3, 130.0f / 3, 4 + 46 * 1.25f / 3},
					look::ink, 46);
				for(size_t i = 1; i < shown.size(); ++i)
					m_host.addSoundCell(shown[i], Look::Row, rowValue(r, static_cast<int>(i) - 1), soundColour(s));
				watchDrawing(s, rowDrawing(r));
			}
			for(int pg = 0; pg < 2; ++pg)
			{
				Hit page;
				page.r = rowsPageBox(pg);
				page.click = [this] { m_host.showSoundRows(1 - m_rows); m_host.assign(m_host.press().assign); };
				page.keepsLocks = true;
				m_host.addHit(std::move(page));
			}
			return;
		}

		// A section's detail: the chain, the way back, its values eight a page, its words at the foot, its pages.
		// Moving between Sound's views keeps ASSIGN armed and the steps in edit, the value they aim at being in another
		// section
		const int s = m_section;
		for(int i = 0; i < Sections; ++i)
		{
			Hit go;
			go.r = chainBox(i);
			go.click = [this, i] { m_host.showSoundSection(i, 0); m_host.assign(m_host.press().assign); };
			go.keepsLocks = true;
			m_host.addHit(std::move(go));
		}
		{
			Hit back;
			back.r = {sx(300), sy(17), 40, 7};
			back.click = [this] { m_host.showSoundRows(m_rows); m_host.assign(m_host.press().assign); };
			back.keepsLocks = true;
			m_host.addHit(std::move(back));
		}
		const auto items = soundItems(s);
		const int pages = this->pages(s);
		// A machine of fewer pages put on the Track shows its last
		m_page = juce::jlimit(0, pages - 1, m_page);
		const int page = m_page;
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
			m_host.addSoundCell(items[order[k]], Look::Thin, gridBox(static_cast<int>(k % 8)),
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
				m_host.addSoundCell(item, Look::Words, {sx(footX), sy(FootBase) - Painter::capOf(Px{16}),
					boxes.back().getRight() - sx(footX), 8}, soundColour(s));
				footX = (boxes.back().getRight() - ScreenX) * 3 + 40;
				continue;
			}
			// On another page, or hidden: kept off the screen
			auto hidden = item;
			hidden.visible = false;
			m_host.addSoundCell(hidden, Look::Thin, gridBox(0), look::ink);
		}
		for(int p = 0; p < pages; ++p)
		{
			Hit dot;
			dot.r = pageDot(p, pages).expanded(1);
			dot.click = [this, s, p] { m_host.showSoundSection(s, p); m_host.assign(m_host.press().assign); };
			dot.keepsLocks = true;
			m_host.addHit(std::move(dot));
		}
		// The drawing, the chain's (the one shown's too) and the line under the name, which says the section's type,
		// target or out
		watchDrawing(s, DetailDrawing);
		watchDrawing(s, SubLine);
		for(int i = 0; i < Sections; ++i)
			watchDrawing(i, chainBox(i));

		if(s == SVoice)
		{
			const int choice = choiceOf(*trackParameter("machine"));
			// The Sampler: GRAIN's three words at the foot, Machine 9 in the middle of each third
			if(choice == processor().samplerChoice())
			{
				const auto boxes = footWords(16, GrainWords);
				for(int i = 0; i < 3; ++i)
				{
					Hit grain;
					grain.r = boxes[static_cast<size_t>(i)];
					grain.click = [this, i]
					{
						auto& g = *trackParameter("m9");
						const bool toClean = i == 2 && !vintage::isDt2(m_host.trackGrain(track()));
						m_host.setNormalised(g,
							g.convertTo0to1(static_cast<float>(vintage::GrainValues[static_cast<size_t>(i)])));
						// CLEAN from another grain starts in ONESHOT: Machine 3 was the ROM player's HOLD, which a set
						// may hold above 0, where it would read as another MODE
						if(toClean)
							m_host.setNormalised(*trackParameter("m3"), 0);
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
								m_host.setNormalised(p,
									p.convertTo0to1(static_cast<float>(d[static_cast<size_t>(vintage::BitsSlot + k)])));
							}
						}
						m_host.redraw();
					};
					m_host.addHit(std::move(grain));
				}
				m_host.watch(boxes[0].getUnion(boxes[2]), [this] { return hashOf({trackParameter("m9")}); });
			}
			// SOPHIE: its 16 factory sounds, a click on the drawing lists them (Machine 1-20 as each sets them)
			if(choice == processor().sophieChoice())
			{
				Hit sound;
				sound.r = DetailDrawing;
				sound.click = [this]
				{
					juce::StringArray names;
					for(const char* n : sophie::SoundNames)
						names.add(n);
					m_host.select(DetailDrawing.getX(), 0, names,
						[this](const int _i) { return processor().sophieSound(track()) == _i; },
						[this](const int _i) { processor().setSophieSound(track(), _i); m_host.redraw(); });
					// In the drawing's place, which shows the sound: its sounds from its top left (ticket 40)
					m_host.selectInPlace("sound", DetailDrawing.getX(), DetailDrawing.getY() + 4, 12, DetailDrawing);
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
					const float gridX = DetailDrawing.getRight() - 1.5f - Painter::textWidth("grid", Px{12});
					m_host.select(gridX, 0, {"2", "4", "8", "16", "32", "64"},
						[](int) { return false; }, [this](const int _i) { setEvenSlices(2 << _i); m_host.redraw(); });
					// Dropped from GRID, its word kept where the drawing writes it (ticket 40)
					m_host.selectInPlace("grid", gridX, DetailDrawing.getBottom() - 1.8f, 12, sliceGrid());
				};
				Hit edit;
				edit.r = DetailDrawing;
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
				listen.r = DetailDrawing;
				listen.click = [this] { processor().auditionPreview(); };
				m_host.addHit(std::move(listen));
			}
		}
		// The layer: LOAD and CLEAR at the foot
		if(s == SLayer)
		{
			const int slot = Processor::layerSlot(track());
			const auto boxes = footWords(16, LayerWords);
			Hit load;
			load.r = boxes[0];
			load.click = [this, slot] { m_host.chooseSample(slot); };
			m_host.addHit(std::move(load));
			if(processor().sampleName(slot).isNotEmpty())
			{
				Hit clear;
				clear.r = boxes[1];
				clear.click = [this, slot] { processor().clearSample(slot); m_host.pageChanged(); };
				m_host.addHit(std::move(clear));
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
				m_host.assign(m_host.press().assign == l ? -1 : l);
				m_host.redraw();
			};
			m_host.addHit(std::move(assign));
		}
	}

	bool SoundPage::slicing() const
	{
		const auto* sample = processor().trackSample(track());
		if(!sample || sample->pcm.empty()
			|| m_host.choiceOf(trackParameter("machine")->getParameterID()) != processor().samplerChoice())
			return false;
		const auto page = m_host.samplerPage(track());
		return vintage::isDt2(page.grain) && Dt2Player::modeOf(page.mode) == Dt2Player::SliceMode;
	}

	uint32_t SoundPage::sliceFrameAt(const float _x) const
	{
		const auto frames = static_cast<uint32_t>(processor().trackSample(track())->pcm.size());
		const float u = std::clamp((_x - DetailDrawing.getX()) / DetailDrawing.getWidth(), 0.0f, 1.0f);
		return std::clamp(static_cast<uint32_t>(std::lround(u * static_cast<float>(frames))), 1u,
			std::max(1u, frames - 1));
	}

	int SoundPage::sliceMarkAt(const float _x) const
	{
		const auto frames = static_cast<float>(processor().trackSample(track())->pcm.size());
		const auto& s = processor().slices(track());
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

	void SoundPage::setEvenSlices(const int _slices)
	{
		const auto frames = static_cast<uint64_t>(processor().trackSample(track())->pcm.size());
		Slices s;
		for(int k = 1; k < _slices && k < Slices::Max; ++k)
			s.marks[static_cast<size_t>(s.count++)] = static_cast<uint32_t>(frames * static_cast<uint64_t>(k)
				/ static_cast<uint64_t>(_slices));
		processor().setSlices(track(), s);
	}

	void SoundPage::drawSoundSection(Painter& _p, const int _section, const juce::Rectangle<float> _r, const bool _row)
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
			// The Sampler's file in the drawing's corner, or what it lacks (a factory sample without the image), but
			// in the chain's
			if((_row || big)
				&& m_host.choiceOf(trackParameter("machine")->getParameterID()) == processor().samplerChoice())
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

	void SoundPage::draw(Painter& _p)
	{
		m_host.drawTop(_p, "sound");
		_p.box(sx(94), sy(26), juce::String(track() + 1), look::ink);
		{
			const int c = processor().trackColour(track());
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
		if(m_section < 0)
		{
			for(int r = 0; r < 6; ++r)
			{
				const int s = RowsPage[m_rows][r];
				if(s < 0)
					continue;
				_p.rect(sx(16), sy(RowY0 + static_cast<float>(r) * RowH + 10), 10.0f / 3, (RowH - 28) / 3,
					soundColour(s), 1);
				_p.text(sx(40), sy(RowY0 + static_cast<float>(r) * RowH + 30), SoundNames[s], Px{16}, look::ink);
				drawSoundSection(_p, s, rowDrawing(r), true);
			}
			// The other page's sections named at the foot, the pages as dots
			_p.text(sx(16), sy(692 - 16), m_rows ? "voice   layer   filter   amp   eq   drive"
				: "lfo 1   lfo 2   sends",
				Px{14}, look::mid);
			const auto d = rowsPageBox(0);
			for(int p = 0; p < 2; ++p)
				_p.dot(d.getX() + 2 + static_cast<float>(p) * 6, d.getCentreY(), 1.3f, p == m_rows ? look::mid
					: look::black,
					look::mid, 0.4f);
			return;
		}
		const int s = m_section;
		_p.text(sx(300), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all sections"), Px{14}, look::mid);
		// The chain: each section's drawing, its name under it in its colour, the one shown framed, arrows between
		for(int i = 0; i < Sections; ++i)
		{
			const auto b = chainBox(i);
			if(i == s)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 2, 0.5f);
			drawSoundSection(_p, i, {b.getX() + 4, b.getY() + 4, b.getWidth() - 8, 13}, false);
			if(i + 1 < Sections)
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
		case SVoice: sub = sentence(m_host.machineName(track())); break;
		case SLayer:
		{
			const auto n = processor().sampleName(Processor::layerSlot(track()));
			sub = n.isEmpty() ? juce::String("no sample") : n;
			break;
		}
		case SFilter: sub = sentence(trackParameter("flt_type")->getCurrentValueAsText()); break;
		case SAmp: sub = m_host.choiceOf(trackParameter("amp_mode")->getParameterID()) ? "adsr" : "ahd"; break;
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
		if(s == SVoice && m_host.choiceOf(trackParameter("machine")->getParameterID()) == processor().samplerChoice())
			_p.words(sx(16), sy(FootBase), GrainWords, static_cast<int>(vintage::grainOf(m_host.trackGrain(track()))),
				Px{16}, soundColour(s), WordGap);
		if(s == SLayer)
			_p.words(sx(16), sy(FootBase), processor().sampleName(Processor::layerSlot(track())).isEmpty()
				? juce::StringArray{"load"} : LayerWords, -1, Px{16}, soundColour(s), WordGap);
		if(s == SLfo1 || s == SLfo2)
			_p.words(sx(700), sy(FootBase), {"assign"}, m_host.assigning() == (s == SLfo2 ? 1 : 0) ? 0 : -1, Px{16},
				soundColour(s),
				WordGap);
		dots(juce::jlimit(0, pages(s) - 1, m_page), pages(s));
	}

	juce::Rectangle<int> SoundPage::voiceArea() const
	{
		return m_host.toPx(DetailDrawing);
	}

	juce::Rectangle<int> SoundPage::sliceGridArea() const
	{
		return m_host.toPx(sliceGrid());
	}
}
