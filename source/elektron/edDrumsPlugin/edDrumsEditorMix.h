#pragma once

#include <array>

#include "edDrumsEditorPageHost.h"

// The Mix page (ticket 06 of .scratch/lockstep-v25, mockup v25-four-pages.html's renderMix(), mixRows() and
// mixFocus()): the 16 Tracks on the Pattern page's rows, each its meter across with its level's tick, its pan, its four
// sends, its out, M and S; under them a tile per send effect and the master. A tile's name gives the rows' place to all
// its values, and a send effect's to each Track's send to it
namespace elektron::drums
{
	class MixPage final : public ScreenPage
	{
	public:
		// The focus: none, a send effect (0 delay, 1 reverb, 2 chorus, 3 phaser) or the master
		static constexpr int NoFocus = -1, MasterFocus = 4;

		explicit MixPage(PageHost& _host) : m_host(_host) {}

		void show(int _focus) { m_focus = _focus; }
		int focus() const { return m_focus; }

		juce::String key() const override { return juce::String(m_focus); }
		juce::String contentKey() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// Areas, for tests: a Track's number, meter, M and S (0, 1); a tile's name (0-3 the send effects, 4 the
		// master); the focus's source word _i; what the head clears (0 the mutes, 1 the solos)
		juce::Rectangle<int> numberArea(int _track) const;
		juce::Rectangle<int> meterArea(int _track) const;
		juce::Rectangle<int> muteSoloArea(int _track, int _which) const;
		juce::Rectangle<int> titleArea(int _tile) const;
		juce::Rectangle<int> sourceArea(int _i) const;
		juce::Rectangle<int> clearArea(int _which) const;

	private:
		// What the head clears: the mutes (0), the solos (1), where any; its word
		juce::Rectangle<float> clearBox(int _which) const;
		juce::String clearText(int _which) const;
		void buildHead();
		void buildRows();
		void buildTiles();
		void buildFocus();
		void buildMeters();
		void drawHead(ui::Painter& _p);
		void drawRows(ui::Painter& _p);
		void drawTiles(ui::Painter& _p);
		void drawFocus(ui::Painter& _p);
		// Whether _track sounds: not muted, and soloed where any Track is
		bool quiet(int _track) const;
		// The mutes and the solos, a bit per Track each
		uint32_t mutes() const;
		uint32_t solos() const;
		// The Tracks whose out is not Main, a bit each (their out word in ink)
		uint32_t routed() const;
		// A tile's two values: a send effect's level and what moves it most, the master's threshold, ratio, drive and
		// volume; shown as text where the focus has the same values
		std::vector<ui::SoundItem> tileValues(int _tile) const;
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		int m_focus = NoFocus;
		// The meters, read 60 times a second (as the old Master page read them): each strip's fill (16 Tracks, 4 returns), the gain
		// reduction held at its deepest a second
		std::array<float, 20> m_meter{};
		float m_held = 0;
		uint32_t m_heldAt = 0;
		double m_meterNext = 0;
		bool m_meterDue = false;
	};
}
