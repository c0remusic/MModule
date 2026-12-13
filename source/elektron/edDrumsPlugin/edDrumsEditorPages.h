#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

// What the Lockstep editor draws with (.scratch/elektron-drums/concepts/t.html, t-ui-spec.md, t-style-guide.md): the
// unit's millimetres, the palette, a painter that writes in millimetres, and the screen's model: value cells bound to
// host parameters, the areas the mouse acts on, and the areas whose state each frame watches to repaint them alone.
namespace elektron::drums::ui
{
	// The unit, in mm: concept B (ticket 10 of .scratch/lockstep-redesign), 640 x 336, 3 px/mm at 1920 x 1008
	constexpr float UnitWidth = 640, UnitHeight = 336;
	// The screen's pages keep the frame they were drawn in, the screen at 12, 12; the unit's screen stands at 14, 24,
	// under the top bar (ticket 01 of .scratch/lockstep-v25), so a page is drawn, hit and repainted that much further
	// (Editor::toPx, the Hit's and the Region's unit)
	constexpr float PageDX = 2, PageDY = 12;
	constexpr float ScreenX = 12, ScreenY = 12, ScreenW = 466, ScreenH = 230.5f;
	constexpr float Col = 19.25f;	// the screen's 24 columns, from x 16
	constexpr float cx(const float _k) { return 16 + _k * Col; }
	// The 16 Tracks under the screen, in the unit's frame: a column each from x 14, the name's pane, the PLAY light,
	// the step key, the Lock strip; drawn flat since the plates went (ticket 01 of .scratch/lockstep-v25), 8 mm lower
	// than the plates had them, under the screen moved down
	constexpr float TrackX = 14, TrackPitch = 466.0f / 16;
	constexpr float TrackTop = 261, StepTop = 279, StripY = 311.5f, StripH = 8, TrackBottom = 320;
	// The top bar of the v25 mockup (.scratch/elektron-drums-v2/mockup/v25-four-pages.html), 1600 x 840 over the
	// unit's 640 x 336 mm: a mockup pixel is 0.4 mm, in the unit's frame; its text sizes in those pixels are a cap of
	// 0.7 of them, Barlow's capitals
	constexpr float v25(const float _px) { return _px * 0.4f; }
	constexpr float v25Cap(const float _px) { return _px * 0.4f * 0.7f; }
	constexpr float BarBottom = v25(47);	// the bar's hairline
	// A word the pointer takes: 28 x 26 of the mockup's pixels at least (v24), its text, _w mm wide at _px, in the
	// middle
	inline juce::Rectangle<float> wordHitV25(const float _x, const float _baseline, const float _w, const float _px)
	{
		const float w = std::max(_w, v25(28)), h = v25(26), middle = _baseline - v25Cap(_px) / 2;
		return {_x + _w / 2 - w / 2, middle - h / 2, w, h};
	}
	// The gap between a list's name and its word on the v25 Track page, at _px (a tile's 13, a focus' 15)
	constexpr float choiceGap(const float _px) { return v25(_px < 15 ? 4.0f : 5.0f); }

	// A section's hue: the ring, three darks (rule, fill, cell), the light
	struct Hue
	{
		juce::Colour c[5];
	};

	namespace colour
	{
		const juce::Colour ink{0xffECEBE4}, mid{0xffA6A6A0}, dim{0xff8C8C87}, faint{0xff2C2D2F}, grey{0xff9C9690};
		const juce::Colour lock{0xffF2483C}, lockLight{0xffE8948A}, base{0xff8E8C88}, cellBack{0xff141517};
		const juce::Colour meterGreen{0xff7CC58A}, meterAmber{0xffD3AC4A}, meterRed{0xffD9553F}, unlit{0xff222325};
		const juce::Colour button{0xff1F2022}, panel{0xff0B0C0D}, panelLine{0xff3A3B3D}, rule{0xff4A4B4D};
		// Printed on the aluminium plate, outside the screen and the LCDs: the plates' own ink
		const juce::Colour plateInk{0xff38383A};
		// Concept B's deck (ticket 10): a Track name's ink on its pane's glass
		const juce::Colour oled{0xffE8ECF0}, oledDim{0xff8C9096};
	}

	namespace hue
	{
		extern const Hue g, k, a, b, s, p, y, m, v, w, t;
	}

	// The redesign of 2026-11-29 (.scratch/lockstep-redesign, its mockups v5 to v10): a black screen, thin white lines,
	// colours for sections, effects and libraries, none for a Track. Pages move to it one ticket at a time
	namespace look
	{
		const juce::Colour black{0xff000000}, ink{0xffF2F2EE}, mid{0xff8C8C88}, low{0xff4A4A48}, hair{0xff262625};
		const juce::Colour blue{0xff2F7BFF}, green{0xff19D46E}, orange{0xffFF6A1A}, red{0xffFF3B47}, yellow{0xffFFD21F};
		const juce::Colour magenta{0xffE040FB}, cyan{0xff19C8E0}, violet{0xff9B7BFF}, sky{0xff3D8BFF};
		const juce::Colour meterGreen{0xff19D46E}, meterYellow{0xffFFD21F}, meterRed{0xffFF3B47}, meterBack{0xff161615};
		// An encoder's colour by its column of four: blue, green, white, orange
		juce::Colour column(int _index);
		// The two panes side by side on the golden ratio: 279 and 171 mm of the screen's 456 inside its margins
		constexpr float Left = ScreenX + 5, Top = ScreenY + 16,
			Right = ScreenX + ScreenW - 5, Bottom = ScreenY + ScreenH - 5;
		constexpr float Major = 279, Minor = 171, Gap = 6;
		// An encoder's diameter; a Track's numbered box
		constexpr float Encoder = 26, BoxW = 22.0f / 3, BoxH = 6;
	}

	// A text size in pixels of the 1600 x 1000 window, as the mockups give it: 12 to 30, even
	struct Px
	{
		int px;
	};

	// The v17 grammar's coordinates (.scratch/lockstep-redesign/issues/12): the mockups draw the screen in pixels of a
	// 1398 x 692 picture, 3 to the mm from the screen's top left
	constexpr float sx(const float _px) { return ScreenX + _px / 3; }
	constexpr float sy(const float _px) { return ScreenY + _px / 3; }

	// A value's small drawing in the v17 grammar (v17-lib.js icon()): what kind of value it is, its position drawn in
	// colour
	enum class Icon { None, Tune, Attack, Hold, Decay, Sustain, Release, Delay, Cutoff, HighPass, Reso, Width, Band,
		Depth,
		Bit, Wave, Level, Pan, Drive, Echo, Verb, Chorus, Phaser, Shape, Choice };

	// A Track's colour (Processor::trackColour), the mockup's ten: its name, and the hue whose first shade it is
	const juce::StringArray& trackColourNames();
	const Hue& trackHue(int _colour);

	// Writes in mm on a Graphics scaled to the window. Text at the three sizes of the style guide (cap height 4.0, 3.2
	// and 2.8 mm), at a baseline
	class Painter
	{
	public:
		Painter(juce::Graphics& _g, float _scale);

		enum class Align { Left, Centre, Right };
		void text(float _x, float _baseline, const juce::String& _text, float _cap, juce::Colour _colour,
			int _weight = 500, Align _align = Align::Left) const;
		static float textWidth(const juce::String& _text, float _cap, int _weight = 500);
		// The redesign's sizes, unsnapped: a size in px is a cap height of px / 3 x 0.7 mm (Barlow's capitals, 0.7 em)
		void text(float _x, float _baseline, const juce::String& _text, Px _size, juce::Colour _colour,
			int _weight = 500, Align _align = Align::Left) const;
		static float textWidth(const juce::String& _text, Px _size, int _weight = 500);
		static float capOf(Px _size) { return static_cast<float>(_size.px) / 3 * 0.7f; }
		static juce::Font fontPx(Px _size, int _weight);
		// The v25 mockup's sizes, in its pixels (ui::v25Cap), unsnapped
		void textV25(float _x, float _baseline, const juce::String& _text, float _px, juce::Colour _colour,
			int _weight = 500, Align _align = Align::Left) const;
		static float widthV25(const juce::String& _text, float _px, int _weight = 500);
		void rect(float _x, float _y, float _w, float _h, juce::Colour _colour, float _radius = 0) const;
		void frame(float _x, float _y, float _w, float _h, juce::Colour _colour, float _radius, float _line) const;
		void line(float _x0, float _y0, float _x1, float _y1, juce::Colour _colour, float _width) const;
		void poly(const std::vector<juce::Point<float>>& _points, juce::Colour _colour, float _width) const;
		void dot(float _x, float _y, float _r, juce::Colour _fill, juce::Colour _ring, float _line) const;

		juce::Graphics& g;
		const float scale;

		// The style guide's face, Barlow Semi Condensed (Medium, SemiBold and ExtraLight, in the plug-in's data), every
		// digit in the 0's advance. Its names, for the test's report
		static juce::String faceName();
		// The face at a cap height in mm, for a mm-scaled Graphics: a component in pixels scales its height
		static juce::Font font(float _cap, int _weight);
		// For a test: where set, every text drawn is added to it (the sweep of names shown, ticket 27)
		static inline juce::StringArray* drawnTexts = nullptr;

		// The redesign's pieces. A Track's box: its number (or a name) in black, centred in _fill, its left edge at _x
		// and its middle at _y; returns its width
		float box(float _x, float _y, const juce::String& _text, juce::Colour _fill) const;
		// A title: a square of its colour standing on the baseline like a capital, then the words; returns the width
		float title(float _x, float _baseline, const juce::String& _text, Px _size, juce::Colour _colour) const;
		// An encoder centred at _x, _y: its ring from -135 to 135 degrees, the arc in _colour from the start (from the
		// middle when _bipolar) to _value, a dot there, the value inside and its unit under it
		void encoder(float _x, float _y, float _value, bool _bipolar,
			const juce::String& _text, const juce::String& _unit,
			juce::Colour _colour) const;
		// Words in a row at a baseline, the one at _on in ink, semibold and underlined in _accent;
		// returns each word's box
		std::vector<juce::Rectangle<float>> words(float _x, float _baseline, const juce::StringArray& _words, int _on,
			Px _size, juce::Colour _accent, float _gap) const;
		static std::vector<juce::Rectangle<float>> wordBoxes(float _x, float _baseline, const juce::StringArray& _words,
			Px _size, float _gap);

		// The v17 grammar's thin numerals, Barlow Semi Condensed ExtraLight (chosen 2026-11-30), every digit in the 0's
		// advance
		void thin(float _x, float _baseline, const juce::String& _text, Px _size, juce::Colour _colour,
			Align _align = Align::Left) const;
		static float thinWidth(const juce::String& _text, Px _size);
		// A value in thin numerals and its unit after it, smaller, grey, in the medium face; returns the whole width
		float value(float _x, float _baseline, const juce::String& _number, const juce::String& _unit, Px _size,
			juce::Colour _colour, Px _unitSize = Px{12}) const;
		// A value's small drawing in a square of side _s at _x, _y: its lines in grey, its position _v (0 to 1) in
		// _colour
		void icon(Icon _icon, float _x, float _y, float _s, float _v, juce::Colour _colour) const;
		// What this paint redraws in the window's pixels, where the Graphics knows only its bounds (nullptr: those
		// bounds alone), and this Graphics' origin in the window's frame (mm): what falls outside every one of its
		// rectangles is skipped too
		void within(const juce::RectangleList<int>* _px, const juce::Point<float> _origin)
		{
			m_region = _px;
			m_origin = _origin;
		}
		// Whether _r, in this Graphics' frame, falls wholly outside what this paint redraws: no path built for it then
		bool misses(juce::Rectangle<float> _r) const;
	private:
		const juce::RectangleList<int>* m_region = nullptr;
		juce::Point<float> m_origin;
		// Whether _r, in this Graphics' frame, falls wholly outside what this paint redraws
		bool outside(juce::Rectangle<float> _r) const;
		// Whether _text at _x, _baseline, its capitals _cap high, falls wholly outside what this paint redraws: not
		// drawn then (but for a test that collects the texts drawn). Its width is taken first as a glyph's height a
		// character, more than any of the faces' glyphs is wide, then as _font lays it out
		bool hidden(const juce::Font& _font, float _x, float _baseline, const juce::String& _text, float _cap,
			Align _align) const;
		// The text overloads' one body: culled by hidden, laid out, drawn
		void textIn(const juce::Font& _font, float _cap, float _x, float _baseline, const juce::String& _text,
			juce::Colour _colour, Align _align) const;
		void draw(juce::GlyphArrangement& _ga, float _x, const juce::String& _text,
			juce::Colour _colour, Align _align) const;
	};

	// A value cell bound to a host parameter: its name, its value, and for a continuous one a thin cursor. Dragged
	// horizontally; a list of more than two values opens the selector on a click, a list of two toggles
	struct Cell
	{
		// Cell: name, value, cursor. Plain: the same without a cursor. Field: name and value on a title line. Title:
		// the value alone, right-aligned on a block's title line. Button: a toggle drawn as a button. Segments: a
		// toggle drawn as two joined segments. Fader: a Master strip's level tick. Small: a strip's output
		// Encoder and Words, the redesign's: an encoder in its column's colour over its name, dragged up and down; a
		// list as words in a row, a word clicked chosen. Level and Thin, the v17 grammar's: a level's tick across a
		// horizontal meter, dragged sideways; a value's name over its thin numerals (its icon before them where it has
		// one), dragged like an encoder. Row and Name, Sound's (ticket 02): a value in an overview's row, its drawing,
		// its name and its value at 16 px; a list's value alone at 16 px, semibold (the Track's machine in the header).
		// Value, Choice and Kind, the v25 Track page's (ticket 02 of .scratch/lockstep-v25), in the mockup's pixels:
		// a tile's value, its name at 14 over its number at 26 and its gauge in the accent; a list on a tile's
		// choices line, its name then its word, at px; a tile's kind, its word alone in the accent at px. Value's box
		// starts 6 px left of its text, Choice's and Kind's at their text, their text in the middle of their height
		// Tick and Line, the v25 Mix page's (ticket 06): a level's tick across a meter of the box's width less 72 px,
		// its number after it at 15 px; a value on a row, its number at px over its gauge, 6 px in from the box's left.
		// Both dragged up and down as a tile's value
		enum class Look { Cell, Plain, Field, Title, Button, Segments, Fader, Small, Encoder, Words, Level, Thin, Row,
			Name, Value, Choice, Kind, Tick, Line };
		// Pitch: a note name, the value plus shift (ticket 39: PITCH shows NOTE plus TUNE's distance from its reference)
		enum class Format { Plain, Pan, Pattern, Chokes, Pitch };
		int shift = 0;
		juce::RangedAudioParameter* tune = nullptr;	// Pitch: the TUNE it holds, set to tuneTo as the cell is touched
		int tuneTo = 0;
		int tuneReference = 0;		// Pitch: what TUNE takes where the pitch shown stops at the bound
		int bound = 0;				// Pitch: the semitones about C4 the machine plays at most (SOPHIE, VINTAGE)
		int noteOf(int _note) const;	// Pitch: a NOTE plus the shift, as the machine plays it

		juce::RangedAudioParameter* parameter = nullptr;	// nullptr: a greyed cell with no engine behind it
		juce::String name;
		float x = 0, y = 0, w = 0, h = 18;					// mm: the name's top left, the width with its gutter
		const Hue* hue = &hue::t;
		juce::Colour accent = look::ink;	// Encoder and Words: the arc's or the underline's colour; Thin: the value's
		Icon icon = Icon::None;				// Thin: its drawing before it
		int px = 24;						// Thin: its numerals' size in the mockups' pixels
		juce::StringArray labels;	// what a list shows for each value from its range's start, else the parameter's
		Look look = Look::Cell;
		Format format = Format::Plain;
		bool visible = true;
		bool off = false;			// greyed: no engine behind it
		bool reversed = false;		// Segments: the second label first
		bool dim = false;			// Tick and Line: in grey (a Track that does not sound, a send at 0)
		juce::String section;		// the block: its focus, its off state, a lock line's subtitle

		bool isList() const;
		int index() const;			// a list's value, from 0
		int count() const;			// a list's values
		// A list's value _index (from 0) as the parameter's normalised value, and back: labels may name the first
		// values of its range only (VEL TARGET's chain targets off a Cycles Track)
		float normalisedOf(int _index) const;
		int indexOf(float _normalised) const;
		float normalised() const { return parameter ? parameter->getValue() : 0.0f; }
		juce::String valueText(float _normalised) const;
		// Where it takes the mouse and what it paints. Cell and Plain: x, y the name's top left. Field: y the baseline.
		// Title: x the right edge, y the block's top. The others: their box
		juce::Rectangle<float> area() const
		{
			switch(look)
			{
			case Look::Cell:
			case Look::Plain: return {x - 1, y - 0.5f, w, h - 0.5f};
			case Look::Field: return {x - 1, y - 4.5f, w, 6.5f};
			case Look::Title: return {x - w, y, w, 8};
			default: return {x, y, w, h};
			}
		}
	};

	// A Words cell's words: its labels, else its parameter's own text for each value; the space between two
	constexpr float WordGap = 3;
	juce::StringArray wordsOf(const Cell& _cell);

	// Where the mouse acts, in mm. The last one added is on top. A click is a press and release without a drag
	struct Hit
	{
		juce::Rectangle<float> r;
		int cell = -1;								// a Cell's gestures
		std::function<void()> press;				// at once on the press
		std::function<void()> click;				// on a release without a drag
		std::function<void()> doubleClick;
		float stepMm = 0;							// a horizontal drag in steps of this many mm
		std::function<void(int)> steps;
		std::function<void(float, float)> drag;		// a free drag, its last move in mm
		std::function<void()> end;					// after a drag
		std::function<void()> hover;				// on each move of the pointer over it, no button held
		std::function<void(int)> wheel;				// a notch of the wheel over it, 1 up, -1 down
		juce::MouseCursor::StandardCursorType cursor = juce::MouseCursor::PointingHandCursor;
		bool keepsLocks = false;					// a press here leaves the lock edit as it is
		bool right = false;							// the right button presses it too (Press::mods says which)
		bool unit = false;							// in the unit's frame (the hardware), else in the pages'
	};

	// An area whose look follows a state each frame reads: when the state changes, the area alone is repainted
	struct Region
	{
		juce::Rectangle<float> r;
		std::function<uint64_t()> state;
		uint64_t last = 0;
		bool unit = false;	// as Hit::unit
	};

	inline uint64_t mix(uint64_t _h, const uint64_t _v)
	{
		return (_h ^ (_v + 0x9e3779b97f4a7c15ull + (_h << 6) + (_h >> 2))) * 0x100000001b3ull;
	}
	inline uint64_t mixFloat(const uint64_t _h, const float _v)
	{
		uint32_t u;
		static_assert(sizeof(u) == sizeof(_v));
		std::memcpy(&u, &_v, sizeof(u));
		return mix(_h, u);
	}
}
