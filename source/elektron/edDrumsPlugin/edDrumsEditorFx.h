#pragma once

#include <vector>

#include "edDrumsEditorPageHost.h"

// The FX page (ticket 05 of .scratch/lockstep-redesign, mockup concepts/v17-fx.html): the four send effects as rows,
// or one's detail (0 delay, 1 reverb, 2 chorus, 3 phaser) at its page of eight
namespace elektron::drums
{
	class FxPage final : public ScreenPage
	{
	public:
		explicit FxPage(PageHost& _host) : m_host(_host) {}

		// -1 the rows, else an effect's detail at its page; the state alone, the host lays out
		void show(int _effect, int _page = 0);
		int shown() const { return m_detail ? m_effect : -1; }
		int pageCount(int _effect) const;

		// What of its state the layout depends on (the editor's layoutKey), its cells and areas, its drawing
		juce::String key() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// An effect's row, its thumbnail in a detail's head, a detail's page dot, "all effects", the detail's type word
		// _i (a click on which chooses that type); empty where not shown
		juce::Rectangle<int> rowArea(int _effect) const;
		juce::Rectangle<int> thumbArea(int _effect) const;
		juce::Rectangle<int> pageArea(int _page) const;
		juce::Rectangle<int> backArea() const;
		juce::Rectangle<int> typeArea(int _i) const;

	private:
		// A send effect's values in their order, its type's shown, the others hidden; the one its row shows large
		std::vector<ui::SoundItem> valuesOf(int _effect) const;
		static size_t bigOf(int _effect, const std::vector<ui::SoundItem>& _items);
		// A send effect's drawing in _r: 0 in a row, filled under it; 1 a detail's thumbnail; 2 a detail's own
		void drawEffect(ui::Painter& _p, int _effect, juce::Rectangle<float> _r, int _style);
		// A click: the state, then the host lays out
		void choose(int _effect, int _page = 0);

		PageHost& m_host;
		int m_effect = 0, m_page = 0;	// the effect shown, or last shown, and its detail's page
		bool m_detail = false;
	};
}
