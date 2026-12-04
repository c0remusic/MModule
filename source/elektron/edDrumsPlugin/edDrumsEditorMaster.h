#pragma once

#include <array>

#include "edDrumsEditorPageHost.h"

// The Master page (the v17 grammar): the mix's strips, the 16 Tracks, the 4 returns and Main, beside the master
// section; or the compressor and drive's detail
namespace elektron::drums
{
	class MasterPage final : public ScreenPage
	{
	public:
		explicit MasterPage(PageHost& _host) : m_host(_host) {}

		// The strips, or the detail; the state alone, the host lays out
		void show(const bool _detail) { m_detail = _detail; }
		bool detail() const { return m_detail; }

		// What of its state the layout depends on (the editor's layoutKey), its cells and gestures, its drawing
		juce::String key() const override { return m_detail ? "1" : "0"; }
		void build() override;
		void draw(ui::Painter& _p) override;

	private:
		// Strip _strip's peak: a Track's, a return's or Main's
		float meterPeak(int _strip) const;
		// A click: the state, then the host lays out
		void choose(bool _detail);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		bool m_detail = false;
		float m_threshold = 0;		// the threshold's value as its curve is dragged, normalised
		// The meters, the 16 Tracks, the 4 returns and Main: each its peak caught, as a height, since when, and the
		// line shown, which falls 20 dB a second from the peak once a second has passed; the peak last read, as a
		// height, which the bar draws, and a return's, which its value in dB draws
		struct Hold { float level = 0; uint32_t at = 0; float shown = 0, peak = 0, returned = 0; };
		std::array<Hold, 21> m_hold{};
		// The meters, the returns' values and the gain reduction are read 60 times a second, not at every frame, and
		// drawn as last read: each frame that repaints them repaints the window's whole height between them (ticket
		// 40)
		double m_meterNext = 0;
		bool m_meterDue = false;
		float m_reduction = 0;
	};
}
