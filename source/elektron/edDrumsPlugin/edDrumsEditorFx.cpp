#include "edDrumsEditorFx.h"

#include "edDrumsEditorScreen.h"
#include "edDrumsProcessor.h"

// The FX page: the four send effects as rows, or one's detail (ticket 05 of .scratch/lockstep-redesign, mockup
// concepts/v17-fx.html): its geometry, its areas for tests, its cells, its drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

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

	juce::Rectangle<int> FxPage::rowArea(const int _effect) const
	{
		return m_detail ? juce::Rectangle<int>() : m_host.toPx(fxRowBox(juce::jlimit(0, 3, _effect)));
	}

	juce::Rectangle<int> FxPage::thumbArea(const int _effect) const
	{
		return m_detail ? m_host.toPx(fxThumb(juce::jlimit(0, 3, _effect))) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> FxPage::pageArea(const int _page) const
	{
		const int pages = m_detail ? pageCount(m_effect) : 0;
		return _page >= 0 && _page < pages ? m_host.toPx(pageDot(_page, pages)) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> FxPage::backArea() const
	{
		return m_detail ? m_host.toPx(FxBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> FxPage::typeArea(const int _i) const
	{
		const auto& types = FxTypes[m_effect];
		if(!m_detail || _i < 0 || _i >= types.size())
			return {};
		return m_host.toPx(Painter::wordBoxes(sx(16), FxTypeBase, types, Px{16}, WordGap)[static_cast<size_t>(_i)]);
	}

	int FxPage::pageCount(const int _effect) const
	{
		int shown = 0;
		for(const auto& i : valuesOf(_effect))
			shown += i.visible ? 1 : 0;
		return std::max(1, (shown + 7) / 8);
	}

	std::vector<SoundItem> FxPage::valuesOf(const int _effect) const
	{
		return effectValues(m_host, _effect);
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

	size_t FxPage::bigOf(const int _effect, const std::vector<SoundItem>& _items)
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

	void FxPage::show(const int _effect, const int _page)
	{
		m_detail = _effect >= 0;
		if(m_detail)
			m_effect = juce::jlimit(0, 3, _effect);
		m_page = m_detail ? juce::jlimit(0, pageCount(m_effect) - 1, _page) : 0;
	}

	void FxPage::choose(const int _effect, const int _page)
	{
		show(_effect, _page);
		m_host.pageChanged();
	}

	juce::String FxPage::key() const
	{
		return juce::String(m_effect) + "," + juce::String(m_detail ? 1 : 0) + "," + juce::String(m_page);
	}

	void FxPage::build()
	{
		// What an effect's drawing and its row's name depend on: its values and its type
		const auto watchEffect = [this](const int _effect, const juce::Rectangle<float> _r)
		{
			std::vector<const juce::RangedAudioParameter*> values{
				m_host.drumsProcessor().parameter(FxTypeIds[_effect])};
			for(const auto& i : valuesOf(_effect))
				values.push_back(i.parameter);
			m_host.watch(_r, [values]
			{
				uint64_t h = 0;
				for(const auto* p : values)
					h = mixFloat(h, p->getValue());
				return h;
			});
		};
		if(!m_detail)
		{
			// The rows: a click on a row opens its effect; its large value, its first seven
			for(int e = 0; e < 4; ++e)
			{
				Hit open;
				open.r = fxRowBox(e);
				open.click = [this, e] { choose(e); };
				m_host.addHit(std::move(open));
				const auto items = valuesOf(e);
				const float y = FxRowY0 + static_cast<float>(e) * FxRowH;
				// Every effect shows a value whatever its type
				auto big = items[std::min(bigOf(e, items), items.size() - 1)];
				big.name = {};
				big.icon = Icon::None;
				m_host.addSoundCell(big, Look::Thin, {sx(40), sy(y + 130) - 4 - 44 * 1.25f / 3, 130.0f / 3,
					4 + 44 * 1.25f / 3}, look::ink, 44);
				int shown = 0;
				for(const auto& i : items)
					if(i.visible && shown < 7)
						m_host.addSoundCell(i, Look::Row, fxRowValue(e, shown++), ReturnColours[e]);
				watchEffect(e, fxRowBox(e));
			}
			return;
		}

		// An effect's detail: the four thumbnails, the way back, its types, its values eight a page, its output, its
		// pages
		const int e = m_effect;
		for(int i = 0; i < 4; ++i)
		{
			Hit go;
			go.r = fxThumb(i);
			go.click = [this, i] { choose(i); };
			m_host.addHit(std::move(go));
			watchEffect(i, fxThumb(i));
		}
		{
			Hit back;
			back.r = FxBack;
			back.click = [this] { choose(-1); };
			m_host.addHit(std::move(back));
		}
		const auto words = [&](const char* _id, const juce::StringArray& _labels, const float _baseline)
		{
			SoundItem item;
			item.parameter = m_host.drumsProcessor().parameter(_id);
			item.section = "fx";
			item.labels = _labels;
			const auto boxes = Painter::wordBoxes(sx(16), _baseline, _labels, Px{16}, WordGap);
			m_host.addSoundCell(item, Look::Words, {sx(16), _baseline - Painter::capOf(Px{16}),
				boxes.back().getRight() - sx(16), 8}, ReturnColours[e]);
		};
		words(FxTypeIds[e], FxTypes[e], FxTypeBase);
		words(FxOutputIds[e], lowerAll(outputs()), sy(FootBase));
		const auto items = valuesOf(e);
		const int pages = pageCount(e);
		m_page = juce::jlimit(0, pages - 1, m_page);
		int slot = 0;
		for(const auto& item : items)
		{
			// A value on another page, or hidden: its cell kept off the screen (a parameter still has its one control)
			const bool here = item.visible && slot / 8 == m_page;
			auto cell = item;
			cell.visible = here;
			m_host.addSoundCell(cell, Look::Thin, fxGridBox(slot % 8), look::column(slot % 4), 52);
			slot += item.visible ? 1 : 0;
		}
		for(int p = 0; p < pages; ++p)
		{
			Hit dot;
			dot.r = pageDot(p, pages).expanded(1);
			dot.click = [this, e, p] { choose(e, p); };
			m_host.addHit(std::move(dot));
		}
		watchEffect(e, FxDrawing);
	}

	void FxPage::drawEffect(Painter& _p, const int _effect, const juce::Rectangle<float> _r, const int _style)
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
			const bool echo = m_host.choiceOf("delay_source") == 0, synced = m_host.choiceOf("delay_sync") != 0;
			const auto* freeRate = m_host.drumsProcessor().parameter("delay_free");
			const float hz = freeRate->convertFrom0to1(freeRate->getValue());
			const float time = !synced && hz > 0 ? juce::jlimit(0.0f, 1.0f, std::log2(1 / hz + 1) / 4)
				: m_host.valueOf(synced ? "delay_note" : echo ? "echo_time" : "delay_time");
			const float fb = std::min(m_host.valueOf(echo ? "echo_fb" : "delay_fdbk") * 1.6f, 0.95f);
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
			const int source = m_host.choiceOf("reverb_source");
			const char* const decay = source == 0 ? "gate_dec" : source == 1 ? "reverb_dec" : "reverb_dt2_dec";
			const char* const preDelay = source == 0 ? "gate_pred" : source == 1 ? "reverb_pre" : "reverb_dt2_pre";
			const float dc = 2 + (1 - m_host.valueOf(decay)) * 9, pre = m_host.valueOf(preDelay) * 0.2f;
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
			const bool wide = m_host.choiceOf("chorus_type") == 5;
			const char* const rate = wide ? "chorus_dt2_speed" : m_host.choiceOf("chorus_sync") != 0 ? "chorus_speed"
				: "chorus_rate";
			const float depth = m_host.valueOf(wide ? "chorus_dt2_depth" : "chorus_depth") * 0.9f + 0.1f;
			const float cycles = 1 + m_host.valueOf(rate) * 8;
			curve(points(400, [&](const float _u)
			{
				return _r.getCentreY() - std::sin(_u * 6.283f * cycles) * h * 0.45f * depth;
			}));
			break;
		}
		default:
		{
			// The notches: one per two stages, as deep as DEPTH
			const float dep = m_host.valueOf("phaser_depth");
			const float pw = 1.2f + m_host.valueOf(m_host.choiceOf("phaser_sync") != 0 ? "phaser_speed"
				: "phaser_rate");
			const float notches = static_cast<float>(m_host.choiceOf("phaser_stages"));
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

	void FxPage::draw(Painter& _p)
	{
		m_host.drawTop(_p, "FX");
		const auto typeOf = [this](const int _e) { return FxTypes[_e][m_host.choiceOf(FxTypeIds[_e])]; };
		if(!m_detail)
		{
			_p.text(sx(60), sy(31), "the four send effects", Px{14}, look::mid);
			for(int e = 0; e < 4; ++e)
			{
				const float y = FxRowY0 + static_cast<float>(e) * FxRowH;
				const bool sel = e == m_effect;
				if(sel)
					_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, (FxRowH - 6) / 3, juce::Colour(0xff0F0F10), 8.0f / 3);
				_p.rect(sx(16), sy(y + 8), 10.0f / 3, (FxRowH - 22) / 3, ReturnColours[e].withAlpha(sel ? 1.0f : 0.7f),
					1);
				_p.text(sx(40), sy(y + 28), juce::String(FxNames[e]) + juce::String::fromUTF8("  \xc2\xb7  ")
					+ typeOf(e), Px{16}, sel ? look::ink : look::mid);
				drawEffect(_p, e, fxRowDrawing(e), 0);
			}
			return;
		}
		const int e = m_effect;
		_p.text(FxBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all effects"), Px{14}, look::mid);
		// The four as thumbnails, the one shown framed, each its name under it in its colour
		for(int i = 0; i < 4; ++i)
		{
			const auto b = fxThumb(i);
			if(i == e)
				_p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, 2, 0.5f);
			drawEffect(_p, i, {b.getX() + 8.0f / 3, sy(52), 80.0f / 3, 40.0f / 3}, 1);
			_p.text(b.getCentreX(), sy(122), FxNames[i], Px{14}, i == e ? look::ink : ReturnColours[i], 500,
				Align::Centre);
		}
		_p.text(sx(16), sy(190), sentence(FxNames[e]), Px{28}, look::ink, 600);
		drawEffect(_p, e, FxDrawing, 2);
		_p.line(sx(420), sy(341), sx(1382), sy(341), look::hair, 0.5f);
		const int pages = pageCount(e);
		for(int p = 0; p < pages; ++p)
		{
			const auto d = pageDot(p, pages);
			_p.dot(d.getCentreX(), d.getCentreY(), 1.3f, p == m_page ? look::mid : look::black, look::mid, 0.4f);
		}
	}
}
