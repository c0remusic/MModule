#pragma once

#include <vector>

#include "edDrumsEditorPageHost.h"

// The Kits page (ticket 06 of .scratch/lockstep-redesign, mockup concepts/v17-kits.html): the Bank's Slots sixteen a
// page as rows, or one Slot's detail with its words, what can be done with it
namespace elektron::drums
{
	class KitsPage final : public ScreenPage
	{
	public:
		// The detail's words
		enum KitAction { KitLoad, KitSave, KitRename, KitDelete, KitImport, KitExport, KitPatternLoad, KitPatternKeep,
			KitPatternImport, KitPatternExport, KitSoundSave, KitSoundLoad };

		explicit KitsPage(PageHost& _host) : m_host(_host) {}

		// -1 the rows at the Slot's page, else Slot _slot's detail; the rows' page _page; the rows, as another page
		// leaves it. The state alone, the host lays out
		void show(int _slot);
		void showPage(int _page);
		void close();
		int shown() const { return m_detail ? m_sel : -1; }
		int selected() const { return m_sel; }

		// What of its state the layout depends on (the editor's layoutKey), its cells and areas, its drawing
		juce::String key() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// A Slot's row on the page shown, a word of the detail, "all Kits", a page dot; empty where not shown
		juce::Rectangle<int> slotArea(int _slot) const;
		juce::Rectangle<int> actionArea(int _action) const;
		juce::Rectangle<int> backArea() const;
		juce::Rectangle<int> pageArea(int _page) const;

	private:
		// The detail's words, each its action, its label, its box and its baseline
		struct Word
		{
			int action;
			juce::String label;
			juce::Rectangle<float> box;
			float baseline;
		};
		std::vector<Word> words() const;
		// RENAME: in place, over the Kit's name
		void rename(int _slot);
		// A click: the state, then the host lays out
		void open(int _slot);
		void turnTo(int _page);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		int m_sel = 0;		// the Slot shown, or last shown
		int m_page = 0;		// the rows' page
		bool m_detail = false;
		int m_armed = -1;	// the word of the Slot shown that asks again
	};
}
