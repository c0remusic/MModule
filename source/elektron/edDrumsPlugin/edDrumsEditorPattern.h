#pragma once

#include <array>

#include "edDrumsEditorPageHost.h"
#include "edDrumsSequencer.h"

// The Pattern page (ticket 04 of .scratch/lockstep-v25, mockup v25-four-pages.html's renderPattern() and
// patternRows()): the 16 Tracks a row each, its colour, number and name, the steps of the page shown, its length and
// scale, each Track playing at its own place; the head's swing, steps' pages, common length and DOUBLE ALL; under the
// rows STEP, the values of the steps chosen
namespace elektron::drums
{
	class PatternPage final : public ScreenPage
	{
	public:
		// STEP's values, in their order: velocity, note, length, micro, ratchets, rate, ratchet velocity, condition,
		// accent, slide
		static constexpr int StepValues = 10;

		explicit PatternPage(PageHost& _host) : m_host(_host) {}

		juce::String key() const override { return {}; }
		void build() override;
		void draw(ui::Painter& _p) override;

		// Areas, for tests. Track _track's row: its number (the Track page), its name (selects it), step _i of the
		// page shown, its length, DOUBLE, its scale; the head's swing, common length, DOUBLE ALL; STEP's value _v
		juce::Rectangle<int> numberArea(int _track) const;
		juce::Rectangle<int> nameArea(int _track) const;
		juce::Rectangle<int> stepArea(int _track, int _i) const;
		juce::Rectangle<int> lengthArea(int _track) const;
		juce::Rectangle<int> doubleArea(int _track) const;
		juce::Rectangle<int> scaleArea(int _track) const;
		juce::Rectangle<int> swingArea() const;
		juce::Rectangle<int> patternLengthArea() const;
		juce::Rectangle<int> doubleAllArea() const;
		juce::Rectangle<int> stepValueArea(int _v) const;

	private:
		// A press on the rows: the right button's (choosing), what it sets the steps to, where it last set one
		struct Paint
		{
			bool choose = false, to = false;
			int track = -1, step = -1;
		};
		void buildHead();
		void buildRows();
		void buildStep();
		void drawHead(ui::Painter& _p);
		void drawRows(ui::Painter& _p);
		void drawStep(ui::Painter& _p);
		// The step under _mm on the rows (Track, step of the page shown), -1 off them
		std::pair<int, int> cellAt(juce::Point<float> _mm) const;
		void paint(int _track, int _step);
		// STEP's value _v of _step, as a number, and set to _value on every step chosen; its text
		int stepValue(int _v, const Step& _step) const;
		void setStepValue(int _v, int _value);
		juce::String stepText(int _v, int _value) const;
		// A number of the head or a row moved by a drag (8 px a unit) or the wheel
		void dragNumber(ui::Hit& _hit, std::function<int()> _get, std::function<void(int)> _set, int _low, int _high);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		Paint m_paint;
		int m_dragFrom = 0;		// a number's value at the press of its drag
	};
}
