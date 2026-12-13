#include "edDrumsEditorMix.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsProcessor.h"

namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Align = Painter::Align;

	namespace
	{
		// The mockup's pixels in the pages' mm, its grid (twelve columns of 116 from 16, 16 apart) and the Pattern
		// page's rows and steps' columns, which the Mix page takes
		float vx(const float _px) { return v25(_px) - PageDX; }
		float vy(const float _px) { return v25(_px) - PageDY; }
		constexpr float M = 16, C = 116, G = 16, RowH = 26, HeadBase = 77;
		constexpr float colX(const int _i) { return M + static_cast<float>(_i) * (C + G); }
		constexpr float span(const int _n) { return static_cast<float>(_n) * C + static_cast<float>(_n - 1) * G; }
		constexpr float rowY(const int _t) { return 136 + static_cast<float>(_t) * 32; }
		constexpr float PW = (span(10) - 15 * 6) / 16;
		constexpr float pstepX(const int _i) { return colX(1) + static_cast<float>(_i) * (PW + 6); }
		// The mockup's pixels of a width in the pages' mm
		float px(const float _mm) { return _mm / v25(1); }

		// A row (mixRows()): the meter from the second column, the level's number after it, pan, the four sends, out,
		// M and S
		constexpr float MeterX = colX(1), MeterW = span(4) - 56;
		const char* const SendIds[]{"send_delay", "send_reverb", "send_chorus", "send_phaser"};
		const char* const SendNames[]{"delay", "reverb", "chorus", "phaser"};
		const char* const TypeIds[]{"delay_source", "reverb_source", "chorus_type", "phaser_mode"};
		const char* const OutputIds[]{"delay_output", "reverb_output", "chorus_output", "phaser_output"};
		juce::Rectangle<float> rowHead(const int _t) { return {vx(M), vy(rowY(_t)), v25(colX(1) - 8 - M), v25(RowH)}; }
		juce::Rectangle<float> numberBox(const int _t) { return {vx(M + 6), vy(rowY(_t)), v25(24), v25(RowH)}; }
		juce::Rectangle<float> nameBox(const int _t)
		{
			return {vx(M + 30), vy(rowY(_t)), v25(colX(1) - M - 38), v25(RowH)};
		}
		juce::Rectangle<float> meterBox(const int _t)
		{
			return {vx(MeterX - 6), vy(rowY(_t)), v25(MeterW + 72), v25(RowH)};
		}
		juce::Rectangle<float> lineBox(const float _x, const float _y, const float _w = C + 12, const float _h = RowH)
		{
			return {vx(_x - 6), vy(_y), v25(_w), v25(_h)};
		}
		juce::Rectangle<float> muteSoloBox(const int _t, const int _which)
		{
			return {vx(colX(11) + (_which ? 40.0f : 0.0f) - 5), vy(rowY(_t)), v25(32), v25(RowH)};
		}
		// A list's word as a tile's line writes it (Look::Choice and Kind): from _x, in the middle of 26 px
		juce::Rectangle<float> wordBox(const float _x, const float _baseline, const float _w, const float _px)
		{
			const float h = v25(26);
			return {vx(_x), vy(_baseline) - v25Cap(_px) / 2 - h / 2, std::max(_w, v25(28)), h};
		}
		juce::Rectangle<float> arrowBox(const int _step)
		{
			return wordHitV25(vx(_step < 0 ? M + 36 : M + 54), vy(79), Painter::widthV25("<", 22, 500), 22);
		}

		// The tiles (renderMix()'s foot): a send effect's over two columns, the master's over four, from 664; their
		// values a column each at 712, their meters at 796
		constexpr float TileY = 664, TileValues = TileY + 48, TileMeter = 796;
		constexpr float tileX(const int _tile) { return colX(2 * _tile); }
		juce::String tileName(const int _tile)
		{
			return _tile == MixPage::MasterFocus ? juce::String("MASTER")
				: juce::String(SendNames[_tile]).toUpperCase();
		}
		juce::Rectangle<float> titleBox(const int _tile, const float _x, const float _y)
		{
			return wordHitV25(vx(_x), vy(_y), Painter::widthV25(tileName(_tile), 14, 600), 14);
		}
		juce::Rectangle<float> valueBox(const float _x, const float _y)
		{
			return {vx(_x - 6), vy(_y), v25(C + 12), v25(54)};
		}
		// A tile's out: its word after "out", past the longest source
		constexpr float OutX = 132;

		// The focus: its name at 134, its sources after it, its values on the grid from 160, a line of 56 each; a send
		// effect's Tracks sending to it from 296 on the steps' columns
		constexpr float FocusBase = 134, FocusValues = 160, ValueLine = 56, SentY = 296;
		const char* const MasterFocusIds[]{"master_threshold", "master_ratio", "master_attack", "master_release",
			"master_makeup", "master_mix", "master_filter", "master_drive", "master_volume", "master_drive_model",
			"oversampling"};
		const char* const MasterFocusNames[]{"threshold", "ratio", "attack", "release", "makeup", "mix", "sc filter",
			"drive", "volume", "model", "oversampling"};

		juce::String sourceName(const juce::RangedAudioParameter& _p, const int _i)
		{
			return _p.getAllValueStrings()[_i];
		}
		float sourcesFrom(const int _tile)
		{
			return M + px(Painter::widthV25(tileName(_tile), 14, 600)) + 24;
		}
		juce::Rectangle<float> sourceBox(const juce::RangedAudioParameter& _p, const int _tile, const int _i)
		{
			const auto names = _p.getAllValueStrings();
			float x = sourcesFrom(_tile);
			for(int k = 0; k < _i; ++k)
				x += px(Painter::widthV25(names[k], 13, 600)) + 16;
			return wordHitV25(vx(x), vy(FocusBase), Painter::widthV25(names[_i], 13, 600), 13);
		}
		juce::StringArray lower(juce::StringArray _words)
		{
			for(auto& w : _words)
				w = w.toLowerCase();
			return _words;
		}
		juce::String clearWord(const uint32_t _bits, const char* _what)
		{
			const int n = juce::countNumberOfBits(_bits);
			return "clear " + juce::String(n) + " " + _what + (n > 1 ? "s" : "");
		}
		// A meter's fill for a peak: -60 to +6 dB over the whole (the old Master page's)
		float meterOf(const float _peak)
		{
			if(_peak < 0.001f)
				return 0;
			return juce::jlimit(0.0f, 1.0f, (20 * std::log10(_peak) + 60) / 66);
		}
	}

	juce::Rectangle<int> MixPage::numberArea(const int _track) const { return m_host.toPx(numberBox(_track)); }
	juce::Rectangle<int> MixPage::meterArea(const int _track) const { return m_host.toPx(meterBox(_track)); }
	juce::Rectangle<int> MixPage::muteSoloArea(const int _track, const int _which) const
	{
		return m_host.toPx(muteSoloBox(_track, _which));
	}
	juce::Rectangle<int> MixPage::titleArea(const int _tile) const
	{
		return m_host.toPx(_tile == m_focus ? titleBox(_tile, M, FocusBase)
			: titleBox(_tile, _tile == MasterFocus ? colX(8) : tileX(_tile), TileY + 22));
	}
	juce::Rectangle<int> MixPage::sourceArea(const int _i) const
	{
		if(m_focus < 0 || m_focus == MasterFocus)
			return {};
		return m_host.toPx(sourceBox(*processor().parameter(TypeIds[m_focus]), m_focus, _i));
	}
	juce::Rectangle<float> MixPage::clearBox(const int _which) const
	{
		float x = colX(5);
		if(_which && mutes())
			x += px(Painter::widthV25(clearWord(mutes(), "mute"), 13, 600)) + 24;
		return wordHitV25(vx(x), vy(HeadBase), Painter::widthV25(clearText(_which), 13, 600), 13);
	}
	juce::String MixPage::clearText(const int _which) const
	{
		return clearWord(_which ? solos() : mutes(), _which ? "solo" : "mute");
	}
	juce::Rectangle<int> MixPage::clearArea(const int _which) const { return m_host.toPx(clearBox(_which)); }

	bool MixPage::quiet(const int _track) const
	{
		const auto& s = processor().sequencer();
		return s.mute(_track) || (solos() && !s.solo(_track));
	}

	uint32_t MixPage::mutes() const
	{
		uint32_t m = 0;
		for(int t = 0; t < SeqTracks; ++t)
			m |= processor().sequencer().mute(t) ? 1u << t : 0u;
		return m;
	}

	uint32_t MixPage::solos() const
	{
		uint32_t m = 0;
		for(int t = 0; t < SeqTracks; ++t)
			m |= processor().sequencer().solo(t) ? 1u << t : 0u;
		return m;
	}

	uint32_t MixPage::routed() const
	{
		uint32_t m = 0;
		for(int t = 0; t < SeqTracks; ++t)
			m |= choiceOf(*m_host.trackParameter("output", t)) != 0 ? 1u << t : 0u;
		return m;
	}

	std::vector<SoundItem> MixPage::tileValues(const int _tile) const
	{
		std::vector<SoundItem> values;
		if(_tile == MasterFocus)
		{
			for(const int i : {0, 1, 7, 8})
			{
				SoundItem item;
				item.parameter = processor().parameter(MasterFocusIds[i]);
				item.name = MasterFocusNames[i];
				values.push_back(item);
			}
			return values;
		}
		// Its level, then what moves it most: the first shown of each list (the mockup's mainOf)
		const auto items = effectValues(m_host, _tile);
		for(const auto& names : {juce::StringArray{"level", "volume", "gain"},
			juce::StringArray{"time", "decay", "depth", "rate"}})
			for(const auto& n : names)
			{
				const auto it = std::find_if(items.begin(), items.end(), [&](const SoundItem& _i)
				{
					return _i.visible && _i.name == n;
				});
				if(it != items.end())
				{
					values.push_back(*it);
					break;
				}
			}
		return values;
	}

	juce::String MixPage::contentKey() const
	{
		// Who sounds, which dims the rows and names what the head clears; whose out is not Main, which inks its word
		return juce::String(static_cast<int>(mutes())) + "," + juce::String(static_cast<int>(solos())) + ","
			+ juce::String(static_cast<int>(routed()));
	}

	void MixPage::build()
	{
		buildHead();
		if(m_focus == NoFocus)
			buildRows();
		else
			buildFocus();
		buildTiles();
		buildMeters();
	}

	void MixPage::buildHead()
	{
		// The Track selected, its arrows to the one before and after; OVERSAMPLING (in the master's focus, its grid's);
		// what clears the mutes and the solos
		for(const int step : {-1, 1})
		{
			Hit arrow;
			arrow.r = arrowBox(step);
			arrow.keepsLocks = true;
			arrow.click = [this, step] { m_host.showTrack((m_host.track() + step + SeqTracks) % SeqTracks); };
			m_host.addHit(std::move(arrow));
		}
		if(m_focus != MasterFocus)
		{
			SoundItem os;
			os.parameter = processor().parameter("oversampling");
			os.name = "oversampling";
			m_host.addSoundCell(os, Look::Choice, wordBox(colX(3), HeadBase, Painter::widthV25("oversampling 4x", 13,
				600) + choiceGap(13), 13), look::ink, 13);
		}
		for(int which = 0; which < 2; ++which)
		{
			if(!(which ? solos() : mutes()))
				continue;
			Hit clear;
			clear.r = clearBox(which);
			clear.click = [this, which]
			{
				processor().editSequencer([which](Sequencer& _s)
				{
					for(int t = 0; t < SeqTracks; ++t)
						if(which)
							_s.setSolo(t, false);
						else
							_s.setMute(t, false);
				});
			};
			m_host.addHit(std::move(clear));
		}
		m_host.watch({vx(M), vy(60), vx(colX(3) - 8) - vx(M), v25(28)},
			[this, machine = m_host.trackParameter("machine", m_host.track())]
		{
			return mix(static_cast<uint64_t>(processor().trackColour(m_host.track())),
				static_cast<uint64_t>(choiceOf(*machine)));
		});
	}

	void MixPage::buildRows()
	{
		const juce::StringArray outs = lower(outputs());
		for(int t = 0; t < SeqTracks; ++t)
		{
			const float y = rowY(t);
			const bool dim = quiet(t);
			// Its number shows it on the Track page, its name selects it
			Hit number;
			number.r = numberBox(t);
			number.click = [this, t] { m_host.openTrack(t); };
			m_host.addHit(std::move(number));
			Hit name;
			name.r = nameBox(t);
			name.click = [this, t] { m_host.showTrack(t); };
			m_host.addHit(std::move(name));
			// Its level's tick on its meter, its pan, its sends, its out; grey where it does not sound
			SoundItem level;
			level.parameter = m_host.trackParameter("level", t);
			level.dim = dim;
			m_host.addSoundCell(level, Look::Tick, meterBox(t), look::ink);
			SoundItem pan;
			pan.parameter = m_host.trackParameter("pan", t);
			pan.format = Cell::Format::Pan;
			pan.dim = dim;
			m_host.addSoundCell(pan, Look::Line, lineBox(colX(5), y), look::orange, 15);
			for(int i = 0; i < 4; ++i)
			{
				SoundItem send;
				send.parameter = m_host.trackParameter(SendIds[i], t);
				send.dim = dim;
				m_host.addSoundCell(send, Look::Line, lineBox(colX(6 + i), y), look::magenta, 15);
			}
			SoundItem out;
			out.parameter = m_host.trackParameter("output", t);
			out.labels = outs;
			// Main in grey, an Out in ink (the mockup's), whether the Track sounds or not
			m_host.addSoundCell(out, Look::Kind, wordBox(colX(10), y + 18, Painter::widthV25("out 15", 15, 600), 15),
				(routed() >> t & 1) ? look::ink : look::mid, 15);
			// M and S
			for(int which = 0; which < 2; ++which)
			{
				Hit box;
				box.r = muteSoloBox(t, which);
				box.click = [this, t, which]
				{
					processor().editSequencer([&](Sequencer& _s)
					{
						if(which)
							_s.setSolo(t, !_s.solo(t));
						else
							_s.setMute(t, !_s.mute(t));
					});
				};
				m_host.addHit(std::move(box));
			}
			m_host.watch(rowHead(t), [this, t, machine = m_host.trackParameter("machine", t)]
			{
				return mix(static_cast<uint64_t>(processor().trackColour(t)),
					static_cast<uint64_t>(choiceOf(*machine)));
			});
		}
	}

	void MixPage::buildFocus()
	{
		// Its name shuts it; a send effect's sources, its values (those its source hides kept hidden), each Track's
		// send to it; the master's eleven values
		{
			Hit title;
			title.r = titleBox(m_focus, M, FocusBase);
			title.click = [this] { show(NoFocus); };
			m_host.addHit(std::move(title));
		}
		if(m_focus == MasterFocus)
		{
			for(int i = 0; i < 11; ++i)
			{
				SoundItem item;
				item.parameter = processor().parameter(MasterFocusIds[i]);
				item.name = MasterFocusNames[i];
				m_host.addSoundCell(item, Look::Value, valueBox(colX(i), FocusValues), look::ink, 26);
			}
			return;
		}
		auto* type = processor().parameter(TypeIds[m_focus]);
		for(int i = 0; i < type->getAllValueStrings().size(); ++i)
		{
			Hit source;
			source.r = sourceBox(*type, m_focus, i);
			source.click = [this, type, i]
			{
				m_host.setNormalised(*type, type->convertTo0to1(type->convertFrom0to1(0) + static_cast<float>(i)));
			};
			m_host.addHit(std::move(source));
		}
		int shown = 0;
		for(const auto& item : effectValues(m_host, m_focus))
		{
			const int at = item.visible ? shown++ : 0;
			m_host.addSoundCell(item, Look::Value, valueBox(colX(at % 12), FocusValues + static_cast<float>(at / 12)
				* ValueLine), look::magenta, 26);
		}
		for(int t = 0; t < SeqTracks; ++t)
		{
			SoundItem send;
			send.parameter = m_host.trackParameter(SendIds[m_focus], t);
			m_host.addSoundCell(send, Look::Line, lineBox(pstepX(t), SentY + 40, PW + 6, 30), look::magenta, 18);
		}
		m_host.watch({vx(M), vy(FocusBase - 16), v25(1568), v25(24)}, [type] { return mixFloat(0, type->getValue()); });
	}

	void MixPage::buildTiles()
	{
		// A send effect's tile: its name (its focus), its source, its out, its two values, which its focus shows
		// instead where it is open; the master's: its name, on or off, its drive's model, its four values
		for(int tile = 0; tile <= MasterFocus; ++tile)
		{
			const bool master = tile == MasterFocus;
			const float x = master ? colX(8) : tileX(tile);
			if(tile != m_focus)
			{
				Hit title;
				title.r = titleBox(tile, x, TileY + 22);
				title.click = [this, tile] { show(tile); };
				m_host.addHit(std::move(title));
			}
			const bool live = tile != m_focus;
			if(master)
			{
				SoundItem on;
				on.parameter = processor().parameter("master_on");
				on.labels = {"off", "on"};
				m_host.addSoundCell(on, Look::Kind, wordBox(x, TileY + 42, Painter::widthV25("off", 13, 600), 13),
					look::ink, 13);
				if(live)
				{
					SoundItem model;
					model.parameter = processor().parameter("master_drive_model");
					model.labels = {"overdrive", "analog"};
					model.name = "drive";
					m_host.addSoundCell(model, Look::Choice, wordBox(x + 36, TileY + 42, Painter::widthV25(
						"drive overdrive", 13, 600) + choiceGap(13), 13), look::ink, 13);
				}
			}
			else
			{
				SoundItem source;
				source.parameter = processor().parameter(TypeIds[tile]);
				m_host.addSoundCell(source, Look::Kind, wordBox(x, TileY + 42, v25(OutX - 12), 13), look::ink, 13);
				SoundItem out;
				out.parameter = processor().parameter(OutputIds[tile]);
				out.name = "out";
				out.labels = lower(outputs());
				m_host.addSoundCell(out, Look::Choice, wordBox(x + OutX, TileY + 42, Painter::widthV25("out out 15", 13,
					600) + choiceGap(13), 13), look::ink, 13);
			}
			if(!live)
				continue;
			const auto values = tileValues(tile);
			for(size_t k = 0; k < values.size(); ++k)
			{
				const int column = (master ? 8 : 2 * tile) + static_cast<int>(k);
				m_host.addSoundCell(values[k], Look::Value, valueBox(colX(column), TileValues),
					master ? look::ink : look::magenta, 26);
			}
		}
		// The master's rule follows ON; a send effect's two values follow its source, a focus shows them as text
		m_host.watch({vx(colX(8)), vy(TileY), v25(span(4)), v25(2)}, [this]
		{
			return static_cast<uint64_t>(m_host.choiceOf("master_on"));
		});
		if(m_focus >= 0)
		{
			std::vector<const juce::RangedAudioParameter*> shown;
			for(const auto& v : tileValues(m_focus))
				shown.push_back(v.parameter);
			m_host.watch(valueBox(m_focus == MasterFocus ? colX(8) : tileX(m_focus), TileValues).withWidth(
				v25(m_focus == MasterFocus ? span(4) : span(2)) + v25(12)), [shown]
			{
				uint64_t h = 0;
				for(const auto* p : shown)
					h = mixFloat(h, p->getValue());
				return h;
			});
		}
	}

	void MixPage::buildMeters()
	{
		// The meters 60 times a second, as MasterPage reads them: each strip's watch on its own, the first saying
		// whether this frame reads them; the gain reduction held at its deepest a second
		const auto due = [this]
		{
			const double at = juce::Time::getMillisecondCounterHiRes();
			m_meterDue = at >= m_meterNext;
			if(m_meterDue)
				m_meterNext = std::max(m_meterNext + 1000.0 / 60, at);
		};
		const int first = m_focus == NoFocus ? 0 : 16;
		const auto watchMeter = [this, due, first](const int _k, const juce::Rectangle<float> _r)
		{
			m_host.watch(_r, [this, due, first, _k]
			{
				if(_k == first)
					due();
				auto& m = m_meter[static_cast<size_t>(_k)];
				if(m_meterDue)
					m = meterOf(_k < 16 ? processor().trackPeak(_k) : processor().returnPeak(_k - 16));
				return static_cast<uint64_t>(m * 400);
			});
		};
		if(m_focus == NoFocus)
			for(int t = 0; t < SeqTracks; ++t)
				watchMeter(t, {vx(MeterX), vy(rowY(t) + 9), v25(MeterW), v25(8)});
		for(int i = 0; i < 4; ++i)
			watchMeter(16 + i, {vx(tileX(i)), vy(TileMeter), v25(span(2) - 56), v25(6)});
		m_host.watch({vx(colX(8)), vy(TileMeter), v25(span(4)), v25(12)}, [this]
		{
			if(m_meterDue)
			{
				const float reduction = m_host.choiceOf("master_on") ? processor().masterReduction() : 0;
				const auto now = juce::Time::getMillisecondCounter();
				if(reduction <= m_held || now - m_heldAt > 1000)
				{
					m_held = reduction;
					m_heldAt = now;
				}
			}
			return static_cast<uint64_t>(-m_held * 10);
		});
	}

	void MixPage::draw(Painter& _p)
	{
		drawHead(_p);
		if(m_focus == NoFocus)
			drawRows(_p);
		else
			drawFocus(_p);
		drawTiles(_p);
	}

	void MixPage::drawHead(Painter& _p)
	{
		// The Track selected in its colour's box, its arrows, its machine; what clears the mutes and the solos
		const int t = m_host.track();
		const juce::Rectangle<float> box{vx(M), vy(64), v25(24), v25(18)};
		_p.rect(box.getX(), box.getY(), box.getWidth(), box.getHeight(), trackHue(processor().trackColour(t)).c[0],
			v25(2));
		_p.textV25(box.getCentreX(), vy(78), juce::String(t + 1), 13, look::black, 600, Align::Centre);
		_p.textV25(vx(M + 36), vy(79), juce::String::fromUTF8("\xe2\x80\xb9"), 22, look::mid, 500);
		_p.textV25(vx(M + 54), vy(79), juce::String::fromUTF8("\xe2\x80\xba"), 22, look::mid, 500);
		_p.textV25(vx(M + 76), vy(78), sentence(m_host.machineName(t)), 18, look::ink, 600);
		if(m_focus == MasterFocus)
			_p.textV25(vx(colX(3)), vy(HeadBase), "oversampling in the master's values", 13, look::low);
		for(int which = 0; which < 2; ++which)
			if(which ? solos() : mutes())
			{
				const auto box = clearBox(which);
				const auto word = clearText(which);
				_p.textV25(box.getCentreX() - Painter::widthV25(word, 13, 600) / 2, vy(HeadBase), word, 13, look::ink,
					600);
			}
	}

	void MixPage::drawRows(Painter& _p)
	{
		// The columns' names; each Track: its colour, number and name, grey where it does not sound; its meter under
		// its level's tick; M and S, lit where on
		_p.textV25(vx(MeterX + MeterW + 12), vy(124), "level", 12, look::mid);
		_p.textV25(vx(colX(5)), vy(124), "pan", 12, look::mid);
		for(int i = 0; i < 4; ++i)
			_p.textV25(vx(colX(6 + i)), vy(124), SendNames[i], 12, look::mid);
		_p.textV25(vx(colX(10)), vy(124), "out", 12, look::mid);
		_p.textV25(vx(colX(11)), vy(124), "mute", 12, look::mid);
		_p.textV25(vx(colX(11) + 40), vy(124), "solo", 12, look::mid);
		const auto& s = processor().sequencer();
		for(int t = 0; t < SeqTracks; ++t)
		{
			const float y = rowY(t);
			const bool selected = t == m_host.track(), dim = quiet(t);
			const auto ink = dim ? look::low : selected ? look::ink : look::mid;
			if(!_p.misses(rowHead(t)))
			{
				_p.rect(vx(M), vy(y), v25(3), v25(RowH), trackHue(processor().trackColour(t)).c[0].withAlpha(
					selected ? 1.0f : 0.45f));
				_p.textV25(vx(M + 10), vy(y + 18), juce::String(t + 1), 14, ink, 600);
				_p.textV25(vx(M + 32), vy(y + 18), fit(sentence(m_host.machineName(t)), 12, nameBox(t).getWidth()), 12,
					ink);
			}
			_p.rect(vx(MeterX), vy(y + 9), v25(MeterW), v25(8), juce::Colour(0xff1E1E1D));
			_p.rect(vx(MeterX), vy(y + 9), m_meter[static_cast<size_t>(t)] * v25(MeterW), v25(8), look::green);
			for(int which = 0; which < 2; ++which)
			{
				const bool on = which ? s.solo(t) : s.mute(t);
				const juce::Rectangle<float> b{vx(colX(11) + (which ? 40.0f : 0.0f)), vy(y + 5), v25(22), v25(16)};
				if(on)
					_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, v25(2));
				else
				{
					const auto r = b.reduced(v25(0.5f));
					_p.frame(r.getX(), r.getY(), r.getWidth(), r.getHeight(), juce::Colour(0xff3A3A38), v25(2), v25(1));
				}
				_p.textV25(b.getCentreX(), vy(y + 17), which ? "S" : "M", 12, on ? look::black : look::mid, 600,
					Align::Centre);
			}
		}
	}

	void MixPage::drawFocus(Painter& _p)
	{
		// Its rule and name; a send effect's sources, the one playing underlined; "sent by", each Track's colour and
		// number over its send
		const bool master = m_focus == MasterFocus;
		_p.rect(vx(M), vy(104), v25(1568), v25(2), master ? look::ink : look::magenta);
		const auto name = tileName(m_focus);
		_p.textV25(vx(M), vy(FocusBase), name, 14, look::ink, 600);
		_p.rect(vx(M), vy(FocusBase + 3), Painter::widthV25(name, 14, 600), v25(1), look::ink);
		if(master)
			return;
		const auto* type = processor().parameter(TypeIds[m_focus]);
		const int current = juce::roundToInt(type->convertFrom0to1(type->getValue()) - type->convertFrom0to1(0));
		for(int i = 0; i < type->getAllValueStrings().size(); ++i)
		{
			const auto b = sourceBox(*type, m_focus, i);
			const auto word = sourceName(*type, i);
			const float w = Painter::widthV25(word, 13, 600), x = b.getCentreX() - w / 2;
			_p.textV25(x, vy(FocusBase), word, 13, i == current ? look::ink : look::mid, 600);
			if(i == current)
				_p.rect(x, vy(FocusBase + 3), w, v25(1), look::ink);
		}
		_p.rect(vx(M), vy(SentY), v25(1568), v25(1), look::hair);
		_p.textV25(vx(M), vy(SentY + 40), "sent by", 13, look::mid);
		for(int t = 0; t < SeqTracks; ++t)
		{
			const float x = pstepX(t);
			_p.rect(vx(x), vy(SentY + 14), v25(PW), v25(3), trackHue(processor().trackColour(t)).c[0].withAlpha(0.45f));
			_p.textV25(vx(x), vy(SentY + 34), juce::String(t + 1), 13, look::mid, 600);
		}
	}

	void MixPage::drawTiles(Painter& _p)
	{
		// Each tile's rule and name (underlined where its focus is open), "out", its meter; the gain reduction; where
		// a focus is open, its tile's values as text
		for(int tile = 0; tile <= MasterFocus; ++tile)
		{
			const bool master = tile == MasterFocus;
			const float x = master ? colX(8) : tileX(tile), w = master ? span(4) : span(2);
			const bool on = !master || m_host.choiceOf("master_on");
			_p.rect(vx(x), vy(TileY), v25(w), v25(2), master ? (on ? look::ink : juce::Colour(0xff2A2A28))
				: look::magenta);
			const auto name = tileName(tile);
			_p.textV25(vx(x), vy(TileY + 22), name, 14, look::ink, 600);
			if(tile == m_focus)
			{
				_p.rect(vx(x), vy(TileY + 25), Painter::widthV25(name, 14, 600), v25(1), look::ink);
				const auto values = tileValues(tile);
				for(size_t k = 0; k < values.size(); ++k)
				{
					const float vxk = vx(colX((master ? 8 : 2 * tile) + static_cast<int>(k)));
					_p.textV25(vxk, vy(TileValues + 18), values[k].name, 14, look::mid);
					_p.textV25(vxk, vy(TileValues + 46), values[k].parameter->getCurrentValueAsText().toLowerCase(),
						26, look::mid, 400);
				}
				if(master)
					_p.textV25(vx(x + 36), vy(TileY + 42), "drive in the values", 13, look::low);
			}
			_p.rect(vx(x), vy(TileMeter), v25(span(2) - 56), v25(6), juce::Colour(0xff1E1E1D));
			if(!master)
				_p.rect(vx(x), vy(TileMeter), m_meter[static_cast<size_t>(16 + tile)] * v25(span(2) - 56), v25(6),
					look::green);
		}
		const float mx = colX(8);
		_p.rect(vx(mx), vy(TileMeter), std::min(1.0f, -m_held / 24) * v25(span(2) - 56), v25(6),
			juce::Colour(0xff8C8C88));
		_p.textV25(vx(mx + span(2) - 44), vy(TileMeter + 8), (m_held < -0.05f ? juce::String::fromUTF8("\xe2\x88\x92")
			+ juce::String(-m_held, 1) : juce::String("0.0")) + " dB", 12, look::mid, 600);
		_p.textV25(vx(colX(10)), vy(TileMeter + 8), "gain reduction", 12, look::mid);
	}
}
