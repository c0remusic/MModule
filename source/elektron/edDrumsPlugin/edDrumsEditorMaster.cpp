#include "edDrumsEditorMaster.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsProcessor.h"

// The Master page: the mix's strips and the master section, or the compressor and drive's detail (the v17 grammar):
// its geometry, its cells and gestures, its meters, its drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Align = Painter::Align;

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

	float MasterPage::meterPeak(const int _k) const
	{
		return _k < 16 ? processor().trackPeak(_k) : _k < 20 ? processor().returnPeak(_k - 16)
			: processor().outputPeak(0);
	}

	void MasterPage::choose(const bool _detail)
	{
		show(_detail);
		m_host.pageChanged();
	}

	void MasterPage::build()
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
				auto* p = processor().parameter("master_threshold");
				m_threshold = p->getValue();
				p->beginChangeGesture();
			};
			thr.drag = [this, w = _curve.getWidth()](const float _dx, float)
			{
				m_threshold = juce::jlimit(0.0f, 1.0f, m_threshold + _dx / w);
				auto* p = processor().parameter("master_threshold");
				p->setValueNotifyingHost(m_threshold);
				m_host.wakeMaster(*p);
			};
			thr.end = [this] { processor().parameter("master_threshold")->endChangeGesture(); };
			thr.click = thr.end;
			m_host.addHit(std::move(thr));
		};
		const auto words = [this](const char* _id, const juce::StringArray& _labels, const float _x,
			const float _baseline,
			const juce::Colour _accent)
		{
			Cell c = cellOf(processor().parameter(_id), "", _x, _baseline - Painter::capOf(Px{16}), 60, hue::k, "k");
			c.look = Look::Words;
			c.labels = _labels;
			c.accent = _accent;
			c.h = 8;
			m_host.addCell(c);
		};
		const auto thin = [this](const char* _id, const juce::String& _name, const float _x, const float _y,
			const float _w,
			const float _h, const int _px, const juce::Colour _accent, const Icon _icon)
		{
			Cell c = cellOf(processor().parameter(_id), _name, _x, _y, _w, hue::k,
				juce::String(_id) == "master_volume" ? "" : "k");
			c.look = Look::Thin;
			c.h = _h;
			c.px = _px;
			c.accent = _accent;
			c.icon = _icon;
			m_host.addCell(c);
		};
		const juce::StringArray onOff{"off", "on"}, models{"overdrive", "analog"};
		const char* comp[]{"master_threshold", "master_ratio", "master_attack", "master_release", "master_makeup",
			"master_mix", "master_filter"};
		const char* compNames[]{"threshold", "ratio", "attack", "release", "makeup", "mix", "sc filter"};

		if(m_detail)
		{
			// The detail: its back link, the compressor's curve wide, its on and off, its eight values and the drive's
			// model
			Hit backLink;
			backLink.r = {sx(270), sy(16), Painter::textWidth(juce::String::fromUTF8("\xe2\x80\xb9 all strips"),
				Px{14}) + 2, 7};
			backLink.click = [this] { choose(false); };
			m_host.addHit(std::move(backLink));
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
			m_host.watch({sx(1060), sy(60), 60, 90}, [this]
			{
				return m_host.choiceOf("master_on") ? static_cast<uint64_t>(-processor().masterReduction() * 10) : 0;
			});
			m_host.watch({sx(200), sy(50), 800.0f / 3, 300.0f / 3}, [this]
			{
				return hashOf({processor().parameter("master_threshold"), processor().parameter("master_ratio"),
					processor().parameter("master_makeup"), processor().parameter("master_mix")});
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
				name.click = [this, k] { m_host.showTrack(k); };
				m_host.addHit(std::move(name));
			}
			if(k < 16 || k == 20)
			{
				Cell level = cellOf(k < 16 ? m_host.trackParameter("level", k)
					: processor().parameter("master_volume"), "", sx(MeterX), sy(y + 3), MeterW / 3, hue::w, "");
				level.look = Look::Level;
				level.h = 20.0f / 3;
				m_host.addCell(level);
			}
			if(k < 16)
			{
				for(int ms = 0; ms < 2; ++ms)
				{
					Hit h;
					h.r = {sx(MeterX + MeterW + (ms ? 88.0f : 68.0f)), sy(y + 4), 6, 6};
					h.click = ms ? std::function<void()>([this, k]
					{
						const bool on = !processor().sequencer().solo(k);
						processor().editSequencer([k, on](Sequencer& _s) { _s.setSolo(k, on); });
					}) : std::function<void()>([this, k]
					{
						const bool on = !processor().sequencer().mute(k);
						processor().editSequencer([k, on](Sequencer& _s) { _s.setMute(k, on); });
					});
					m_host.addHit(std::move(h));
				}
			}
			if(k < 20)
			{
				const char* returns[]{"delay_output", "reverb_output", "chorus_output", "phaser_output"};
				Cell out = cellOf(k < 16 ? m_host.trackParameter("output", k)
					: processor().parameter(returns[k - 16]), "", sx(MeterX + MeterW + 112), sy(y + 18) - 4, 40.0f / 3,
					hue::w, "");
				out.look = Look::Small;
				out.labels = outs;
				out.h = 6;
				m_host.addCell(out);
			}
		}
		m_host.watch({sx(MeterX + MeterW + 60), sy(46), 50.0f / 3, 16 * 9}, [this]
		{
			uint64_t h = 0;
			for(int t = 0; t < 16; ++t)
				h = mix(h, (processor().sequencer().mute(t) ? 1u : 0u) | (processor().sequencer().solo(t) ? 2u : 0u));
			return h;
		});

		// The two panels: a press on a panel's title opens the detail; the compressor's on and off, its curve dragged
		// for
		// the threshold, its seven values; the drive's model and amount
		for(const float px : {CompX, DriveX})
		{
			Hit open;
			open.r = {sx(px), sy(PanelTop), PanelW / 3 - 20, 13};
			open.click = [this] { choose(true); };
			m_host.addHit(std::move(open));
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

		// The meters 60 times a second, each holding its peak a second before it falls 20 dB a second. Each strip's
		// bar and its value are watched on their own: the bars move every frame while playing, and repainting the
		// rows whole drew every name, box and M and S again with them. The first meter's watch, read first in a
		// frame, says whether this frame reads them (m_meterDue), on a 60th of a second's grid that frames faster
		// than 60 a second fall on in turn
		for(int k = 0; k < Strips; ++k)
		{
			const float y = stripY(k);
			m_host.watch({sx(MeterX), sy(y + 9), MeterW / 3, 8.0f / 3}, [this, k]
			{
				if(k == 0)
				{
					const double at = juce::Time::getMillisecondCounterHiRes();
					m_meterDue = at >= m_meterNext;
					if(m_meterDue)
						m_meterNext = std::max(m_meterNext + 1000.0 / 60, at);
				}
				auto& hold = m_hold[static_cast<size_t>(k)];
				if(m_meterDue)
				{
					const auto now = juce::Time::getMillisecondCounter();
					hold.peak = meterOf(meterPeak(k));
					// The peak and its time stay as they were caught: the line shown falls from them, not from itself
					const float fall = now - hold.at > 1000 ? static_cast<float>(now - hold.at - 1000) / 1000 * 20 / 66
						: 0;
					hold.shown = std::max(hold.peak, hold.level - fall);
					if(hold.peak >= hold.shown)
					{
						hold.level = hold.peak;
						hold.at = now;
					}
				}
				return mix(static_cast<uint64_t>(hold.peak * 400), static_cast<uint64_t>(hold.shown * 400));
			});
			// The value: a Track's level, a return's dB (read with the meters), Main's volume
			m_host.watch({sx(MeterX + MeterW + 16), sy(y + 4), 50.0f / 3, 18.0f / 3}, [this, k]
			{
				if(k < 16)
					return mixFloat(0, m_host.trackParameter("level", k)->getValue());
				if(k < 20)
				{
					auto& hold = m_hold[static_cast<size_t>(k)];
					if(m_meterDue)
						hold.returned = processor().returnPeak(k - 16);
					return static_cast<uint64_t>(returnDb(hold.returned).hashCode64());
				}
				return mixFloat(0, m_host.valueOf("master_volume"));
			});
		}
		// The gain reduction's bar and value, read with the meters
		const auto reduction = [this]
		{
			if(m_meterDue)
				m_reduction = m_host.choiceOf("master_on") ? processor().masterReduction() : 0;
			return static_cast<uint64_t>(-m_reduction * 10);
		};
		m_host.watch({sx(CompX + 280), sy(PanelTop + 40), 15, 100}, reduction);
		m_host.watch({sx(CompX), sy(PanelBottom - 40), PanelW / 3, 14}, reduction);
		m_host.watch({sx(CompX + 10), sy(PanelTop + 40), 90, 90}, [this]
		{
			return hashOf({processor().parameter("master_threshold"), processor().parameter("master_ratio"),
				processor().parameter("master_makeup"), processor().parameter("master_mix")});
		});
		m_host.watch({sx(DriveX), sy(PanelTop), PanelW / 3, 100}, [this]
		{
			return hashOf({processor().parameter("master_drive")});
		});
	}

	void MasterPage::draw(Painter& _p)
	{
		m_host.drawTop(_p, "Master");
		const float mk = m_host.valueOf("master_makeup") * 7, mx = m_host.valueOf("master_mix");
		const Transfer tf{m_host.valueOf("master_threshold") * 60 - 60, 1 + m_host.valueOf("master_ratio") * 7.5f, mk,
			mx};
		const float gr = m_host.choiceOf("master_on") ? processor().masterReduction() : 0;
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
			const float k = 1 + m_host.valueOf("master_drive") * 9;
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

		if(m_detail)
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
		const auto& seq = processor().sequencer();
		for(int k = 0; k < Strips; ++k)
		{
			const float y = stripY(k);
			// A Track's number in its box, the Track shown framed; a return's or Main's colour
			if(k < 16)
			{
				const float w = _p.box(sx(16), sy(y + 13), juce::String(k + 1), look::ink);
				if(k == m_host.track())
					_p.frame(sx(16) - 0.8f, sy(y + 4) - 0.8f, w + 1.6f, look::BoxH + 1.6f, look::ink, 0, 0.5f);
			}
			else
				_p.rect(sx(16), sy(y + 6), 10.0f / 3, 14.0f / 3, k < 20 ? ReturnColours[k - 16] : look::ink, 1);
			const auto* machine = k < 16
				? dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", k)) : nullptr;
			// In sentence case, as the redesign writes every word: the machine's name as the host gives it, upper case
			juce::String name = k < 16 ? (machine ? machine->getCurrentChoiceName().toLowerCase() : juce::String())
				: k < 20 ? juce::String(ReturnNames[k - 16]) : juce::String("Main");
			if(k < 16 && name.isNotEmpty())
				name = name.substring(0, 1).toUpperCase() + name.substring(1);
			_p.text(sx(52), sy(y + 18), name, Px{14}, look::mid);
			// The meter across: green to -12 dB, yellow to -3, red above, its peak held as a line
			const float mx0 = sx(MeterX), mw = MeterW / 3, my = sy(y + 9), mh = 8.0f / 3;
			const auto& held = m_hold[static_cast<size_t>(k)];
			const float f = held.peak, hold = held.shown;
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
			const juce::String value = k < 16 ? juce::String(juce::roundToInt(m_host.trackParameter("level",
				k)->getValue() * 127))
				: k < 20 ? returnDb(held.returned) : juce::String(m_host.choiceOf("master_volume"));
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
		const float down = 80 * juce::jlimit(0.0f, 1.0f, -m_reduction / 24);
		if(down > 0)
			_p.rect(gx, gy, gw, down, look::orange);
		_p.text(gx + gw / 2, sy(PanelTop + 310), "GR", Px{12}, look::mid, 500, Align::Centre);
		_p.text(sx(CompX + 20), sy(PanelBottom - 16), "gain reduction", Px{12}, look::mid);
		_p.value(sx(CompX + 120), sy(PanelBottom - 14), reductionText(m_reduction), "dB", Px{20}, look::orange);

		// The drive's panel: its curve, whether it bends, its model's title
		panel(DriveX, PanelW - 4, look::magenta, "drive");
		const bool driving = m_host.valueOf("master_drive") > 0;
		_p.text(sx(DriveX + PanelW - 18), sy(PanelTop + 28), driving ? "on" : "off", Px{14}, driving ? look::ink
			: look::mid,
			driving ? 600 : 500, Align::Right);
		driveCurve({sx(DriveX + 20), sy(PanelTop + 60), 318.0f / 3, 220.0f / 3});
		_p.text(sx(DriveX + 20), sy(PanelTop + 330), "model", Px{12}, look::mid);
	}
}
