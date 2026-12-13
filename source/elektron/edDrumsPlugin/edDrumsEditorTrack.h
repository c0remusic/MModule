#pragma once

#include <array>
#include <map>
#include <memory>
#include <vector>

#include "edDrumsEditorPageHost.h"

// The Track page (tickets 02 and 03 of .scratch/lockstep-v25, mockup v25-four-pages.html's render() and trackPad()):
// the Track selected's head (its number in its colour, its machine with its arrows, its colour, its steps' pages, its
// length and DOUBLE), its sections as tiles in the order of its sound, a section's focus in their place, or the
// machine list there; under them its steps, then the 16 Tracks' pads
namespace elektron::drums
{
	class TrackPage final : public ScreenPage
	{
	public:
		// A section: 0 voice, 1 layer, 2 filter, 3 amp, 4 EQ, 5 drive (its two tiles, one focus), 6 LFO 1, 7 LFO 2,
		// 8 sends
		static constexpr int Sections = 9;
		using SoundItem = ui::SoundItem;

		explicit TrackPage(PageHost& _host) : m_host(_host) {}

		// Section _section's focus at its page _page (the voice's first pages Machine 1-24's, eight a page), -1 the
		// tiles; the machine list in their place, or not. The state alone, the host lays out
		void show(int _section, int _page);
		void showMachines(bool _open);
		bool machinesShown() const { return m_machines; }
		int section() const { return m_section; }
		// The page of the focus shown (machinePage: the voice's Machine page, 0-2)
		int machinePage() const { return m_page; }
		// A section's focus pages of eight, the voice's Machine pages
		int pages(int _section) const;
		int machinePages() const;

		// What of its state the layout depends on (the editor's layoutKey); its cells and areas, its drawing
		juce::String key() const override;
		juce::String contentKey() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// Areas, for tests. A tile's title (_drive 1 DRIVE 2's), a click on which gives its section the tiles' place,
		// or in the focus the way back
		juce::Rectangle<int> titleArea(int _section, int _drive = 0) const;
		// The head: the machine's arrows (-1, 1), its name (the machine list), its colour; a machine in the list
		juce::Rectangle<int> machineArrowArea(int _direction) const;
		juce::Rectangle<int> machineNameArea() const;
		juce::Rectangle<int> machineEntryArea(int _choice) const;
		juce::Rectangle<int> colourArea() const;
		// Track _track's pad under the tiles; the box a tile's value takes (_slot from 0, in its tile's order)
		juce::Rectangle<int> padArea(int _track) const;
		// The steps: step _i of the page shown (0-15), a press setting or clearing its trig and a drag painting the
		// same, the right button choosing it for Locks; the head's page of steps _page (0-3), DOUBLE
		juce::Rectangle<int> stepArea(int _i) const;
		juce::Rectangle<int> stepPageArea(int _page) const;
		// LOCK SAMPLE at the foot of the focus shown (the Sampler's voice, the layer), empty where it is not there
		juce::Rectangle<int> lockSampleArea() const;
		juce::Rectangle<int> doubleArea() const;
		// The section a Track's parameter (by its index) is a value of on this page, -1 for no Track's: what a step
		// that locks it marks, here and on the Pattern page
		int lockSection(int _parameter) const;
		juce::Rectangle<int> valueSlotArea(int _section, int _slot, int _drive = 0) const;
		// The focus' page dot _page; the Sampler's GRAIN word _i (0 12-BIT, 1 VINTAGE, 2 CLEAN) in its foot
		juce::Rectangle<int> machinePageArea(int _page) const;
		juce::Rectangle<int> grainArea(int _i) const;
		// LFO _lfo's ASSIGN, on its tile or in its focus: armed, the next click on a value that LFO can aim at sets its
		// TARGET (Editor::assigning)
		juce::Rectangle<int> assignArea(int _lfo) const;
		// Where a sample or a Rytm sound dropped goes to the layer: its tile, or its focus' drawing
		juce::Rectangle<int> layerBlockArea() const;
		// Where a sample dropped goes to the Track's Sampler: the voice's tile, or its focus' drawing
		juce::Rectangle<float> voiceDropBox() const;
		juce::Rectangle<int> voiceArea() const;		// the voice focus' picture, the Hit drawn (ticket 37)
		juce::Rectangle<int> sliceGridArea() const;	// its GRID in MODE SLICE (ticket 12 of the v2 map)

	private:
		// A section's values in their order, each its parameter, its name, its drawing, whether shown and greyed;
		// what the tiles and the focus lay out
		std::vector<SoundItem> soundItems(int _section) const;
		// A tile's own: its kind (the type it plays, -1 none), its choices (the lists), its values (in their slots, a
		// hidden one keeping its own); _drive the drive section's tile, -1 another
		struct TileItems
		{
			int kind = -1;
			std::vector<SoundItem> items;
			std::vector<int> choices, values;
		};
		TileItems tileItems(int _section, int _drive) const;
		// Whether a tile is off: its stage not playing (the layer, a drive, an LFO aimed nowhere)
		bool tileOff(int _section, int _drive) const;
		void buildHead();
		void buildTiles();
		void buildFocus();
		void buildMachines();
		void buildPads();
		void buildSteps();
		void drawSteps(ui::Painter& _p);
		// Step _step of the Track shown set as the press under way paints it: its trig, or chosen for Locks
		void paintStep(int _step);
		// The sections whose values step _step of the Track shown locks, a bit each (1 << section)
		uint32_t lockedSections(int _step) const;
		int trackLength() const;
		// The Sampler's grain set to _grain (vintage::Grain, 0 12-BIT to 2 CLEAN), with what a grain needs
		void setGrain(int _grain);
		// The machines in the list's order, family by family
		std::vector<int> machineOrder() const;
		// What Track _track holds, which its pad and the head write after its machine: on the Sampler its sample (or
		// what is missing of it), else its machine's family; empty for none
		juce::String holds(int _track) const;
		// A section's drawing in _r: the Hit or a sample, a curve, bars
		void drawSoundSection(ui::Painter& _p, int _section, juce::Rectangle<float> _r);
		// SLICE's editor in VOICE's picture (ticket 12 of the v2 map): the Track shown on the Sampler's CLEAN grain in
		// MODE SLICE with a sample; the mark within a mm of _x, -1 for none; the frame of the sample at _x, inside it
		bool slicing() const;
		int sliceMarkAt(float _x) const;
		uint32_t sliceFrameAt(float _x) const;
		void setEvenSlices(int _slices);

		Processor& processor() const { return m_host.drumsProcessor(); }
		int track() const { return m_host.track(); }
		// The steps chosen on the Track shown, whose sample LOCK SAMPLE chooses in the Library; the words at the foot
		// of the Sampler's voice and of the layer, LOCK SAMPLE after them while there are any
		std::vector<int> chosenHere() const;
		juce::StringArray voiceFoot() const;
		juce::StringArray layerFoot() const;
		juce::RangedAudioParameter* trackParameter(const juce::String& _suffix) const
		{
			return m_host.trackParameter(_suffix, -1);
		}

		PageHost& m_host;
		int m_section = -1;		// section()
		int m_page = 0;			// machinePage()
		bool m_machines = false;	// machinesShown()
		int m_sliceMark = -1;	// the slice mark the press in VOICE's picture holds, -1 for none
		// A press on the steps: the right button's (choosing for Locks), what it sets the steps to, the last it set
		struct StepPaint
		{
			bool lock = false, to = false;
			int last = -1;
		};
		StepPaint m_paint;
		mutable std::vector<int8_t> m_sections;	// lockSection's, by parameter index
		// What build lays out that draw writes as it is: words, rules
		struct Text
		{
			juce::String text;
			float x, baseline, px;
			juce::Colour colour;
			int weight;
		};
		struct Rule
		{
			juce::Rectangle<float> r;
			juce::Colour colour;
		};
		std::vector<Text> m_texts;
		std::vector<Rule> m_rules;
		// The areas build laid out: the machine list's entries (a choice, its box); each tile's title and "+n more"
		// (empty where it has none); the LFOs' ASSIGN; the kinds no parameter writes; the focus' title; the head's
		std::vector<std::pair<int, juce::Rectangle<float>>> m_entries;
		std::array<juce::Rectangle<float>, 10> m_titles;
		std::array<juce::Rectangle<float>, 2> m_assign;
		std::array<juce::Rectangle<float>, 4> m_stepPages;
		std::unique_ptr<Pattern> m_pageClip;	// the pattern a page of steps was copied from, its Track and page
		int m_pageClipTrack = 0, m_pageClipPage = 0;
		juce::Rectangle<float> m_double;
		juce::Rectangle<float> m_grainBox, m_layerBox, m_focusTitle, m_machineName, m_colour;
	};
}
