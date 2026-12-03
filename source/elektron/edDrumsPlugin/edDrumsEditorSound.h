#pragma once

#include <vector>

#include "edDrumsEditorPageHost.h"

// The Sound page (ticket 02 of .scratch/lockstep-redesign, mockup concepts/v17-sound.html): a Track's nine sections
// as rows, six a page, or one section's detail, the nine as a chain over its values eight a page
namespace elektron::drums
{
	class SoundPage final : public ScreenPage
	{
	public:
		// -1 the sections' rows, else a section's detail (0 voice, 1 layer, 2 filter, 3 amp, 4 EQ, 5 drive, 6 LFO 1,
		// 7 LFO 2, 8 sends)
		static constexpr int Sections = 9;
		using SoundItem = ui::SoundItem;

		explicit SoundPage(PageHost& _host) : m_host(_host) {}

		// Section _section's detail at its page _page (the voice's first pages Machine 1-24's, eight a page), or the
		// rows' page _page. The state alone, the host lays out
		void show(int _section, int _page);
		void showRows(int _page);
		int section() const { return m_section; }
		// The page of the detail shown (machinePage: the voice's Machine page, 0-2)
		int machinePage() const { return m_page; }
		// A section's pages of eight, the voice's Machine pages
		int pages(int _section) const;
		int machinePages() const;

		// What of its state the layout depends on (the editor's layoutKey); its cells and areas, its drawing
		juce::String key() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// The voice detail's page dot _page; a section's name in a detail's chain, a click on which opens its detail
		juce::Rectangle<int> machinePageArea(int _page) const;
		juce::Rectangle<int> soundChainArea(int _section) const;
		// The Sampler's GRAIN word _i (0 12-BIT, 1 VINTAGE, 2 CLEAN) at the voice detail's foot
		juce::Rectangle<int> grainArea(int _i) const;
		// The shown LFO detail's shape _shape (0 TRI to 6 RND) at its foot, a click on which sets its WAVE
		juce::Rectangle<int> shapeArea(int _lfo, int _shape) const;
		// LFO _lfo's ASSIGN: armed, the next click on a cell that LFO can aim at sets its TARGET (Editor::assigning)
		juce::Rectangle<int> assignArea(int _lfo) const;
		// Sound's COLOR: a click opens the colours
		juce::Rectangle<int> colourArea() const;
		// Where a sample or a Rytm sound dropped goes to the layer: the layer's row, or its detail's drawing
		juce::Rectangle<int> layerBlockArea() const;
		// Where a sample dropped goes to the Track's Sampler: the voice's row, or its detail's drawing
		juce::Rectangle<float> voiceDropBox() const;
		juce::Rectangle<int> voiceArea() const;		// VOICE's picture, the Hit drawn (ticket 37)
		juce::Rectangle<int> sliceGridArea() const;	// its GRID in MODE SLICE (ticket 12 of the v2 map)

	private:
		// A section's values in their order, each its parameter, its name, its drawing, whether shown and greyed;
		// what the two views lay out
		std::vector<SoundItem> soundItems(int _section) const;
		// A section's drawing in _r: the Hit or a sample, a curve, bars; filled under it in a row
		void drawSoundSection(ui::Painter& _p, int _section, juce::Rectangle<float> _r, bool _row);
		// SLICE's editor in VOICE's picture (ticket 12 of the v2 map): the Track shown on the Sampler's CLEAN grain in
		// MODE SLICE with a sample; the mark within a mm of _x, -1 for none; the frame of the sample at _x, inside it
		bool slicing() const;
		int sliceMarkAt(float _x) const;
		uint32_t sliceFrameAt(float _x) const;
		void setEvenSlices(int _slices);

		Processor& processor() const { return m_host.drumsProcessor(); }
		int track() const { return m_host.track(); }
		juce::RangedAudioParameter* trackParameter(const juce::String& _suffix) const
		{
			return m_host.trackParameter(_suffix, -1);
		}

		PageHost& m_host;
		int m_section = -1;		// section()
		int m_rows = 0;			// the rows' page
		int m_page = 0;			// machinePage()
		int m_sliceMark = -1;	// the slice mark the press in VOICE's picture holds, -1 for none
	};
}
