#pragma once

#include <array>
#include <memory>
#include <vector>

#include "edDrumsEditorPageHost.h"
#include "edDrumsLocks.h"

// The Seq page (ticket 03 of .scratch/lockstep-redesign, mockup concepts/v17-seq.html): a Track's Detail (its trig
// row, its lock lanes, the step's values, + LOCK's menu), the tracks (every Track a row of steps) and the patterns
// (the 128, the chain)
namespace elektron::drums
{
	class SeqPage final : public ScreenPage
	{
	public:
		// Detail: + LOCK, LANES (the lanes' page, past five), LIVE and the trig row's modes, PAT LENGTH
		enum class SeqButton { AddLock, Lanes, Live, Vel, Accent, Slide, PatLength, Copy, Paste };
		// Patterns: "+", EMPTY, PLAY, MIDI EXPORT, REQUEST
		enum class PatternButton { Add, Empty, Play, MidiExport, Request };
		using LaneStep = Locks::LaneStep;

		explicit SeqPage(PageHost& _host) : m_host(_host) {}

		// The view shown: 0 a Track's Detail, 1 the tracks, 2 the patterns; Detail on step _step, as a sample Lock
		// picked in Browse shows it. The state alone, the host lays out
		void showTab(int _tab) { m_seqTab = juce::jlimit(0, 2, _tab); }
		void showStep(int _step);
		int tab() const { return m_seqTab; }
		// + LOCK's menu shut, as another page shuts it; another Track shown: no line armed, the lanes' first page
		void shutMenu()
		{
			m_lockMenu = false;
			m_menuEntries.clear();
		}
		void trackChanged();
		// The line whose X asked AGAIN, given once to the press that follows (Press::armed)
		int takeArmed();
		// The tracks' page following the Track shown's row as it plays
		void followRow(int _row) { m_overviewPage = _row / 32; }
		// Detail's lines as the pattern has them now (a layout, an edit of the pattern)
		void refreshLines() { m_lines = lockLineList(); }

		// What of its state the layout depends on (the editor's layoutKey); what of the pattern it shows, while it
		// shows; its cells and areas, its drawing
		juce::String key() const override;
		juce::String contentKey() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// Detail: a button, the trig row of the 16 steps shown, a lane's row shown and its X, the + LOCK menu's entry
		// of a parameter (by its index; empty when the menu is shut or the parameter has a lane already); whether the
		// menu is open, the lanes, their page
		juce::Rectangle<int> seqButtonArea(SeqButton _button) const;
		juce::Rectangle<int> trigRowArea() const;
		juce::Rectangle<int> stepFieldArea(int _field) const;	// Detail: the chosen step's field (note, length...)
		juce::Rectangle<int> laneArea(int _row) const;
		juce::Rectangle<int> laneDeleteArea(int _row) const;
		juce::Rectangle<int> lockMenuArea(int _parameter) const;
		bool lockMenuOpen() const { return m_lockMenu; }
		int lockLanes() const { return static_cast<int>(lockLineList().size()); }
		int lockScroll() const { return m_lockScroll; }
		// The tracks: Track _track's number (a click opens the colours), its step _step on the page shown
		juce::Rectangle<int> overviewNumberArea(int _track) const;
		juce::Rectangle<int> overviewStepArea(int _track, int _step) const;
		// The patterns: a pattern's cell, a chain entry's box (on the chain's page shown), a button; the pattern
		// chosen, which "+", REQUEST and the header's COPY, PASTE, CLEAR take
		juce::Rectangle<int> patternCellArea(int _index) const;
		juce::Rectangle<int> chainEntryArea(int _entry) const;
		juce::Rectangle<int> patternButtonArea(PatternButton _button) const;
		int patternChosen() const { return m_patternSel; }
		// What a lane draws: the parameter _line (its index) on each step of the Track shown, normalised, at the
		// step's start and end (they differ where a slide glides), and whether the step holds its own Lock; a step
		// whose condition may not play it holds none, and may: its Lock's value would. _locks, where given, gets the
		// steps of the 64 that hold a Lock of it. A sample's lane (isSampleLock): whether each step locks a sample, its
		// value 0
		std::vector<LaneStep> laneSteps(int _line, int* _locks = nullptr) const;

	private:
		// A gesture on Detail's trig row or a lock line: a click toggles, the first 2 mm fix the direction,
		// horizontal paints, vertical sets the velocity or the Lock's value. _line -1: the trigs, else a parameter's
		// index
		struct GridGesture
		{
			int line = -1;
			int step = -1, last = -1;
			bool was = false, to = false;
			char direction = 0;
			float start = 0;
			juce::Point<float> travel;
		};
		// The + LOCK menu: each parameter of the Track that takes a Lock (Machine 1-24 its machine uses), in its
		// block's column, its box, its block's hue and name, whether it has a lane already
		struct MenuEntry
		{
			int parameter;
			juce::Rectangle<float> r;
			const ui::Hue* hue;
			juce::String section, name;
			bool taken;
		};
		// Detail's lines: the parameters the Track shown locks, then the added
		std::vector<int> lockLineList() const;
		std::vector<MenuEntry> lockMenuEntries() const;
		// Seq's header: the tabs, or the way back on a Track's detail; the pattern's values; the actions
		void buildSeqTop(bool _detail);
		void buildOverview();
		void buildPatterns();
		void drawSeqTop(ui::Painter& _p, bool _detail);
		void drawOverview(ui::Painter& _p);
		void drawPatterns(ui::Painter& _p);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		int m_seqStep = 0;					// Detail's step
		int m_seqMode = 0;					// VEL, ACCENT, SLIDE
		std::array<std::vector<int>, 16> m_lockLines;	// Detail's lines added without a Lock yet, parameter indices
		int m_lockScroll = 0;				// the first lane shown, a multiple of five
		bool m_lockMenu = false;			// + LOCK's menu open
		std::unique_ptr<Pattern> m_trackClipboard;
		// Detail's COPY: the pattern with the page of 16 steps it took, of its Track
		std::unique_ptr<Pattern> m_pageClipboard;
		int m_pageTrack = 0, m_pageCopied = 0;
		// Overview and Patterns: the tab, Overview's page of 32 steps, the pattern chosen, the chain's page; the
		// clipboards of a pattern and of a step with its Locks; what a Patterns drag carries (a pattern, or a chain
		// entry as -1 - its index)
		int m_seqTab = 1;
		int m_overviewPage = 0;
		int m_patternSel = 0;
		int m_chainPage = 0;
		std::unique_ptr<Pattern> m_patternClipboard;
		bool m_stepCopied = false;
		Step m_stepClipboard;
		std::vector<Lock> m_stepLocksClipboard;
		int m_patternDrag = -1000;
		// Overview: what the first click of a double-click took off, which the second puts back
		int m_undoTrack = -1, m_undoStep = -1;
		Step m_undo;
		std::vector<Lock> m_undoLocks;
		// Detail, as the layout built it: its lines (lockLineList), refreshed by an edit of the pattern too; + LOCK's
		// entries while its menu is open
		std::vector<int> m_lines;
		std::vector<MenuEntry> m_menuEntries;
		GridGesture m_grid;
		int m_armedLine = -1;				// Detail's line whose X asks AGAIN
	};
}
