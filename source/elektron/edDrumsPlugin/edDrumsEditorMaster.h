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
		// line shown, which falls 20 dB a second from the peak once a second has passed
		struct Hold { float level = 0; uint32_t at = 0; float shown = 0; };
		std::array<Hold, 21> m_hold{};
	};
}
