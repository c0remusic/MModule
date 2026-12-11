#include "edDrumsEditorPages.h"

#include <cmath>
#include <unordered_map>
#include <vector>

#include "LockstepAssets.h"
#include "edDrumsParameters.h"

namespace elektron::drums::ui
{
	namespace
	{
		Hue makeHue(const uint32_t _a, const uint32_t _b, const uint32_t _c, const uint32_t _d, const uint32_t _e)
		{
			return {{juce::Colour(_a), juce::Colour(_b), juce::Colour(_c), juce::Colour(_d), juce::Colour(_e)}};
		}

		// The face, Barlow Semi Condensed from the plug-in's data, its two weights and its thin face, and how high its
		// capitals stand in a JUCE font height
		struct Face
		{
			juce::Typeface::Ptr regular, bold, thin;
			float capRatio = 0.7f;
		};

		const Face& face()
		{
			static const Face f = []
			{
				using namespace LockstepAssets;
				Face r;
				r.regular = juce::Typeface::createSystemTypefaceFor(BarlowSemiCondensedMedium_ttf,
					BarlowSemiCondensedMedium_ttfSize);
				r.bold = juce::Typeface::createSystemTypefaceFor(BarlowSemiCondensedSemiBold_ttf,
					BarlowSemiCondensedSemiBold_ttfSize);
				r.thin = juce::Typeface::createSystemTypefaceFor(BarlowSemiCondensedExtraLight_ttf,
					BarlowSemiCondensedExtraLight_ttfSize);
				// The capital's ink, from its outline (a glyph's box is the font's whole height)
				juce::GlyphArrangement ga;
				ga.addLineOfText(juce::Font(r.bold).withHeight(100.0f), "H", 0, 0);
				juce::Path outline;
				ga.createPath(outline);
				const float cap = outline.getBounds().getHeight();
				if(cap > 10)
					r.capRatio = cap / 100.0f;
				return r;
			}();
			return f;
		}

		// The 0's advance in a font, laid out once for each of the few the editor draws in
		float zeroAdvance(const juce::Font& _font)
		{
			struct Known { juce::Typeface* face; float height, kerning, advance; };
			thread_local std::vector<Known> known;
			auto* const face = _font.getTypefacePtr().get();
			for(const auto& k : known)
				if(k.face == face && k.height == _font.getHeight() && k.kerning == _font.getExtraKerningFactor())
					return k.advance;
			juce::GlyphArrangement zero;
			zero.addLineOfText(_font, "0", 0, 0);
			const float advance = zero.getGlyph(0).getRight() - zero.getGlyph(0).getLeft();
			known.push_back({face, _font.getHeight(), _font.getExtraKerningFactor(), advance});
			return advance;
		}

		// A line of text with every digit in the 0's advance, its glyph centred there: Barlow's digits are
		// proportional, and a value that changes must not move its neighbours
		juce::GlyphArrangement arrange(const juce::Font& _font, const juce::String& _text, const float _x,
			const float _baseline)
		{
			const float advance = zeroAdvance(_font);
			juce::GlyphArrangement ga;
			ga.addLineOfText(_font, _text, _x, _baseline);
			float shift = 0;
			for(int i = 0; i < ga.getNumGlyphs(); ++i)
			{
				auto& g = ga.getGlyph(i);
				g.moveBy(shift, 0);
				if(!juce::CharacterFunctions::isDigit(g.getCharacter()))
					continue;
				const float w = g.getRight() - g.getLeft();
				g.moveBy((advance - w) / 2, 0);
				shift += advance - w;
			}
			return ga;
		}

		float widthOf(const juce::GlyphArrangement& _ga, const float _x)
		{
			const int n = _ga.getNumGlyphs();
			return n == 0 ? 0 : _ga.getGlyph(n - 1).getRight() - _x;
		}

		// A line of text laid out once at the origin, in a font: the pages lay out the same few hundred texts at every
		// paint, to draw them and to measure them (a cell's value, a page's words, a text cut to its column), and JUCE
		// 9's shaping made a paint of Master's meters spend a third of it there. The message thread's; dropped whole
		// past a few thousand
		const juce::GlyphArrangement& laidOut(const juce::Font& _font, const juce::String& _text)
		{
			struct Key
			{
				juce::Typeface* face;
				float height, kerning;
				juce::String text;
				bool operator==(const Key& _o) const
				{
					return face == _o.face && height == _o.height && kerning == _o.kerning && text == _o.text;
				}
			};
			struct Hash
			{
				size_t operator()(const Key& _k) const
				{
					return std::hash<const void*>()(_k.face) ^ std::hash<float>()(_k.height) * 31
						^ std::hash<float>()(_k.kerning) * 131 ^ static_cast<size_t>(_k.text.hash()) * 1031;
				}
			};
			thread_local std::unordered_map<Key, juce::GlyphArrangement, Hash> known;
			if(known.size() > 4096)
				known.clear();
			auto [it, fresh] = known.try_emplace(Key{_font.getTypefacePtr().get(), _font.getHeight(),
				_font.getExtraKerningFactor(), _text});
			if(fresh)
				it->second = arrange(_font, _text, 0, 0);
			return it->second;
		}

		// The same, its baseline's start at _x, _baseline
		juce::GlyphArrangement placed(const juce::Font& _font, const juce::String& _text, const float _x,
			const float _baseline)
		{
			auto ga = laidOut(_font, _text);
			ga.moveRangeOfGlyphs(0, -1, _x, _baseline);
			return ga;
		}

		// The style guide's three sizes: 4.0, 3.2, 2.8 mm
		float snapCap(const float _cap)
		{
			return _cap <= 2.8f ? 2.8f : _cap <= 3.4f ? 3.2f : _cap <= 4.4f ? 4.0f : _cap;
		}
	}

	namespace hue
	{
		const Hue g = makeHue(0xff8cc152, 0xff324027, 0xff2f3b29, 0xff46553d, 0xffaad17f);
		const Hue k = makeHue(0xff3a9cc8, 0xff1e3744, 0xff21343e, 0xff324c5a, 0xff86c2dd);
		const Hue a = makeHue(0xffe8903c, 0xff483422, 0xff403225, 0xff5c4938, 0xfff0b47c);
		const Hue b = makeHue(0xff5b8de0, 0xff26334a, 0xff273143, 0xff3a4960, 0xff9bbaec);
		const Hue s = makeHue(0xffe57b64, 0xff472f2c, 0xff3f2e2c, 0xff5b4442, 0xffefab9d);
		const Hue p = makeHue(0xff9282dc, 0xff333149, 0xff302f42, 0xff48465f, 0xffbcb2e9);
		const Hue y = makeHue(0xffe2b44a, 0xff463d26, 0xff3f3828, 0xff5b523c, 0xffe8c472);
		const Hue m = makeHue(0xffd77fc4, 0xff443043, 0xff3d2f3e, 0xff584559, 0xffe6aed9);
		const Hue v = makeHue(0xffb4c450, 0xff3b4127, 0xff373b29, 0xff50563d, 0xffc4d176);
		const Hue w = makeHue(0xffc3c8ce, 0xff3f4145, 0xff393c3f, 0xff53575b, 0xffcbd0d5);
		const Hue t = makeHue(0xffE9DCC2, 0xff3f3b33, 0xff38352e, 0xff59544a, 0xffF3EADA);
	}

	juce::StringArray wordsOf(const Cell& _cell)
	{
		juce::StringArray w;
		for(int i = 0; i < _cell.count(); ++i)
			w.add(i < _cell.labels.size() ? _cell.labels[i] : _cell.valueText(_cell.normalisedOf(i)));
		return w;
	}

	juce::Colour look::column(const int _index)
	{
		static const juce::Colour c[]{blue, green, ink, orange};
		return c[((_index % 4) + 4) % 4];
	}

	const juce::StringArray& trackColourNames()
	{
		static const juce::StringArray names{"IVORY", "CORAL", "ORANGE", "YELLOW", "GREEN", "CYAN", "BLUE", "VIOLET",
			"PINK", "GREY"};
		return names;
	}

	const Hue& trackHue(const int _colour)
	{
		static const std::array<const Hue*, 10> hues{&hue::t, &hue::s, &hue::a, &hue::y, &hue::g, &hue::k, &hue::b, &hue::p,
			&hue::m, &hue::w};
		return *hues[static_cast<size_t>(juce::jlimit(0, 9, _colour))];
	}

	Painter::Painter(juce::Graphics& _g, const float _scale) : g(_g), scale(_scale) {}

	juce::String Painter::faceName()
	{
		const auto& f = face();
		return f.regular->getName() + " / " + f.bold->getName() + " / " + f.thin->getName();
	}

	juce::Font Painter::font(const float _cap, const int _weight)
	{
		const auto& f = face();
		const float cap = snapCap(_cap);
		juce::Font font(_weight >= 600 ? f.bold : f.regular);
		font.setHeight(cap / f.capRatio);
		font.setExtraKerningFactor(cap >= 4 ? 0.0f : 0.02f);
		return font;
	}

	namespace
	{
		// The face at a cap height in mm, unsnapped
		juce::Font fontCap(const float _cap, const int _weight)
		{
			const auto& f = face();
			juce::Font font(_weight >= 600 ? f.bold : f.regular);
			font.setHeight(_cap / f.capRatio);
			return font;
		}
	}

	juce::Font Painter::fontPx(const Px _size, const int _weight)
	{
		return fontCap(capOf(_size), _weight);
	}

	void Painter::textIn(const juce::Font& _font, const float _cap, const float _x, const float _baseline,
		const juce::String& _text, const juce::Colour _colour, const Align _align) const
	{
		if(_text.isEmpty() || hidden(_font, _x, _baseline, _text, _cap, _align))
			return;
		auto ga = placed(_font, _text, _x, _baseline);
		draw(ga, _x, _text, _colour, _align);
	}

	void Painter::textV25(const float _x, const float _baseline, const juce::String& _text, const float _px,
		const juce::Colour _colour, const int _weight, const Align _align) const
	{
		textIn(fontCap(v25Cap(_px), _weight), v25Cap(_px), _x, _baseline, _text, _colour, _align);
	}

	float Painter::widthV25(const juce::String& _text, const float _px, const int _weight)
	{
		return widthOf(laidOut(fontCap(v25Cap(_px), _weight), _text), 0);
	}

	float Painter::textWidth(const juce::String& _text, const float _cap, const int _weight)
	{
		const auto& ga = laidOut(font(_cap, _weight), _text);
		return widthOf(ga, 0);
	}

	void Painter::text(float _x, const float _baseline, const juce::String& _text, const float _cap,
		const juce::Colour _colour, const int _weight, const Align _align) const
	{
		textIn(font(_cap, _weight), _cap, _x, _baseline, _text, _colour, _align);
	}

	void Painter::text(const float _x, const float _baseline, const juce::String& _text, const Px _size,
		const juce::Colour _colour, const int _weight, const Align _align) const
	{
		textIn(fontPx(_size, _weight), capOf(_size), _x, _baseline, _text, _colour, _align);
	}

	float Painter::textWidth(const juce::String& _text, const Px _size, const int _weight)
	{
		const auto& ga = laidOut(fontPx(_size, _weight), _text);
		return widthOf(ga, 0);
	}

	bool Painter::hidden(const juce::Font& _font, const float _x, const float _baseline, const juce::String& _text,
		const float _cap, const Align _align) const
	{
		if(drawnTexts)
			return false;
		// A margin of one unit over the ascent and descent, and over the width: first an em a character, which costs
		// nothing, then the width laid out. The em alone drew Master's names at every frame, cut by its meters' areas
		// on their right, a third of the frame's paint
		const auto out = [&](const float _w)
		{
			const float left = _align == Align::Left ? _x : _align == Align::Right ? _x - _w : _x - _w / 2;
			return outside({left, _baseline - 2 * _cap - 1, _w, 3 * _cap + 2});
		};
		return out(static_cast<float>(_text.length()) * _cap / face().capRatio + 1)
			|| out(widthOf(laidOut(_font, _text), 0) + 1);
	}

	bool Painter::misses(const juce::Rectangle<float> _r) const
	{
		// A margin of one unit over a stroke's width or a curve's antialiasing
		return outside(_r.expanded(1));
	}

	bool Painter::outside(const juce::Rectangle<float> _r) const
	{
		// The clip's bounds in this Graphics' frame (mm), rounded out to whole units, then each rectangle of the region
		// in the window's pixels
		if(!g.getClipBounds().toFloat().intersects(_r))
			return true;
		return m_region && !m_region->intersectsRectangle(((_r + m_origin) * scale).getSmallestIntegerContainer());
	}

	void Painter::draw(juce::GlyphArrangement& _ga, const float _x, const juce::String& _text,
		const juce::Colour _colour,
		const Align _align) const
	{
		if(drawnTexts)
			drawnTexts->add(_text);
		if(_align != Align::Left)
		{
			const float w = widthOf(_ga, _x);
			_ga.moveRangeOfGlyphs(0, -1, _align == Align::Right ? -w : -w / 2, 0);
		}
		g.setColour(_colour);
		_ga.draw(g);
	}

	float Painter::box(const float _x, const float _y, const juce::String& _text, const juce::Colour _fill) const
	{
		const float w = std::max(look::BoxW, textWidth(_text, Px{12}, 600) + 2);
		rect(_x, _y - look::BoxH / 2, w, look::BoxH, _fill);
		text(_x + w / 2, _y + capOf(Px{12}) / 2, _text, Px{12}, look::black, 600, Align::Centre);
		return w;
	}

	float Painter::title(const float _x, const float _baseline, const juce::String& _text, const Px _size,
		const juce::Colour _colour) const
	{
		// The mockups' square: 0.56 em, a gap of 0.28 em
		const float em = static_cast<float>(_size.px) / 3, side = 0.56f * em;
		rect(_x, _baseline - side, side, side, _colour);
		text(_x + side + 0.28f * em, _baseline, _text, _size, look::ink, 600);
		return side + 0.28f * em + textWidth(_text, _size, 600);
	}

	void Painter::encoder(const float _x, const float _y, const float _value, const bool _bipolar,
		const juce::String& _text, const juce::String& _unit, const juce::Colour _colour) const
	{
		// The mockups' SVG in a box of 100 drawn at 26 mm: ring radius 40, stroke 7, dot 6.5 with a ring of 3
		const float k = look::Encoder / 100, r = 40 * k, from = juce::degreesToRadians(-135.0f),
			to = juce::degreesToRadians(135.0f);
		const auto stroke = juce::PathStrokeType(7 * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
		const auto arc = [&](const float _a0, const float _a1, const juce::Colour _c)
		{
			juce::Path p;
			p.addCentredArc(_x, _y, r, r, 0, _a0, _a1, true);
			g.setColour(_c);
			g.strokePath(p, stroke);
		};
		arc(from, to, look::hair);
		const float v = juce::jlimit(0.0f, 1.0f, _value), at = from + (to - from) * v, start = _bipolar ? 0.0f : from;
		if(std::abs(at - start) > 0.01f)
			arc(std::min(start, at), std::max(start, at), _colour);
		dot(_x + r * std::sin(at), _y - r * std::cos(at), 6.5f * k, look::black, _colour, 3 * k);
		const bool unit = _unit.isNotEmpty();
		// 20 px, 16 for a value of more than four characters; the unit at 12 under it
		text(_x, _y + (unit ? 1 : 8) * k, _text, Px{_text.length() > 4 ? 16 : 20}, look::ink, 600, Align::Centre);
		if(unit)
			text(_x, _y + 24 * k, _unit, Px{12}, look::mid, 500, Align::Centre);
	}

	std::vector<juce::Rectangle<float>> Painter::wordBoxes(float _x, const float _baseline,
		const juce::StringArray& _words,
		const Px _size, const float _gap)
	{
		// Each word in its semibold width, chosen or not, so that a choice never moves its neighbours
		std::vector<juce::Rectangle<float>> boxes;
		const float cap = capOf(_size);
		for(const auto& word : _words)
		{
			const float w = textWidth(word, _size, 600);
			boxes.emplace_back(_x, _baseline - cap - 1.5f, w, cap + 4.5f);
			_x += w + _gap;
		}
		return boxes;
	}

	std::vector<juce::Rectangle<float>> Painter::words(const float _x, const float _baseline,
		const juce::StringArray& _words, const int _on, const Px _size,
			const juce::Colour _accent, const float _gap) const
	{
		auto boxes = wordBoxes(_x, _baseline, _words, _size, _gap);
		for(int i = 0; i < _words.size(); ++i)
		{
			const bool on = i == _on;
			const auto& b = boxes[static_cast<size_t>(i)];
			text(b.getX(), _baseline, _words[i], _size, on ? look::ink : look::mid, on ? 600 : 500);
			// The underline 1.4 mm under the baseline, 0.8 mm thick, as the mockups' text-decoration
			if(on)
				rect(b.getX(), _baseline + 1.4f, textWidth(_words[i], _size, 600), 0.8f, _accent);
		}
		return boxes;
	}

	namespace
	{
		juce::Font thinFont(const Px _size)
		{
			const auto& f = face();
			juce::Font font(f.thin);
			font.setHeight(Painter::capOf(_size) / f.capRatio);
			return font;
		}
	}

	void Painter::thin(const float _x, const float _baseline, const juce::String& _text, const Px _size,
		const juce::Colour _colour, const Align _align) const
	{
		const auto f = thinFont(_size);
		if(_text.isEmpty() || hidden(f, _x, _baseline, _text, capOf(_size), _align))
			return;
		auto ga = placed(f, _text, _x, _baseline);
		draw(ga, _x, _text, _colour, _align);
	}

	float Painter::thinWidth(const juce::String& _text, const Px _size)
	{
		const auto& ga = laidOut(thinFont(_size), _text);
		return widthOf(ga, 0);
	}

	float Painter::value(const float _x, const float _baseline, const juce::String& _number, const juce::String& _unit,
		const Px _size, const juce::Colour _colour, const Px _unitSize) const
	{
		thin(_x, _baseline, _number, _size, _colour);
		float w = thinWidth(_number, _size);
		if(_unit.isNotEmpty())
		{
			// The mockups' unit: 6 px after the number, grey, medium
			text(_x + w + 2, _baseline, _unit, _unitSize, look::mid);
			w += 2 + textWidth(_unit, _unitSize);
		}
		return w;
	}

	void Painter::icon(const Icon _icon, const float _x, const float _y, const float _s, const float _v,
		const juce::Colour _colour) const
	{
		// v17-lib.js icon(): its lines grey at 1.8 px and 60 %, its position in colour at 2.2 px, its dots in colour
		using Pts = std::vector<juce::Point<float>>;
		std::vector<Pts> lines, hi;
		struct Dot { float x, y, z; };
		std::vector<Dot> dots;
		const float s = _s, c = _y + s / 2, b = _y + s, v = juce::jlimit(0.0f, 1.0f, _v);
		const float pi = juce::MathConstants<float>::pi;
		const auto curve = [](const int _n, const std::function<juce::Point<float>(float)>& _f)
		{
			Pts p;
			for(int i = 0; i <= _n; ++i)
				p.push_back(_f(static_cast<float>(i) / static_cast<float>(_n)));
			return p;
		};
		const auto head = [](const Pts& _p, const float _share)
		{
			const size_t n = std::max<size_t>(2,
				static_cast<size_t>(std::lround(_share * static_cast<float>(_p.size()))));
			return Pts(_p.begin(), _p.begin() + static_cast<long>(std::min(n, _p.size())));
		};
		const auto adsr = [&](const int _stage)
		{
			const Pts p{{_x, b}, {_x + .15f * s, _y + .1f * s}, {_x + .35f * s, _y + .1f * s}, {_x + .6f * s,
				_y + .55f * s},
				{_x + .82f * s, _y + .55f * s}, {_x + s, b}};
			lines.push_back(p);
			hi.push_back({p[static_cast<size_t>(_stage)], p[static_cast<size_t>(_stage + 1)]});
		};
		const auto arcAround = [&](const float _r, const float _share)
		{
			return curve(30, [&](const float _t)
			{
				const float a = -pi * 1.25f + _t * _share * pi * 1.5f;
				return juce::Point<float>(_x + s / 2 + std::cos(a) * _r, c + std::sin(a) * _r);
			});
		};
		switch(_icon)
		{
		case Icon::None:
			return;
		case Icon::Tune:
		{
			const float n = 1 + v * 4;
			lines.push_back(curve(60, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - std::sin(t * n * 2 * pi) * s * .32f);
			}));
			hi.push_back(curve(30, [&](float t)
			{
				return juce::Point<float>(_x + t * s * .5f, c - std::sin(t * .5f * n * 2 * pi) * s * .32f);
			}));
			break;
		}
		case Icon::Attack: adsr(0); break;
		case Icon::Hold: adsr(1); break;
		case Icon::Decay: adsr(2); break;
		case Icon::Sustain: adsr(3); break;
		case Icon::Release: adsr(4); break;
		case Icon::Delay:
			lines.push_back({{_x, b}, {_x + s, b}});
			hi.push_back({{_x, b}, {_x + .3f * s, b}});
			lines.push_back({{_x + .3f * s, b}, {_x + .45f * s, _y + .1f * s}, {_x + s, _y + .1f * s}});
			break;
		case Icon::Cutoff:
		case Icon::HighPass:
		{
			const float k = .15f + v * .7f;
			const bool low = _icon == Icon::Cutoff;
			lines.push_back(curve(40, [&](float t)
			{
				const float fall = low ? (t > k ? (t - k) * 2.2f * s : 0.0f) : (t < k ? (k - t) * 2.2f * s : 0.0f);
				return juce::Point<float>(_x + t * s, std::min(b, _y + .2f * s + fall));
			}));
			dots.push_back({_x + k * s, _y + .2f * s, 2.5f / 3});
			if(low)
				hi.push_back({{_x, _y + .2f * s}, {_x + k * s, _y + .2f * s}});
			break;
		}
		case Icon::Reso:
		{
			const auto f = [&](const float _t)
			{
				return juce::Point<float>(_x + _t * s,
					b - .2f * s - (.25f + v * .5f) * s * std::exp(-(_t - .5f) * (_t - .5f) / .01f));
			};
			lines.push_back(curve(40, f));
			hi.push_back(curve(20, [&](float t) { return f(.4f + t * .2f); }));
			break;
		}
		case Icon::Width:
		{
			const float ww = .05f + v * .08f;
			lines.push_back(curve(40, [&](float t)
			{
				return juce::Point<float>(_x + t * s, b - .15f * s - .65f * s * std::exp(-(t - .5f) * (t - .5f) / ww));
			}));
			break;
		}
		case Icon::Band:
		{
			const float gain = (v - .5f) * 1.2f;
			lines.push_back({{_x, c}, {_x + s, c}});
			hi.push_back(curve(40, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - gain * s * std::exp(-(t - .5f) * (t - .5f) / .02f));
			}));
			break;
		}
		case Icon::Depth:
			lines.push_back({{_x + s / 2, _y}, {_x + s / 2, b}});
			hi.push_back({{_x + s / 2, c}, {_x + s / 2, c - (v - .5f) * s}});
			dots.push_back({_x + s / 2, c - (v - .5f) * s, 2.5f / 3});
			break;
		case Icon::Bit:
		{
			const int n = 2 + juce::roundToInt(v * 6);
			Pts p;
			for(int i = 0; i < n; ++i)
			{
				const float fi = static_cast<float>(i), fn = static_cast<float>(n);
				p.push_back({_x + fi * s / fn, b - fi * s / fn});
				p.push_back({_x + (fi + 1) * s / fn, b - fi * s / fn});
			}
			hi.push_back(p);
			break;
		}
		case Icon::Wave:
			lines.push_back(curve(60, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - std::sin(t * 22) * std::exp(-2.5f * t) * s * .35f);
			}));
			hi.push_back({{_x + v * s, _y}, {_x + v * s, b}});
			break;
		case Icon::Level:
			lines.push_back({{_x, b}, {_x + s, b}, {_x + s, _y}, {_x, b}});
			hi.push_back({{_x, b}, {_x + v * s, b - v * s}, {_x + v * s, b}});
			break;
		case Icon::Pan:
		{
			const float a = -pi / 2 + (v - .5f) * pi, oy = b - .1f * s;
			lines.push_back(curve(30, [&](float t)
			{
				return juce::Point<float>(_x + s / 2 + std::cos(pi + t * pi) * s * .45f,
					oy + std::sin(pi + t * pi) * s * .45f);
			}));
			hi.push_back({{_x + s / 2, oy}, {_x + s / 2 + std::cos(a) * s * .45f, oy + std::sin(a) * s * .45f}});
			dots.push_back({_x + s / 2, oy, 2.5f / 3});
			break;
		}
		case Icon::Drive:
			lines.push_back(curve(40, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - std::tanh((t - .5f) * (2 + v * 10)) * s * .4f);
			}));
			break;
		case Icon::Echo:
			for(int i = 0; i < 5; ++i)
			{
				const float xx = _x + (.1f + static_cast<float>(i) * .2f) * s, hh = s * .8f * std::pow(.65f,
					static_cast<float>(i));
				(v > 0 && static_cast<float>(i) / 5 < v ? hi : lines).push_back({{xx, b}, {xx, b - hh}});
			}
			break;
		case Icon::Verb:
		{
			lines.push_back({{_x + .1f * s, b}, {_x + .1f * s, _y + .1f * s}});
			const auto p = curve(40, [&](float t)
			{
				return juce::Point<float>(_x + (.1f + t * .85f) * s,
					b - .9f * s * std::exp(-4 * t) * (.75f + .25f * std::sin(t * 90)));
			});
			lines.push_back(p);
			if(v > 0)
				hi.push_back(head(p, v));
			break;
		}
		case Icon::Chorus:
		{
			const auto a = curve(40, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - std::sin(t * pi * 3) * s * .28f);
			});
			lines.push_back(a);
			lines.push_back(curve(40, [&](float t)
			{
				return juce::Point<float>(_x + t * s, c - std::sin(t * pi * 3 + .9f) * s * .28f);
			}));
			if(v > 0)
				hi.push_back(head(a, v));
			break;
		}
		case Icon::Phaser:
		{
			const auto p = curve(60, [&](float t)
			{
				return juce::Point<float>(_x + t * s,
					_y + .25f * s + s * .55f * (std::exp(-(t - .3f) * (t - .3f) / .003f)
					+ std::exp(-(t - .7f) * (t - .7f) / .003f)));
			});
			lines.push_back(p);
			if(v > 0)
				hi.push_back(head(p, v));
			break;
		}
		case Icon::Shape:
			lines.push_back({{_x, c}, {_x + s * .25f, _y + .15f * s}, {_x + s * .75f, b - .15f * s}, {_x + s, c}});
			break;
		case Icon::Choice:
			lines.push_back(arcAround(s * .42f, 1));
			dots.push_back({_x + s / 2, c, (v > 0 ? 3.0f : 1.5f) / 3});
			break;
		}
		for(const auto& p : lines)
			poly(p, look::mid.withMultipliedAlpha(0.6f), 0.6f);
		for(const auto& p : hi)
			poly(p, _colour, 0.73f);
		for(const auto& d : dots)
		{
			g.setColour(_colour);
			const float r = d.z + 0.5f / 3;
			g.fillEllipse(d.x - r, d.y - r, 2 * r, 2 * r);
		}
	}

	void Painter::rect(const float _x, const float _y, const float _w, const float _h, const juce::Colour _colour,
		const float _radius) const
	{
		if(_w <= 0 || _h <= 0 || misses({_x, _y, _w, _h}))
			return;
		g.setColour(_colour);
		if(_radius < 0.2f)
			g.fillRect(juce::Rectangle<float>(_x, _y, _w, _h));
		else
			g.fillRoundedRectangle(_x, _y, _w, _h, std::min(_radius, std::min(_w, _h) / 2));
	}

	void Painter::frame(const float _x, const float _y, const float _w, const float _h, const juce::Colour _colour,
		const float _radius, const float _line) const
	{
		if(misses(juce::Rectangle<float>(_x, _y, _w, _h).expanded(_line)))
			return;
		g.setColour(_colour);
		g.drawRoundedRectangle(_x, _y, _w, _h, _radius, _line);
	}

	void Painter::line(const float _x0, const float _y0, const float _x1, const float _y1, const juce::Colour _colour,
		const float _width) const
	{
		if(misses(juce::Rectangle<float>(juce::Point<float>(_x0, _y0), {_x1, _y1}).expanded(_width)))
			return;
		g.setColour(_colour);
		g.drawLine(_x0, _y0, _x1, _y1, _width);
	}

	void Painter::poly(const std::vector<juce::Point<float>>& _points, const juce::Colour _colour, const float _width) const
	{
		if(_points.size() < 2
			|| misses(juce::Rectangle<float>::findAreaContainingPoints(_points.data(), static_cast<int>(_points.size()))
				.expanded(_width)))
			return;
		juce::Path path;
		path.startNewSubPath(_points[0]);
		for(size_t i = 1; i < _points.size(); ++i)
			path.lineTo(_points[i]);
		g.setColour(_colour);
		g.strokePath(path, juce::PathStrokeType(_width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}

	void Painter::dot(const float _x, const float _y, const float _r, const juce::Colour _fill, const juce::Colour _ring,
		const float _line) const
	{
		if(misses(juce::Rectangle<float>(_x - _r, _y - _r, 2 * _r, 2 * _r).expanded(_line)))
			return;
		g.setColour(_fill);
		g.fillEllipse(_x - _r, _y - _r, 2 * _r, 2 * _r);
		g.setColour(_ring);
		g.drawEllipse(_x - _r, _y - _r, 2 * _r, 2 * _r, _line);
	}

	bool Cell::isList() const
	{
		return !labels.isEmpty() || dynamic_cast<const juce::AudioParameterChoice*>(parameter)
			|| dynamic_cast<const juce::AudioParameterBool*>(parameter);
	}

	int Cell::count() const
	{
		if(!labels.isEmpty())
			return labels.size();
		if(const auto* c = dynamic_cast<const juce::AudioParameterChoice*>(parameter))
			return c->choices.size();
		if(dynamic_cast<const juce::AudioParameterBool*>(parameter))
			return 2;
		if(!parameter)
			return 1;
		const auto& r = parameter->getNormalisableRange();
		return juce::roundToInt(r.end - r.start) + 1;
	}

	int Cell::index() const
	{
		return parameter ? indexOf(parameter->getValue()) : 0;
	}

	int Cell::noteOf(const int _note) const
	{
		const int n = _note + shift;
		return bound ? juce::jlimit(60 - bound, 60 + bound, n) : juce::jlimit(0, 127, n);
	}

	float Cell::normalisedOf(const int _index) const
	{
		if(!parameter)
			return 0;
		return parameter->convertTo0to1(parameter->getNormalisableRange().start + static_cast<float>(_index));
	}

	int Cell::indexOf(const float _normalised) const
	{
		if(!parameter)
			return 0;
		return juce::roundToInt(parameter->convertFrom0to1(_normalised) - parameter->getNormalisableRange().start);
	}

	juce::String Cell::valueText(const float _normalised) const
	{
		if(!parameter)
			return juce::String::fromUTF8("\xe2\x80\x94");	// an em dash: nothing behind it
		const auto& r = parameter->getNormalisableRange();
		const float plain = parameter->convertFrom0to1(_normalised);
		const int n = juce::roundToInt(plain);
		switch(format)
		{
		case Format::Pan:
			return n == 64 ? juce::String("C") : n < 64 ? "L" + juce::String(64 - n) : "R" + juce::String(n - 64);
		case Format::Pattern:
			return juce::String::charToString(static_cast<juce::juce_wchar>('A' + (n - 1) / 16))
				+ juce::String((n - 1) % 16 + 1).paddedLeft('0', 2);
		case Format::Chokes:
		{
			juce::StringArray tracks;
			for(int t = 0; t < 16; ++t)
				if(n & (1 << t))
					tracks.add(juce::String(t + 1));
			return tracks.isEmpty() ? juce::String("NONE") : tracks.joinIntoString(",");
		}
		case Format::Pitch:
			return parameters::noteName(noteOf(n));
		case Format::Plain:
			break;
		}
		if(isList())
		{
			const int i = juce::roundToInt(plain - r.start);
			// A value past the labels (a Cycles machine's VEL TARGET on another machine) as the host names it
			if(i < labels.size())
				return labels[i];
			if(const auto* c = dynamic_cast<const juce::AudioParameterChoice*>(parameter))
				return c->choices[i].toUpperCase();
			return i ? "ON" : "OFF";
		}
		// The free rates, as the host shows them (parameters::rateText)
		if(dynamic_cast<const juce::AudioParameterFloat*>(parameter))
			return parameter->getText(_normalised, 0);
		// In its unit where the parameter has one (parameters::valueText), else the number, signed where it can be
		const auto unit = parameter->getText(_normalised, 0);
		if(unit != juce::String(n))
			return unit;
		juce::String text = (r.start < 0 && n > 0 ? "+" : "") + juce::String(n);
		if(n < 0)
			text = juce::String::fromUTF8("\xe2\x88\x92") + juce::String(-n);	// U+2212
		return text;
	}
}
