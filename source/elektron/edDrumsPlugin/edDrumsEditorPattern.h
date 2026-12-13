#pragma once

#include <array>
#include <memory>

#include "edDrumsEditorPageHost.h"
#include "edDrumsSequencer.h"

// The Pattern page (ticket 04 of .scratch/lockstep-v25, mockup v25-four-pages.html's renderPattern() and
// patternRows()): the 16 Tracks a row each, its colour, number and name, the steps of the page shown, its length and
// scale, each Track playing at its own place; the head's swing, steps' pages, common length and DOUBLE ALL; under the
// rows STEP, the values of the steps chosen. Ticket 05: the patterns' list in the rows' place (patternList()), what
// can be done to a pattern (COPY, PASTE, DUPLICATE, play next, add to chain), the chain under STEP
namespace elektron::drums
{
	class PatternPage final : public ScreenPage
	{
	public:
		// STEP's values, in their order: velocity, note, length, micro, ratchets, rate, ratchet velocity, condition,
		// accent, slide
		static constexpr int StepValues = 10;

		explicit PatternPage(PageHost& _host) : m_host(_host) {}

		// The list in the rows' place: shut, open (a click asks for a pattern), open from the chain's + (a click adds
		// one to the chain)
		enum class List { Shut, Open, Chain };

		// The list shown and the chain's length place the hits
		juce::String key() const override;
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
		// The head's pattern (a click opens the list), its arrows (-1, 1), COPY, PASTE and DUPLICATE (0-2); the list's
		// pattern _index; the chain's ON, entry _i's box, repeats, FILL and remove, its +
		juce::Rectangle<int> patternArea() const;
		juce::Rectangle<int> arrowArea(int _step) const;
		juce::Rectangle<int> actionArea(int _action) const;
		juce::Rectangle<int> listArea(int _index) const;
		juce::Rectangle<int> chainSwitchArea() const;
		juce::Rectangle<int> chainEntryArea(int _i) const;
		juce::Rectangle<int> chainRepeatsArea(int _i) const;
		juce::Rectangle<int> chainFillArea(int _i) const;
		juce::Rectangle<int> chainRemoveArea(int _i) const;
		juce::Rectangle<int> chainPlusArea() const;
		List list() const { return m_list; }
		void shutList() { m_list = List::Shut; }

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
		void buildPattern();
		void buildList();
		void buildChain();
		void drawHead(ui::Painter& _p);
		void drawPattern(ui::Painter& _p);
		void drawList(ui::Painter& _p);
		void drawChain(ui::Painter& _p);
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
		// The pattern asked for that has not started, -1 for none (the audio thread's); the one that plays next, -1 for
		// none: the one asked for, else the chain's next entry's
		int asked() const;
		int nextPattern() const;
		// The chain's entry that plays next, -1 for none (a pattern asked for comes first)
		int nextSlot() const;
		void ask(int _index);
		// What a pattern can have done to it: copied, the copy pasted over it, duplicated into the next empty slot
		// (then asked for), added to the chain
		void copyPattern(int _index);
		void pastePattern(int _index);
		void duplicatePattern(int _index);
		void setChain(const std::vector<ChainEntry>& _chain);
		void addToChain(int _index);
		// The right click on a Track's number: copy, paste, clear and shift that Track
		void trackMenu(int _track, juce::Rectangle<float> _r);
		// The chain's entry _i changed by _change
		void changeEntry(int _i, const std::function<void(ChainEntry&)>& _change);

		PageHost& m_host;
		Paint m_paint;
		int m_dragFrom = 0;		// a number's value at the press of its drag
		List m_list = List::Shut;
		std::unique_ptr<Pattern> m_clip;	// the pattern copied, and the one it was copied from
		int m_clipFrom = -1;
		std::unique_ptr<Pattern> m_trackClip;	// the pattern a Track was copied from, and that Track
		int m_trackClipFrom = -1;
		int m_confirm = -1;		// the pattern a first click on PASTE asked about, -1 for none
	};
}
