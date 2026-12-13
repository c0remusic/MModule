#include "edDrumsEditor.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsParameters.h"
#include "edDrumsRytmSound.h"

// The frame: the top bar, the Tracks under the screen and the column beside it, the mouse, the frames, a dropped file.
// The screen's pages are in edDrumsEditorScreen.cpp. The bar's positions are the v25 mockup's (ticket 01 of
// .scratch/lockstep-v25), the Tracks' those of t_assets/t.js and HANDOFF.md, drawn flat
namespace elektron::drums
{
	using namespace ui;

	namespace
	{
		// A toast's line: the pages' foot words' baseline (692 - 18 px of the screen); its box, black under its words
		constexpr float ToastBase = ScreenY + (692.0f - 18) / 3;
		juce::Rectangle<float> toastBox(const juce::String& _text)
		{
			const float w = Painter::textWidth(_text, Px{14}) + 6, cap = Painter::capOf(Px{14});
			return {ScreenX + ScreenW / 2 - w / 2, ToastBase - cap - 2, w, cap + 4};
		}

		// Track _k's column under the screen, its step key and its name's pane, in the unit's mm
		float trackX(const int _k) { return TrackX + TrackPitch * static_cast<float>(_k); }
		juce::Rectangle<float> stepKeyBox(const int _k)
		{
			return {trackX(_k) + 2.1f, StepTop + 18 - 26.3f / 2, TrackPitch - 4.2f, 26.3f};
		}
		juce::Rectangle<float> namePaneBox(const int _k)
		{
			return {trackX(_k) + 2.1f, TrackTop + 2.1f, TrackPitch - 4.2f, 6.8f};
		}

		// The v25 bar (its render(): the four pages and the menu, the pattern, the tempo, Main), in the unit's mm
		const char* const BarWords[]{"track", "pattern", "mix", "library", "menu"};
		constexpr float BarBase = v25(31), BarValueBase = v25(30), WordPx = 18, ValuePx = 13;
		constexpr float PatternX = v25(1072), TempoX = v25(1204), MainX = v25(1336);
		constexpr float TempoValueX = TempoX + v25(44), HostX = TempoX + v25(80), MainValueX = MainX + v25(166);
		const juce::Rectangle<float> MainMeter{MainX + v25(36), v25(23), v25(120), v25(4)};
		// Where each of _words starts on a row from _x, each after the last at its semibold width and _gap: measured
		// once, the face never changing
		template<size_t N>
		std::array<float, N> rowX(const char* const (&_words)[N], const float _x, const float _px, const float _gap)
		{
			std::array<float, N> x{_x};
			for(size_t i = 1; i < N; ++i)
				x[i] = x[i - 1] + Painter::widthV25(_words[i - 1], _px, 600) + _gap;
			return x;
		}
		// Where each of BarWords starts: the mockup's colX(1) + 38, then 28 apart
		float barWordX(const int _word)
		{
			static const auto x = rowX(BarWords, v25(16 + 132 + 38), WordPx, v25(28));
			return x[static_cast<size_t>(_word)];
		}
		// Main's meter: an output's peak from -60 to 0 dB, in whole mockup pixels of its 120
		int meterPixels(const float _peak)
		{
			if(_peak <= 0.001f)
				return 0;
			return juce::jlimit(0, 120, juce::roundToInt((20 * std::log10(_peak) + 60) / 60 * 120));
		}

		// The column at the screen's right, where the plates had the deck: the old pages under the word shown (mix:
		// Master and FX; library: Browse and Kits), and the step pages with FOLLOW over the Tracks
		constexpr float SideX = 488, SubBase = 36, SubGap = 12;
		constexpr float StepPagesBase = StepTop + 13, StepPageGap = v25(16);
		// The four step pages on a line, FOLLOW (4) after them
		const char* const StepPageNames[]{"1-16", "17-32", "33-48", "49-64", "follow"};
		float stepPageX(const int _page)
		{
			static const auto x = rowX(StepPageNames, SideX, ValuePx, StepPageGap);
			return x[static_cast<size_t>(_page)];
		}

		bool isSampleFile(const juce::String& _path)
		{
			return juce::File(_path).hasFileExtension("wav;aif;aiff;flac");
		}

		bool isSoundDump(const juce::String& _path)
		{
			return juce::File(_path).hasFileExtension("syx");
		}
	}

	Editor::Editor(Processor& _processor) : AudioProcessorEditor(_processor), m_processor(_processor)
	{
		m_importsSeen = m_processor.imports();
		// The Track the relays for Push aim at, which a closed editor leaves as it was
		m_track = m_processor.shownTrack();
		for(int t = 0; t < 16; ++t)
			m_keyChoices[static_cast<size_t>(t)] = {trackParameter("machine", t), trackParameter("lfo1_track", t),
				trackParameter("lfo2_track", t), trackParameter("flt_type", t), trackParameter("band_type", t),
				trackParameter("amp_mode", t), trackParameter("lfo1_sync", t), trackParameter("lfo2_sync", t),
				trackParameter("note", t), trackParameter("gap_sync", t), trackParameter("lfo1_target", t),
				trackParameter("m1", t)};
		setOpaque(true);
		// Up and down choose the Track above or below (keyPressed), the TextEditors keeping their keys while typed in
		setWantsKeyboardFocus(true);
		// Browse's SEARCH, in the list's title line: the dark field of the mockup, its text the list's
		m_search.setColour(juce::TextEditor::backgroundColourId, look::black);
		m_search.setColour(juce::TextEditor::textColourId, colour::ink);
		m_search.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
		m_search.setColour(juce::TextEditor::focusedOutlineColourId, hue::t.c[1]);
		m_search.setColour(juce::CaretComponent::caretColourId, colour::ink);
		m_search.setTextToShowWhenEmpty({}, colour::dim);
		m_search.setSelectAllWhenFocused(true);
		m_search.onTextChange = [this]
		{
			m_browse.search(m_search.getText().trim());
			layout();
			repaint();
		};
		m_search.onEscapeKey = [this] { m_search.clear(); };
		addChildComponent(m_search);
		// RENAME's field, over the card's title line as SEARCH is over the list's: Return or a click elsewhere keeps the
		// name, Escape gives it up
		for(const auto id : {juce::TextEditor::backgroundColourId, juce::TextEditor::textColourId,
			juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId})
			m_rename.setColour(id, m_search.findColour(id));
		m_rename.setColour(juce::CaretComponent::caretColourId, colour::ink);
		m_rename.setInputRestrictions(40);
		m_rename.onReturnKey = [this] { endRename(true); };
		m_rename.onFocusLost = [this] { endRename(true); };
		m_rename.onEscapeKey = [this] { endRename(false); };
		addChildComponent(m_rename);
		// Sized freely by its corner or the host's frame, in the unit's proportions, from three quarters of the small
		// size to twice the large; at the size the set last had
		const int width = m_processor.editorWidth() > 0
			? juce::jlimit(SmallWidth * 3 / 4, Width * 2, m_processor.editorWidth()) : Width;
		setResizable(true, true);
		setResizeLimits(SmallWidth * 3 / 4, SmallHeight * 3 / 4, Width * 2, Height * 2);
		getConstrainer()->setFixedAspectRatio(static_cast<double>(ui::UnitWidth) / ui::UnitHeight);
		setSize(width, juce::roundToInt(width * ui::UnitHeight / ui::UnitWidth));
		layout();
	}

	Editor::~Editor() = default;

	// ---- what is shown ----

	void Editor::showPage(const Page _page)
	{
		// Master and FX open on their rows, as the mockups do
		if(_page != m_page)
		{
			m_master.show(false);
			m_fx.show(-1);
			m_kits.close();
		}
		m_page = _page;
		m_menu = false;
		m_selector.open = false;
		m_seq.shutMenu();
		// The steps chosen are the Track and Pattern pages' alone
		if(_page != Page::Track && _page != Page::Pattern)
			m_chosen.clear();
		if(_page != Page::Browse)
		{
			m_pickStep = -1;
			m_pickLayer = false;
		}
		layout();
		repaint();
	}

	void Editor::showTrack(const int _track)
	{
		if(_track == m_track)
			return;
		m_track = juce::jlimit(0, 15, _track);
		m_processor.setShownTrack(m_track);
		m_selector.open = false;
		m_seq.trackChanged();
		m_pickStep = -1;
		m_pickLayer = false;
		layout();
		repaint();
	}

	void Editor::showMenu(const bool _open)
	{
		m_menu = _open;
		m_selector.open = false;
		layout();
		repaint();
	}

	void Editor::showSeqTab(const int _tab)
	{
		m_seq.showTab(_tab);
		layout();
		repaint();
	}

	void Editor::showMasterDetail(const bool _detail)
	{
		m_master.show(_detail);
		pageChanged();
	}

	void Editor::showMachinePage(const int _page)
	{
		if(_page < 0 || _page >= m_trackPage.machinePages())
			return;
		showFocus(0, _page);
	}

	void Editor::showFocus(const int _section, const int _page)
	{
		m_trackPage.show(_section, _page);
		m_focus = "m";
		pageChanged();
	}

	void Editor::showFx(const int _effect, const int _page)
	{
		m_fx.show(_effect, _page);
		pageChanged();
	}

	void Editor::pageChanged()
	{
		layout();
		repaint();
	}

	void Editor::showKits(const int _slot)
	{
		m_kits.show(_slot);
		pageChanged();
	}

	void Editor::showBrowseLibrary(const int _tree)
	{
		m_browse.show(_tree);
		pageChanged();
	}

	void Editor::showTiles()
	{
		m_trackPage.show(-1, 0);
		pageChanged();
	}

	juce::Rectangle<int> Editor::toPx(const juce::Rectangle<float> _mm) const
	{
		return toPxUnit(_mm.translated(PageDX, PageDY));
	}

	juce::Rectangle<int> Editor::toPxUnit(const juce::Rectangle<float> _mm) const
	{
		return (_mm * scale()).getSmallestIntegerContainer();
	}

	juce::Rectangle<int> Editor::cellArea(const juce::String& _parameterId) const
	{
		for(const auto& c : m_cells)
			if(c.visible && c.parameter && c.parameter->getParameterID() == _parameterId)
				return toPx(c.area());
		return {};
	}

	juce::Rectangle<int> Editor::stepKeyArea(const int _key) const
	{
		return toPxUnit(stepKeyBox(_key));
	}

	juce::Rectangle<int> Editor::stepPageArea(const int _page) const
	{
		return toPxUnit(stepPageBox(_page));
	}

	juce::Rectangle<int> Editor::barArea(const Bar _item) const
	{
		return toPxUnit(barBox(_item));
	}

	juce::Rectangle<float> Editor::stepPageBox(const int _page)
	{
		return wordHitV25(stepPageX(_page), StepPagesBase, Painter::widthV25(StepPageNames[_page], ValuePx, 600),
			ValuePx);
	}

	juce::Rectangle<float> Editor::barBox(const Bar _item) const
	{
		switch(_item)
		{
		case Bar::Track:
		case Bar::Pattern:
		case Bar::Mix:
		case Bar::Library:
		case Bar::Menu:
		{
			const int w = static_cast<int>(_item);
			return wordHitV25(barWordX(w), BarBase, Painter::widthV25(BarWords[w], WordPx, 600), WordPx);
		}
		case Bar::Tempo:
			return wordHitV25(TempoValueX, BarValueBase, Painter::widthV25("300", ValuePx, 600), ValuePx);
		case Bar::Host:
			return wordHitV25(HostX, BarValueBase, Painter::widthV25("host", ValuePx, 600), ValuePx);
		case Bar::Main:
			return wordHitV25(MainValueX, BarValueBase, Painter::widthV25("-00.0 dB", ValuePx, 600), ValuePx);
		}
		return {};
	}


	void Editor::resized()
	{
		m_processor.setEditorWidth(getWidth());
		// SEARCH, on the Library's head line over its rule (ticket 07 of .scratch/lockstep-v25: from 68, 3 columns
		// less 52 wide, 20 high from 62)
		const juce::Rectangle<float> search{v25(68), v25(62), v25(3 * 116 + 2 * 16 - 52), v25(20)};
		m_search.setBounds(toPxUnit(search));
		auto searchFont = Painter::fontPx(ui::Px{14}, 500);
		searchFont.setHeight(searchFont.getHeight() * scale());
		m_search.applyFontToAllText(searchFont, true);
		auto font = Painter::font(3.2f, 500);
		font.setHeight(font.getHeight() * scale());
		m_search.setIndents(juce::roundToInt(2.4f * scale()), juce::roundToInt(0.6f * scale()));
		m_rename.setBounds(toPx({cx(16), 24.6f, 8 * Col - 4, 6.4f}));
		m_rename.applyFontToAllText(font, true);
		m_rename.setIndents(juce::roundToInt(2.4f * scale()), juce::roundToInt(0.6f * scale()));
		repaint();
	}

	// ---- the layout ----

	juce::String Editor::layoutKey() const
	{
		juce::String key;
		key << static_cast<int>(m_page) << "/" << m_track << "/" << (m_menu ? 1 : 0) << "/" << m_focus << "/"
			<< m_stepPage << "/" << (m_follow ? 1 : 0) << "/" << (m_selector.open ? 1 : 0) << "/"
			<< getWidth() << "x" << getHeight() << "/"
			<< m_pickStep << "/" << static_cast<int>(m_processor.sampleLibrary().generation()) << "/"
			<< static_cast<int>(m_processor.trackSounds().generation()) << "/";
		// Every page's own state, a page going back to it as it was
		for(const auto* p : m_pages)
			key << p->key() << "/";
		uint64_t chosen = m_chosen.size();
		for(const int s : m_chosen)
			chosen = mix(chosen, static_cast<uint64_t>(s));
		key << juce::String::toHexString(static_cast<juce::int64>(chosen)) << "/";
		const auto& shown = m_keyChoices[static_cast<size_t>(m_track)];
		// The Sampler's grain and, on CLEAN, its mode: its page's controls follow them (names::control)
		{
			const auto page = samplerPage(m_track);
			key << "/" << static_cast<int>(vintage::grainOf(page.grain)) << ","
				<< static_cast<int>(Dt2Player::modeOf(page.mode)) << "," << page.slices;
		}
		key << "/" << choiceOf(*shown.machine) << "/" << choiceOf(*shown.fltType) << "/" << choiceOf(*shown.bandType) << "/"
			<< choiceOf(*shown.ampMode) << "/" << choiceOf(*shown.lfo1Sync) << "/" << choiceOf(*shown.lfo2Sync) << "/"
			<< choiceOf("delay_source") << "/" << choiceOf("reverb_source") << "/" << choiceOf("delay_sync")
			<< choiceOf("chorus_sync") << choiceOf("phaser_sync") << choiceOf(*shown.gapSync) << choiceOf("chorus_type")
			<< choiceOf("phaser_mode") << "/"
			<< m_processor.sampleName(m_track) << "/" << m_processor.sampleName(Processor::layerSlot(m_track)) << "/";
		// The LFOs' TARGET lists name Machine 1-24 by the machine of the Track each aims at
		key << choiceOf(*shown.lfo1Track) << "," << choiceOf(*shown.lfo2Track) << ",";
		// LFO 1 on its LFO 2 shows no ON TRACK
		key << (aimsAtLfo(static_cast<LfoTarget>(choiceOf(*shown.lfo1Target))) ? 1 : 0) << ",";
		// PITCH shows NOTE plus TUNE's distance from its reference (ticket 39), SOPHIE's TUNE its Machine 2; a
		// Machinedrum voice its KEY where a key track reads it (ticket 40)
		key << choiceOf(*shown.tune) << ","
			<< (trackMachine(m_track).family == Family::Sophie ? choiceOf(*trackParameter("m2")) : 0) << ","
			<< (choiceOf(*trackParameter("flt_key")) != 0 ? 1 : 0)
			<< choiceOf(*trackParameter("layer_on")) << choiceOf(*trackParameter("layer_note")) << ",";
		for(const auto& t : m_keyChoices)
			key << choiceOf(*t.machine) << ",";
		// What of the instrument the page shown shows (Browse's libraries, Seq's pattern)
		key << "/" << m_pages[static_cast<size_t>(m_page)]->contentKey();
		return key;
	}

	void Editor::layout()
	{
		++m_layouts;
		m_cells.clear();
		m_hits.clear();
		m_regions.clear();
		m_blocks.clear();
		buildHardware();
		m_pages[static_cast<size_t>(m_page)]->build();
		if(m_menu)
			buildMenu();
		if(m_selector.open)
			buildSelector();
		m_search.setVisible(m_page == Page::Browse && !m_menu);
		if(m_rename.isVisible()
			&& (m_menu || !(m_page == Page::Kits || m_page == Page::Browse)))
			endRename(false);
		for(auto& r : m_regions)
			r.last = r.state();
		m_key = layoutKey();
	}

	Hit Editor::cellHit(const int _index)
	{
		const auto& c = m_cells[static_cast<size_t>(_index)];
		Hit hit;
		hit.r = c.area();
		hit.cell = _index;
		hit.keepsLocks = true;
		// A double-click takes off the Lock of the steps edited, else gives the default back
		hit.doubleClick = [this, _index]
		{
			const auto& cell = m_cells[static_cast<size_t>(_index)];
			if(!cell.parameter || cell.off)
				return;
			if(lockEdit() && lockable(cell))
				removeLocks(cell);
			else
				setNormalised(*cell.parameter, cell.parameter->getDefaultValue());
			repaint(toPx(cell.area().expanded(0.5f)));
		};
		hit.cursor = c.look == Cell::Look::Fader || c.look == Cell::Look::Encoder || c.look == Cell::Look::Thin
			|| c.look == Cell::Look::Row || c.look == Cell::Look::Tick || c.look == Cell::Look::Line
			|| (c.look == Cell::Look::Value && !c.isList())
			? juce::MouseCursor::UpDownResizeCursor
			: c.isList() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::LeftRightResizeCursor;
		return hit;
	}

	int Editor::addCell(Cell _cell)
	{
		const int index = static_cast<int>(m_cells.size());
		m_cells.push_back(std::move(_cell));
		const auto& c = m_cells.back();
		if(!c.visible)
			return index;
		// Words: a word clicked is chosen, a gesture of its own (or the Lock of the steps edited)
		if(c.look == Cell::Look::Words)
		{
			const auto boxes = ui::Painter::wordBoxes(c.x, c.y + ui::Painter::capOf(ui::Px{16}), ui::wordsOf(c),
				ui::Px{16}, ui::WordGap);
			for(size_t i = 0; i < boxes.size(); ++i)
			{
				Hit word;
				word.r = boxes[i];
				word.keepsLocks = true;
				word.click = [this, index, i]
				{
					const auto& cell = m_cells[static_cast<size_t>(index)];
					if(cell.parameter && !cell.off && !sectionOff(cell.section))
						cellSet(cell, cell.normalisedOf(static_cast<int>(i)));
				};
				addHit(std::move(word));
			}
		}
		else
			addHit(cellHit(index));
		watch(c.area(), [this, index]
		{
			const auto& cell = m_cells[static_cast<size_t>(index)];
			uint64_t h = mixFloat(0, cell.normalised());
			float lock = -1;
			if(lockOf(cell, lock))
				h = mixFloat(h, lock);
			h = mix(h, sectionOff(cell.section) ? 1 : 0);
			return mix(h, lockEdit() ? 1 : 0);
		});
		return index;
	}

	void Editor::watch(const juce::Rectangle<float> _r, std::function<uint64_t()> _state)
	{
		m_regions.push_back({_r, std::move(_state), 0, m_buildingUnit});
	}

	int Editor::dropTrack() const
	{
		// On the Library the pads; elsewhere the Tracks' column
		return m_page == Page::Browse ? screen::padAt(m_press.last) : trackAt(unitOf(m_press.last));
	}

	int Editor::trackAt(const juce::Point<float> _unit)
	{
		if(_unit.y < TrackTop || _unit.y >= TrackBottom || _unit.x < TrackX)
			return -1;
		const int k = static_cast<int>((_unit.x - TrackX) / TrackPitch);
		return k < 16 ? k : -1;
	}

	// ---- the frame ----

	void Editor::frame()
	{
		// The time since the last frame, a 30th of a second for the first and at most a 10th after a pause (the
		// window hidden, the message thread held). A display faster than 180 Hz has a frame every other vblank or
		// more: the message thread is the host's, and Master repainting its meters each frame takes 1.7 ms of it
		const double now = juce::Time::getMillisecondCounterHiRes();
		if(m_lastFrame > 0 && now - m_lastFrame < 1000.0 / 180)
			return;
		const double seconds = m_lastFrame > 0 ? std::min((now - m_lastFrame) / 1000, 0.1) : 1.0 / 30;
		m_lastFrame = now;
		tick(seconds);
	}

	void Editor::tick(const double _seconds)
	{
		// A Track shown by Push's Track relay
		showTrack(m_processor.shownTrack());
		// A Track's light falls by 0.8 each 30th of a second once its voice stops, whatever the frames' rate
		const uint32_t live = m_processor.liveTracks();
		const float fall = std::pow(0.8f, static_cast<float>(_seconds * 30));
		for(size_t t = 0; t < m_activity.size(); ++t)
			m_activity[t] = (live >> t) & 1 ? 1.0f : m_activity[t] * fall;

		// Steps chosen hold the page where they are: the Track shown's on the Track page, any on Pattern
		if(m_follow && (m_page == Page::Pattern ? m_chosen.empty() : lockSteps().empty()))
		{
			const int step = m_processor.playingStep(m_track);
			if(step >= 0)
				m_stepPage = juce::jlimit(0, 3, step / 16);
			// Overview's page follows the Track shown's row
			if(const int row = m_processor.playingRowStep(m_track); row >= 0 && m_page == Page::Seq && m_seq.tab() == 1)
				m_seq.followRow(row);
		}
		// The Hit of the Track shown, rendered apart for VOICE's picture, asked again as its sound changes (ticket 37);
		// Browse's machines, each once (ticket 08 of .scratch/lockstep-redesign)
		if(m_page == Page::Track)
			m_processor.previewTrack(m_track);
		if(m_page == Page::Browse && m_browse.tree() == 3)
			m_processor.previewMachines(m_browse.machinesWanted());
		m_repainted = 0;
		m_repaintedAreas.clear();
		m_repaintedPixels.clear();
		if(m_press.hit < 0 && layoutKey() != m_key)
		{
			layout();
			repaint();
			m_repainted = 1;
			m_repaintedPixels.add(getLocalBounds());
			return;
		}
		for(auto& r : m_regions)
		{
			const auto s = r.state();
			if(s != r.last)
			{
				r.last = s;
				const auto px = r.unit ? toPxUnit(r.r.expanded(0.5f)) : toPx(r.r.expanded(0.5f));
				repaint(px);
				m_repaintedAreas.push_back(r.r);
				m_repaintedPixels.add(px);
				m_toPaint.add(px);
				++m_repainted;
			}
		}
		if(m_toastUntil > 0 && juce::Time::getMillisecondCounterHiRes() > m_toastUntil)
		{
			m_toastUntil = 0;
			const auto px = toPx({ScreenX, ToastBase - 6, ScreenW, 9});
			repaint(px);
			m_repaintedPixels.add(px);
			m_toPaint.add(px);
			++m_repainted;
		}
		// A walk of the Locker's ended: what it found and what it missed
		if(m_importsSeen != m_processor.imports())
		{
			m_importsSeen = m_processor.imports();
			toast(lockerSummary());
		}
		// A sample an old set no longer plays, once
		if(const auto notices = m_processor.takeNotices(); !notices.isEmpty())
			toast(notices.joinIntoString("; "));
	}

	// ---- the hardware: the top bar, the column at the right, the Tracks under the screen ----

	Editor::Page Editor::pageOfWord(const int _word) const
	{
		// Each word opens the old page it stands for until its own page comes (ticket 01 of .scratch/lockstep-v25)
		switch(_word)
		{
		case 0: return Page::Track;
		case 1: return m_page == Page::Seq ? Page::Seq : Page::Pattern;
		case 2: return m_page == Page::Fx || m_page == Page::Master ? m_page : Page::Mix;
		default: return m_page == Page::Kits ? Page::Kits : Page::Browse;
		}
	}

	int Editor::wordOfPage() const
	{
		switch(m_page)
		{
		case Page::Track: return 0;
		case Page::Seq:
		case Page::Pattern: return 1;
		case Page::Master:
		case Page::Fx:
		case Page::Mix: return 2;
		case Page::Kits:
		case Page::Browse: break;
		}
		return 3;
	}

	void Editor::buildHardware()
	{
		// The header's CPU, on every page: repainted when its whole percent changes
		watch({ScreenX + ScreenW - CpuWidth, ScreenY + 2, CpuWidth, 8}, [this] { return static_cast<uint64_t>(cpuPercent()); });
		m_buildingUnit = true;
		// The bar's four pages and the menu
		for(int w = 0; w < 5; ++w)
		{
			Hit hit;
			hit.r = barBox(static_cast<Bar>(w));
			if(w < 4)
				hit.click = [this, w] { showPage(pageOfWord(w)); };
			else
				hit.click = [this] { showMenu(!m_menu); };
			addHit(std::move(hit));
		}
		// The tempo: the host's while HOST is on, fixed; the sequencer's own once it is off, a drag up or down a beat a
		// minute every 8 of the mockup's pixels, as its dragNumber, or the wheel (mouseWheelMove)
		{
			Hit tempo;
			tempo.r = barBox(Bar::Tempo);
			tempo.cursor = juce::MouseCursor::UpDownResizeCursor;
			tempo.press = [this]
			{
				if(hostTempo())
					return;
				m_press.value = m_tempo->convertFrom0to1(m_tempo->getValue());
				m_tempo->beginChangeGesture();
				m_press.gesture = true;
			};
			tempo.drag = [this](float, float)
			{
				if(!m_press.gesture)
					return;
				const float bpm = std::round(m_press.value + (m_press.down.y - m_press.last.y) / v25(8));
				m_tempo->setValueNotifyingHost(m_tempo->convertTo0to1(bpm));
			};
			tempo.end = [this]
			{
				// Ended as begun, whatever HOST became meanwhile
				if(m_press.gesture)
					m_tempo->endChangeGesture();
				m_press.gesture = false;
			};
			tempo.click = tempo.end;
			addHit(std::move(tempo));
			Hit host;
			host.r = barBox(Bar::Host);
			host.click = [this]
			{
				setNormalised(*m_tempoHost, hostTempo() ? 0.0f : 1.0f);
			};
			addHit(std::move(host));
		}
		// Main: master_volume, its value after its meter, dragged like an encoder (the longer way of the gesture, 60 mm
		// for the whole range, Shift a tenth as far), a double-click back to its default; one host gesture
		{
			Hit main;
			main.r = barBox(Bar::Main);
			main.cursor = juce::MouseCursor::UpDownResizeCursor;
			main.press = [this]
			{
				m_press.value = m_volume->getValue();
				m_volume->beginChangeGesture();
			};
			main.drag = [this](const float _dx, const float _dy)
			{
				const auto gone = m_press.last - m_press.down;
				const float move = std::abs(gone.x) >= std::abs(gone.y) ? _dx : -_dy;
				m_press.value = juce::jlimit(0.0f, 1.0f,
					m_press.value + move / 60 * (m_press.mods.isShiftDown() ? 0.1f : 1.0f));
				m_volume->setValueNotifyingHost(m_press.value);
			};
			main.end = [this] { m_volume->endChangeGesture(); };
			main.click = main.end;
			main.doubleClick = [this]
			{
				setNormalised(*m_volume, m_volume->getDefaultValue());
			};
			addHit(std::move(main));
		}
		// What the bar shows that changes without a layout: the pattern, the tempo and HOST, Main's level; its meter
		watch({PatternX - 1, 0, MainMeter.getX() - PatternX, BarBottom - 1}, [this]
		{
			uint64_t h = mix(static_cast<uint64_t>(m_processor.currentPattern()), hostTempo() ? 1 : 0);
			return mix(h, static_cast<uint64_t>(std::lround(shownTempo())));
		});
		watch(MainMeter.expanded(0.5f), [this]
		{
			return static_cast<uint64_t>(meterPixels(m_processor.outputPeak(0)));
		});
		watch({MainValueX - v25(6), 0, UnitWidth - MainValueX + v25(6), BarBottom - 1}, [this]
		{
			return mixFloat(0, m_volume->getValue());
		});
		// The column: the old pages under the word shown
		for(const auto& [page, i] : sidePages())
		{
			Hit hit;
			hit.r = sidePageBox(i);
			hit.click = [this, page = page] { showPage(page); };
			addHit(std::move(hit));
		}
		// The Track, Pattern, Mix and Library pages take the window under the bar whole (tickets 02 to 07 of
		// .scratch/lockstep-v25)
		if(m_page == Page::Track || m_page == Page::Pattern || m_page == Page::Mix || m_page == Page::Browse)
		{
			m_buildingUnit = false;
			return;
		}
		// The step pages and FOLLOW: a page chosen; past the Track's length it lengthens the Track to that page's end,
		// the steps it opens as a shorter length left them, for a page copied in Seq's Detail (ticket 40)
		for(int pg = 0; pg < 4; ++pg)
		{
			Hit page;
			page.r = stepPageBox(pg);
			page.click = [this, pg]
			{
				if(pg >= (trackLength(m_track) + 15) / 16)
					editPattern([&](Pattern& _p) { _p.trackLength[static_cast<size_t>(m_track)] = (pg + 1) * 16; });
				m_stepPage = pg;
				m_follow = false;
			};
			addHit(std::move(page));
		}
		{
			Hit follow;
			follow.r = stepPageBox(4);
			follow.click = [this] { m_follow = !m_follow; };
			addHit(std::move(follow));
		}
		watch(stepPageBox(0).getUnion(stepPageBox(4)), [this]
		{
			uint64_t h = mix(static_cast<uint64_t>(m_stepPage), m_follow ? 1 : 0);
			return mix(h, static_cast<uint64_t>((trackLength(m_track) + 15) / 16));
		});
		for(int k = 0; k < 16; ++k)
		{
			const float x = trackX(k);
			Hit pad;
			pad.r = {x, TrackTop, TrackPitch, StepTop - TrackTop};
			pad.press = [this, k] { showTrack(k); };
			addHit(std::move(pad));

			Hit step;
			step.r = {x, StepTop, TrackPitch, StripY - StepTop};
			step.keepsLocks = true;
			step.click = [this, k] { toggleTrig(m_track, m_stepPage * 16 + k); };
			addHit(std::move(step));

			Hit strip;
			strip.r = {x, StripY, TrackPitch, StripH};
			strip.keepsLocks = true;
			strip.press = [this, k]
			{
				const int n = m_stepPage * 16 + k;
				m_stripDragOn = !stepChosen(m_track, n);
				m_stripFrom = k;
				chooseStep(m_track, n, m_stripDragOn);
				if(m_page != Page::Track || m_menu)
				{
					m_page = Page::Track;
					m_menu = false;
				}
			};
			strip.drag = [this](float, float)
			{
				const int q = juce::jlimit(0, 15, static_cast<int>((m_press.last.x - TrackX) / TrackPitch));
				for(int j = std::min(q, m_stripFrom); j <= std::max(q, m_stripFrom); ++j)
				{
					chooseStep(m_track, m_stepPage * 16 + j, m_stripDragOn);
				}
			};
			addHit(std::move(strip));

			// The name's pane and PLAY: the Track shown, its voice sounding, its machine
			watch({x, TrackTop, TrackPitch, StepTop - TrackTop}, [this, k]
			{
				uint64_t h = mix(0, k == m_track ? 1 : 0);
				h = mix(h, m_activity[static_cast<size_t>(k)] > 0.5f ? 1 : 0);
				return mix(h, static_cast<uint64_t>(choiceOf(trackParameter("machine", k)->getParameterID())));
			});
			// The step key and its Lock strip
			watch({x, StepTop, TrackPitch, TrackBottom - StepTop}, [this, k]
			{
				const int n = m_stepPage * 16 + k;
				uint64_t h = mix(0, pattern().step(m_track, n).trig ? 1 : 0);
				h = mix(h, m_processor.playingStep(m_track) == n ? 1 : 0);
				h = mix(h, n < trackLength(m_track) ? 1 : 0);
				h = mix(h, stepChosen(m_track, n) ? 1 : 0);
				return mix(h, pattern().step(m_track, n).lockCount);
			});
		}
		m_buildingUnit = false;
		// Down to the descenders of the header's words (the p, y and g of "playing")
		watch({ScreenX, ScreenY, ScreenW, 11}, [this]
		{
			uint64_t h = 0;
			for(int t = 0; t < 16; ++t)
				h = mix(h, m_processor.playingStep(t) >= 0 ? 1 : 0);
			h = mix(h, static_cast<uint64_t>(m_processor.chainSlot() + 1));	// Seq's CHAIN n/m
			h = mix(h, static_cast<uint64_t>(m_processor.trackColour(m_track)));	// Sound's COLOR
			return mix(h, static_cast<uint64_t>(m_processor.currentPattern()));
		});
	}

	std::vector<std::pair<Editor::Page, int>> Editor::sidePages() const
	{
		switch(wordOfPage())
		{
		case 1: return {{Page::Pattern, 0}, {Page::Seq, 1}};
		case 2: return {{Page::Mix, 0}, {Page::Master, 1}, {Page::Fx, 2}};
		case 3: return {{Page::Browse, 0}, {Page::Kits, 1}};
		default: return {};
		}
	}

	juce::Point<float> Editor::sidePagePlace(const int _i) const
	{
		// On the Pattern page, at the right of the chain's line until Seq goes (ticket 08); elsewhere the column under
		// the bar
		if(m_page == Page::Pattern)
			return {v25(1468 + 60 * static_cast<float>(_i)), v25(812)};
		// On the Mix page, at the right of its head until Master and FX go (ticket 08)
		if(m_page == Page::Mix)
			return {v25(1368 + 72 * static_cast<float>(_i)), v25(77)};
		// On the Library, on its head line after SEARCH until Kits goes (ticket 08)
		if(m_page == Page::Browse)
			return {v25(440 + 72 * static_cast<float>(_i)), v25(77)};
		return {SideX, SubBase + static_cast<float>(_i) * SubGap};
	}

	juce::Rectangle<float> Editor::sidePageBox(const int _i) const
	{
		const auto at = sidePagePlace(_i);
		return wordHitV25(at.x, at.y, Painter::widthV25("master", WordPx, 600), WordPx);
	}

	bool Editor::hostTempo() const
	{
		return m_tempoHost->getValue() >= 0.5f;
	}

	double Editor::shownTempo() const
	{
		// The host's once a block has played it; its own until then
		if(const double played = m_processor.playedTempo(); hostTempo() && played > 0)
			return played;
		return m_tempo->convertFrom0to1(m_tempo->getValue());
	}

	void Editor::drawFrame(Painter& _p)
	{
		// On black (paintArea), the plates gone (ticket 01 of .scratch/lockstep-v25). The bar: the mockup's two
		// squares and its name; the pages, the one shown in ink, underlined; the menu
		_p.rect(v25(16), v25(18), v25(10), v25(10), look::ink);
		_p.rect(v25(28), v25(18), v25(10), v25(10), juce::Colour(0xffFF4B3E));
		_p.textV25(v25(46), v25(30), "LOCKSTEP", 14, look::ink, 600);
		const int shown = m_menu ? 4 : wordOfPage();
		for(int w = 0; w < 5; ++w)
		{
			const bool on = w == shown;
			const float x = barWordX(w);
			_p.textV25(x, BarBase, BarWords[w], WordPx, on ? look::ink : look::mid, on ? 600 : 500);
			if(on)
				_p.rect(x, BarBase + v25(3), Painter::widthV25(BarWords[w], WordPx, 600), v25(1), look::ink);
		}
		// The pattern; the tempo, HOST; Main's meter and its level
		_p.textV25(PatternX, BarValueBase, "pattern", ValuePx, look::mid);
		_p.textV25(PatternX + v25(50), BarValueBase, screen::patternName(m_processor.currentPattern()), ValuePx,
			look::ink, 600);
		const bool host = hostTempo();
		_p.textV25(TempoX, BarValueBase, "tempo", ValuePx, look::mid);
		_p.textV25(TempoValueX, BarValueBase, juce::String(std::lround(shownTempo())), ValuePx,
			host ? look::mid : look::ink, 600);
		_p.textV25(HostX, BarValueBase, "host", ValuePx, host ? look::ink : look::mid, 600);
		if(host)
			_p.rect(HostX, BarValueBase + v25(3), Painter::widthV25("host", ValuePx, 600), v25(1), look::ink);
		_p.textV25(MainX, BarValueBase, "main", ValuePx, look::mid);
		_p.rect(MainMeter.getX(), MainMeter.getY(), MainMeter.getWidth(), MainMeter.getHeight(), look::hair);
		if(const int lit = meterPixels(m_processor.outputPeak(0)); lit > 0)
			_p.rect(MainMeter.getX(), MainMeter.getY(), v25(static_cast<float>(lit)), MainMeter.getHeight(),
				look::green);
		_p.textV25(MainValueX, BarValueBase,
			m_volume->getCurrentValueAsText(), ValuePx, look::ink, 600);
		_p.rect(v25(16), BarBottom, v25(1568), v25(1), look::hair);

		// The column: the old pages under the word shown; the step pages and FOLLOW
		for(const auto& [page, i] : sidePages())
		{
			const bool on = page == m_page;
			const auto name = juce::String(page == Page::Master ? "master" : page == Page::Fx ? "fx"
				: page == Page::Browse ? "browse" : page == Page::Pattern ? "rows" : page == Page::Seq ? "seq"
				: page == Page::Mix ? "mix" : "kits");
			const auto at = sidePagePlace(i);
			_p.textV25(at.x, at.y, name, WordPx, on ? look::ink : look::mid, on ? 600 : 500);
			if(on)
				_p.rect(at.x, at.y + v25(3), Painter::widthV25(name, WordPx, 600), v25(1), look::ink);
		}
		// The Track, Pattern, Mix and Library pages draw their own under the bar (buildHardware)
		if(m_page == Page::Track || m_page == Page::Pattern || m_page == Page::Mix || m_page == Page::Browse)
			return;
		const int pages = (trackLength(m_track) + 15) / 16;
		for(int pg = 0; pg < 5; ++pg)
		{
			const bool on = pg < 4 ? pg == m_stepPage : m_follow;
			const float x = stepPageX(pg);
			const auto colour = on ? look::ink : pg < 4 && pg >= pages ? look::low : look::mid;
			_p.textV25(x, StepPagesBase, StepPageNames[pg], ValuePx, colour, 600);
			if(on)
				_p.rect(x, StepPagesBase + v25(3), Painter::widthV25(StepPageNames[pg], ValuePx, 600), v25(1),
					look::ink);
		}

		// Each Track: its name on its pane, the Track shown's bright; PLAY while its voice sounds, dim on the Track
		// shown; the step key lit on a trig, half on the step playing, greyed past the Track's length; the Lock strip
		// lit on a step chosen for a Lock, dim on one that holds Locks
		const auto& p = pattern();
		const int playing = m_processor.playingStep(m_track), length = trackLength(m_track);
		for(int k = 0; k < 16; ++k)
		{
			const auto pane = namePaneBox(k);
			const bool selected = k == m_track;
			_p.rect(pane.getX(), pane.getY(), pane.getWidth(), pane.getHeight(), colour::cellBack, 1);
			auto name = machineName(k).toLowerCase();
			if(name.isNotEmpty())
				name = name.substring(0, 1).toUpperCase() + name.substring(1);
			_p.text(pane.getCentreX(), pane.getCentreY() + Painter::capOf(Px{12}) / 2, name, Px{12},
				selected ? colour::oled : colour::oledDim, selected ? 600 : 500, Painter::Align::Centre);
			const float cx = trackX(k) + TrackPitch / 2, py = (pane.getBottom() + StepTop + 18 - 26.3f / 2) / 2;
			if(m_activity[static_cast<size_t>(k)] > 0.5f)
				_p.dot(cx, py, 1.1f, look::green, look::green, 0);
			else if(selected)
				_p.dot(cx, py, 1.1f, look::green.withAlpha(0.35f), look::green.withAlpha(0.35f), 0);

			const int n = m_stepPage * 16 + k;
			const auto key = stepKeyBox(k);
			const auto& s = p.step(m_track, n);
			const auto fill = s.trig ? look::ink : playing == n ? look::ink.withAlpha(0.5f) : colour::button;
			_p.rect(key.getX(), key.getY(), key.getWidth(), key.getHeight(), fill, 2.5f);
			if(n >= length)
				_p.rect(key.getX(), key.getY(), key.getWidth(), key.getHeight(), juce::Colour(0x8c000000), 2.5f);
			const auto strip = juce::Rectangle<float>(key.getX(), StripY + 1.5f, key.getWidth(), StripH - 3);
			const auto lock = stepChosen(m_track, n) ? look::red
				: s.lockCount ? look::red.withAlpha(0.35f) : look::hair;
			_p.rect(strip.getX(), strip.getY(), strip.getWidth(), strip.getHeight(), lock, 1);
		}
	}
	// ---- the paint ----

	void Editor::paint(juce::Graphics& _g)
	{
		// The areas the frames marked since the last paint drawn in one pass that culls by each of them, then each
		// rest of the clip alone: the window gives one paint for all it repaints, and its Graphics tells only their
		// bounds, which over a meter on the screen and a light under it hold all that lies between; what lies there
		// would be laid out though nothing of it is drawn. A pass per area costs the whole window's walk each (21
		// meters on Master, twice Master's whole meters). A test collecting the texts drawn has them once, in one
		// paint
		juce::RectangleList<int> marked(m_toPaint);
		m_toPaint.clear();
		const auto clip = _g.getClipBounds();
		if(ui::Painter::drawnTexts)
		{
			paintArea(_g, nullptr);
			return;
		}
		marked.clipTo(clip);
		if(!marked.isEmpty())
		{
			const juce::Graphics::ScopedSaveState state(_g);
			if(_g.reduceClipRegion(marked))
				paintArea(_g, &marked);
		}
		juce::RectangleList<int> rest(clip);
		rest.subtract(marked);
		for(const auto& r : rest)
		{
			const juce::Graphics::ScopedSaveState state(_g);
			if(_g.reduceClipRegion(r))
				paintArea(_g, nullptr);
		}
	}

	void Editor::paintArea(juce::Graphics& _g, const juce::RectangleList<int>* _region)
	{
		// Black also where the window is wider or taller than the unit
		_g.fillAll(look::black);
		_g.addTransform(juce::AffineTransform::scale(scale()));
		Painter p(_g, scale());
		p.within(_region, {});
		drawFrame(p);
		// The screen's pages in their own frame, ui::PageDX and PageDY further
		_g.addTransform(juce::AffineTransform::translation(PageDX, PageDY));
		p.within(_region, {PageDX, PageDY});
		drawPage(p);
		if(m_menu)
			drawMenu(p);
		if(m_selector.open)
			drawSelector(p);
		// A sample dragged from Browse: its name under the mouse, a frame on the Track it would load on
		// ... or a Track sound
		if(const auto dragged = m_browse.dragged(); m_press.moved && dragged.isNotEmpty())
		{
			const int tree = m_browse.tree();
			const auto& h = tree == 1 ? hue::a : tree == 3 ? hue::k : tree == 4 ? hue::p : hue::g;
			const auto at = m_press.last;
			// The Track it would go on framed, its column from the name to the Lock strip (the unit's frame, drawn
			// here in the pages')
			if(const int k = screen::padAt(at); k >= 0 && m_page == Page::Browse)
			{
				const auto b = screen::padBox(k);
				p.frame(b.getX(), b.getY(), b.getWidth(), b.getHeight(), look::ink, v25(3), v25(2));
			}
			else if(const int t = trackAt(unitOf(at)); t >= 0)
				p.frame(trackX(t) - PageDX + 0.4f, TrackTop - PageDY, TrackPitch - 0.8f, TrackBottom - TrackTop, h.c[0],
					1.8f, 0.6f);
			p.rect(at.x - 17, at.y - 5, 34, 10, juce::Colour(0xff2b2a26), 0.8f);
			p.frame(at.x - 17, at.y - 5, 34, 10, h.c[0], 0.8f, 0.3f);
			p.text(at.x, at.y + 1.4f, dragged.substring(0, 14), 3.2f, colour::ink,
				600, Painter::Align::Centre);
		}
		if(lockEdit())
		{
			// The v25 Track page's: the bar's hairline red, the steps in the head's middle (colX(5), in the pages'
			// frame)
			p.rect(v25(16) - PageDX, BarBottom - PageDY, v25(1568), v25(2), colour::lock);
			juce::StringArray steps;
			const auto chosen = lockSteps();
			for(const int s : chosen)
				steps.add(juce::String(s + 1));
			const auto title = (chosen.size() > 1 ? "LOCK STEPS " : "LOCK STEP ") + steps.joinIntoString(", ");
			p.textV25(v25(16 + 5 * 132) - PageDX, v25(77) - PageDY, title, 13, colour::lock, 600);
		}
		if(m_toastUntil > 0)
		{
			// In the foot line's middle, words on black over what it covers there a moment
			const auto r = toastBox(m_toast);
			p.rect(r.getX(), r.getY(), r.getWidth(), r.getHeight(), look::black);
			p.text(r.getCentreX(), ToastBase, m_toast, Px{14}, m_toastError ? look::red : look::ink, 500,
				Painter::Align::Centre);
		}
	}

	// ---- the mouse ----

	void Editor::mouseDown(const juce::MouseEvent& _e)
	{
		// The right button presses only what takes it (the Track page's steps)
		if(_e.mods.isPopupMenu())
		{
			const int under = hitAt(toMm(_e.position));
			if(under < 0 || !m_hits[static_cast<size_t>(under)].right)
				return;
		}
		// A click beside RENAME's field keeps its name: the editor takes no focus from it
		endRename(true);
		// A double-click is one where both presses fall on the same page: where the first shows another (the SAMPLE
		// lane's shows Browse), the second does nothing there, wherever it falls (Browse's LIBRARY, under Seq's lanes)
		const bool samePage = m_pressPage == m_page;
		m_pressPage = m_page;
		if(!samePage && _e.getNumberOfClicks() >= 2)
			return;
		// The point in each frame: a hit of the hardware takes the unit's mm, a page's the pages'
		const auto unit = toMm(_e.position), page = unit - juce::Point<float>(PageDX, PageDY);
		const auto in = [&](const Hit& _h) { return _h.r.contains(_h.unit ? unit : page); };
		const int found = hitAt(unit);
		const auto mm = found >= 0 && m_hits[static_cast<size_t>(found)].unit ? unit : page;
		// ASSIGN armed: a cell sets the LFO's TARGET or says it cannot be one; anything but ASSIGN itself disarms
		if(m_assign >= 0)
		{
			const auto* hit = found >= 0 ? &m_hits[static_cast<size_t>(found)] : nullptr;
			if(hit && hit->cell >= 0 && m_page == Page::Track)
			{
				const auto& cell = m_cells[static_cast<size_t>(hit->cell)];
				m_press = {};
				const auto target = lfoTargetOf(cell);
				// A cell drawn without its name (Sound's rows' large value) is named as the host names it
				const auto name = cell.name.isNotEmpty() || !cell.parameter ? cell.name : cell.parameter->getName(32);
				if(target == LfoTarget::None)
				{
					toast(name + " is no LFO target", true);
					return;
				}
				auto& p = *trackParameter("lfo" + juce::String(m_assign + 1) + "_target");
				setNormalised(p, p.convertTo0to1(static_cast<float>(target)));
				toast("LFO " + juce::String(m_assign + 1) + " target: " + name);
				m_assign = -1;
				layout();
				repaint();
				return;
			}
		}
		if(!m_chosen.empty() && (found < 0 || !m_hits[static_cast<size_t>(found)].keepsLocks))
		{
			m_chosen.clear();
			repaint();
		}
		// A press disarms a lane's X; an X's press arms the line again (Press::armed)
		m_press = {};
		m_press.armed = m_seq.takeArmed();
		m_press.assign = m_assign;
		if(m_assign >= 0)
		{
			m_assign = -1;
			repaint();
		}
		if(found < 0)
			return;
		m_press.hit = found;
		m_press.down = m_press.last = mm;
		m_press.mods = _e.mods;
		const auto& hit = m_hits[static_cast<size_t>(found)];
		if(_e.getNumberOfClicks() >= 2 && samePage && hit.doubleClick)
		{
			// A copy: a double click that shows another Track lays out again, which frees the hits
			const auto doubleClick = hit.doubleClick;
			doubleClick();
			m_press.hit = -1;
			return;
		}
		// A field whose click opens the selector (LENGTH): the double click's second press falls on the selector, and
		// goes to the field beneath it
		if(_e.getNumberOfClicks() >= 2 && m_selector.open)
			for(int i = found - 1; i >= 0; --i)
			{
				const auto& under = m_hits[static_cast<size_t>(i)];
				if(!in(under) || !under.doubleClick)
					continue;
				m_selector.open = false;
				const auto doubleClick = under.doubleClick;
				doubleClick();
				m_press.hit = -1;
				layout();
				repaint();
				return;
			}
		if(hit.cell >= 0)
			cellDown(m_cells[static_cast<size_t>(hit.cell)]);
		if(hit.press)
			hit.press();
	}

	int Editor::hitAt(const juce::Point<float> _unit) const
	{
		// The topmost, each in its frame: a hit of the hardware in the unit's mm, a page's in the pages'
		const auto page = _unit - juce::Point<float>(PageDX, PageDY);
		for(int i = static_cast<int>(m_hits.size()) - 1; i >= 0; --i)
			if(const auto& h = m_hits[static_cast<size_t>(i)]; h.r.contains(h.unit ? _unit : page))
				return i;
		return -1;
	}

	void Editor::mouseDrag(const juce::MouseEvent& _e)
	{
		if(m_press.hit < 0)
			return;
		// In the frame of the hit pressed
		const auto mm = toMm(_e.position) - (m_hits[static_cast<size_t>(m_press.hit)].unit ? juce::Point<float>()
			: juce::Point<float>(PageDX, PageDY));
		m_press.mods = _e.mods;
		if(!m_press.moved && mm.getDistanceFrom(m_press.down) > 0.8f)
			m_press.moved = true;
		if(m_press.moved)
		{
			const auto hit = m_hits[static_cast<size_t>(m_press.hit)];
			const auto delta = mm - m_press.last;
			m_press.last = mm;
			if(hit.cell >= 0)
				cellDrag(m_cells[static_cast<size_t>(hit.cell)], delta, _e.mods.isShiftDown());
			else if(hit.steps && hit.stepMm > 0)
			{
				m_press.accumulated += delta.x;
				const int n = static_cast<int>(m_press.accumulated / hit.stepMm);
				if(n)
				{
					hit.steps(n);
					m_press.accumulated -= static_cast<float>(n) * hit.stepMm;
				}
			}
			else if(hit.drag)
				hit.drag(delta.x, delta.y);
			repaint();
		}
		else
			m_press.last = mm;
	}

	void Editor::mouseUp(const juce::MouseEvent&)
	{
		if(m_press.hit < 0)
			return;
		const auto hit = m_hits[static_cast<size_t>(m_press.hit)];
		if(hit.cell >= 0)
			cellUp(m_cells[static_cast<size_t>(hit.cell)]);
		else if(!m_press.moved && hit.click)
			hit.click();
		else if(m_press.moved && hit.end)
			hit.end();
		m_press.hit = -1;
		if(layoutKey() != m_key)
			layout();
		repaint();
	}

	void Editor::mouseMove(const juce::MouseEvent& _e)
	{
		const auto unit = toMm(_e.position), page = unit - juce::Point<float>(PageDX, PageDY);
		for(auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
			if(it->r.contains(it->unit ? unit : page))
			{
				setMouseCursor(it->cursor);
				if(it->hover)
				{
					// What it changes laid out at once, as a click's: the hits then hold what it chose
					const auto hover = it->hover;
					hover();
					if(layoutKey() != m_key)
						layout();
				}
				return;
			}
		setMouseCursor(juce::MouseCursor::NormalCursor);
	}

	bool Editor::keyPressed(const juce::KeyPress& _key)
	{
		// The Track above or below, on every page (v25); left and right stay free
		if(_key == juce::KeyPress::upKey || _key == juce::KeyPress::downKey)
		{
			showTrack((m_track + (_key == juce::KeyPress::upKey ? 15 : 1)) % 16);
			return true;
		}
		// Escape closes the topmost of what is open: a list or the menu, then a focus or the machine list, then ASSIGN
		// armed, then the steps in edit. With nothing open it goes on to the host
		if(_key == juce::KeyPress::escapeKey)
		{
			if(m_selector.open || m_menu)
				m_selector.open = m_menu = false;
			else if(m_page == Page::Track && (m_trackPage.section() >= 0 || m_trackPage.machinesShown()))
			{
				m_trackPage.show(-1, 0);
				m_trackPage.showMachines(false);
			}
			else if(m_page == Page::Pattern && m_pattern.list() != PatternPage::List::Shut)
				m_pattern.shutList();
			else if(m_page == Page::Mix && m_mix.focus() != MixPage::NoFocus)
				m_mix.show(MixPage::NoFocus);
			else if(m_assign >= 0)
				m_assign = -1;
			else if(!m_chosen.empty())
				m_chosen.clear();
			else
				return false;
			pageChanged();
			return true;
		}
		return false;
	}

	void Editor::mouseWheelMove(const juce::MouseEvent& _e, const juce::MouseWheelDetails& _wheel)
	{
		// The tempo, a beat a minute a notch, while HOST is off
		if(barBox(Bar::Tempo).contains(toMm(_e.position)))
		{
			if(!hostTempo() && _wheel.deltaY != 0)
			{
				const float bpm = std::round(m_tempo->convertFrom0to1(m_tempo->getValue()))
					+ (_wheel.deltaY > 0 ? 1.0f : -1.0f);
				setNormalised(*m_tempo, m_tempo->convertTo0to1(bpm));
			}
			return;
		}
		// What takes the wheel under the pointer: a notch up or down
		if(_wheel.deltaY != 0 && m_press.hit < 0)
			if(const int under = hitAt(toMm(_e.position)); under >= 0 && m_hits[static_cast<size_t>(under)].wheel)
			{
				const auto wheel = m_hits[static_cast<size_t>(under)].wheel;
				wheel(_wheel.deltaY > 0 ? 1 : -1);
				if(layoutKey() != m_key)
					layout();
				repaint();
				return;
			}
		// On the Track and Mix pages a value under the pointer steps, a list by a word, a number by a 127th of its
		// range, a notch one host gesture or a Lock of the steps in edit
		if((m_page == Page::Track || m_page == Page::Mix) && _wheel.deltaY != 0 && m_press.hit < 0)
		{
			const auto page = toMm(_e.position) - juce::Point<float>(PageDX, PageDY);
			for(auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
			{
				if(it->unit || !it->r.contains(page))
					continue;
				if(it->cell < 0)
					return;
				const auto& cell = m_cells[static_cast<size_t>(it->cell)];
				if(!cell.parameter || cell.off || sectionOff(cell.section))
					return;
				m_press = {};
				cellDown(cell);
				const int up = _wheel.deltaY > 0 ? 1 : -1;
				const auto [low, high] = cellRange(cell);
				cellSet(cell, cell.isList()
					? cell.normalisedOf(juce::jlimit(0, cell.count() - 1, cell.indexOf(m_press.value) + up))
					: juce::jlimit(low, high, m_press.value + static_cast<float>(up) / 127));
				return;
			}
			return;
		}
		// The Library's rows, two a notch, the pointer over them
		if(m_page != Page::Browse || !m_browse.rowsArea().contains(_e.position.toInt()))
			return;
		// Only the scroll moves where nothing else waits for the next frame's layout: the rows as they were, and only
		// they drawn again
		const bool scrollOnly = layoutKey() == m_key;
		m_browse.scroll(_wheel.deltaY < 0 ? 2 : -2, scrollOnly);
		layout();
		if(scrollOnly)
			repaint(m_browse.rowsArea());
		else
			repaint();
	}

	// ---- a cell's gestures: a horizontal drag, a click, a double-click ----

	void Editor::cellDown(const Cell& _cell)
	{
		// PITCH over a TUNE away from its reference (ticket 39): NOTE takes the pitch shown and TUNE its reference, or
		// what is left of a semitone (tuneTo), the sound unchanged, before the gesture moves NOTE alone; a pitch past
		// the machine's bound, which it plays at the bound, the bound and TUNE its reference
		if(_cell.format == Cell::Format::Pitch && !lockEdit() && _cell.parameter && _cell.tune)
		{
			auto* note = _cell.parameter;
			auto* tune = _cell.tune;
			const int n = juce::roundToInt(note->convertFrom0to1(note->getValue())), shown = _cell.noteOf(n);
			if(shown != n + _cell.shift)
				setNormalised(*tune, tune->convertTo0to1(static_cast<float>(_cell.tuneReference)));
			else if(_cell.shift != 0)
				setNormalised(*tune, tune->convertTo0to1(static_cast<float>(_cell.tuneTo)));
			if(shown != n)
				setNormalised(*note, note->convertTo0to1(static_cast<float>(shown)));
			m_cells[static_cast<size_t>(&_cell - m_cells.data())].shift = 0;
		}
		float lock = 0;
		m_press.value = lockOf(_cell, lock) ? lock : _cell.normalised();
		if(m_press.value < 0)
			m_press.value = 0;
	}

	void Editor::cellDrag(const Cell& _cell, const juce::Point<float> _delta, const bool _fine)
	{
		if(!_cell.parameter || _cell.off || sectionOff(_cell.section))
			return;
		if(_cell.look == Cell::Look::Fader)
		{
			m_press.value = juce::jlimit(0.0f, 1.0f, m_press.value - _delta.y / _cell.h);
			cellSet(_cell, m_press.value);
			return;
		}
		if(_cell.look == Cell::Look::Level)
		{
			m_press.value = juce::jlimit(0.0f, 1.0f, m_press.value + _delta.x / _cell.w * (_fine ? 0.1f : 1.0f));
			cellSet(_cell, m_press.value);
			return;
		}
		// Up and right raise, down and left lower: the gesture's longer way so far moves it, so that a drag along one
		// way that strays across the other does not undo itself
		const auto gone = m_press.last - m_press.down;
		const float move = std::abs(gone.x) >= std::abs(gone.y) ? _delta.x : -_delta.y;
		if(_cell.isList())
		{
			m_press.accumulated += move * (_fine ? 0.25f : 1.0f);
			const int n = static_cast<int>(m_press.accumulated / 4);
			if(!n)
				return;
			m_press.accumulated -= static_cast<float>(n) * 4;
			const int count = _cell.count();
			const int index = juce::jlimit(0, count - 1, _cell.indexOf(m_press.value) + n);
			m_press.value = _cell.normalisedOf(index);
			cellSet(_cell, m_press.value);
			return;
		}
		// The cell's width for the whole range (40 mm for a small one, 60 for an encoder, the v25 mockup's 240 px for a
		// tile's value), ten times that with Shift
		const bool v25Value = _cell.look == Cell::Look::Value || _cell.look == Cell::Look::Tick
			|| _cell.look == Cell::Look::Line;
		const float width = _cell.look == Cell::Look::Small ? 40 : v25Value ? v25(240)
			: _cell.look == Cell::Look::Encoder || _cell.look == Cell::Look::Thin || _cell.look == Cell::Look::Row ? 60
			: std::max(_cell.w - 4, 20.0f);
		const auto [low, high] = cellRange(_cell);
		m_press.value = juce::jlimit(low, high, m_press.value + move / width * (_fine ? 0.1f : 1.0f));
		cellSet(_cell, m_press.value);
	}

	std::pair<float, float> Editor::cellRange(const Cell& _cell)
	{
		// PITCH stops at the machine's bound (ticket 39: SOPHIE's and VINTAGE's 24 semitones about C4)
		if(_cell.format != Cell::Format::Pitch || !_cell.bound)
			return {0.0f, 1.0f};
		const auto* p = _cell.parameter;
		return {p->convertTo0to1(static_cast<float>(60 - _cell.bound)),
			p->convertTo0to1(static_cast<float>(60 + _cell.bound))};
	}

	void Editor::cellUp(const Cell& _cell)
	{
		auto* p = _cell.parameter;
		if(!m_press.moved && p && !_cell.off && !sectionOff(_cell.section))
		{
			const int count = _cell.count();
			// Where drawCell writes the cell's name (x, baseline, size) and starts its value, for the looks whose list
			// takes the cell's place; the others open theirs at their area's top left
			const auto area = _cell.area();
			float x = area.getX() + 2, y = area.getY(), nameX = 0, nameBase = 0;
			int namePx = 12;
			const bool inPlace = _cell.look == Cell::Look::Thin || _cell.look == Cell::Look::Row;
			if(_cell.look == Cell::Look::Thin && _cell.icon != Icon::None)
			{
				x = _cell.x + 58.0f / 3;
				nameX = _cell.x + 20;
				nameBase = _cell.y + 16.0f / 3;
				namePx = 14;
			}
			else if(_cell.look == Cell::Look::Thin)
			{
				x = nameX = _cell.x;
				nameBase = _cell.y + 4;
			}
			else if(_cell.look == Cell::Look::Row)
			{
				x = nameX = _cell.x + 44.0f / 3;
				nameBase = _cell.y + 14.0f / 3;
			}
			// The v25 Track page's: under the word, where drawCell writes it
			else if(_cell.look == Cell::Look::Value || _cell.look == Cell::Look::Choice
				|| _cell.look == Cell::Look::Kind)
			{
				const float px = static_cast<float>(_cell.px);
				x = _cell.look == Cell::Look::Value ? _cell.x + v25(6) : _cell.look == Cell::Look::Kind ? _cell.x
					: _cell.x + Painter::widthV25(_cell.name, px) + choiceGap(px);
				y = area.getBottom();
			}
			if(_cell.format == Cell::Format::Chokes)
			{
				openSelector(x, y, [] { juce::StringArray t; for(int i = 1; i <= 16; ++i) t.add("T" + juce::String(i)); return t; }(),
					[p](const int _i) { return (juce::roundToInt(p->convertFrom0to1(p->getValue())) >> _i) & 1; },
					[this, p](const int _i)
					{
						const int bits = juce::roundToInt(p->convertFrom0to1(p->getValue())) ^ (1 << _i);
						setNormalised(*p, p->convertTo0to1(static_cast<float>(bits)));
					},
					[this](const int _i) { return _i == m_track; }, true);
				if(inPlace)
					selectInPlace(_cell.name, nameX, nameBase, namePx, area);
			}
			else if(p == trackParameter("machine"))
			{
				m_browse.showMachine(_cell.index());
				showPage(Page::Browse);
			}
			else if(_cell.isList() && count > 2 && _cell.look != Cell::Look::Segments
				&& _cell.look != Cell::Look::Button)
			{
				const Cell cell = _cell;
				juce::StringArray items;
				for(int i = 0; i < count; ++i)
					items.add(cell.valueText(cell.normalisedOf(i)));
				openSelector(x, y, items, [this, cell](const int _i)
				{
					float v = cell.normalised();
					lockOf(cell, v);
					return cell.indexOf(v) == _i;
				}, [this, cell](const int _i)
				{
					const float v = cell.normalisedOf(_i);
					if(lockEdit() && lockable(cell))
						cellSet(cell, v);
					else
						setNormalised(*cell.parameter, v);
				});
				if(inPlace)
					selectInPlace(_cell.name, nameX, nameBase, namePx, area);
			}
			// Segments of more than two (an LFO's shapes): the one clicked
			else if(_cell.look == Cell::Look::Segments && count > 2)
			{
				const int at = static_cast<int>((m_press.down.x - _cell.x) / (_cell.w / static_cast<float>(count)));
				cellSet(_cell, _cell.normalisedOf(juce::jlimit(0, count - 1, at)));
			}
			else if(_cell.isList() || _cell.look == Cell::Look::Button || _cell.look == Cell::Look::Segments)
			{
				const int next = (_cell.indexOf(m_press.value) + 1) % count;
				cellSet(_cell, _cell.normalisedOf(next));
			}
		}
		if(m_press.gesture)
		{
			p->endChangeGesture();
			m_press.gesture = false;
		}
	}

	bool Editor::lockable(const Cell& _cell) const
	{
		if(!_cell.parameter || m_page != Page::Track)
			return false;
		// What the Processor plays a Lock of: REPEAT GAP's, the machine's or the Out's would be dropped
		return m_processor.locks().lockable(_cell.parameter->getParameterIndex(), m_track);
	}

	void Editor::cellSet(const Cell& _cell, const float _normalised)
	{
		auto* p = _cell.parameter;
		if(!p)
			return;
		if(lockEdit() && lockable(_cell))
		{
			const auto index = static_cast<uint16_t>(p->getParameterIndex());
			const float plain = p->convertFrom0to1(_normalised);
			const std::set<int> steps = lockSteps();
			editPattern([&](Pattern& _p)
			{
				for(const int s : steps)
					_p.setLock(m_track, s, index, plain);
			});
			repaint(toPx(_cell.area().expanded(0.5f)));
			return;
		}
		if(m_press.hit >= 0 && m_press.hit < static_cast<int>(m_hits.size())
			&& m_hits[static_cast<size_t>(m_press.hit)].cell >= 0)
		{
			if(!m_press.gesture)
			{
				p->beginChangeGesture();
				m_press.gesture = true;
			}
			p->setValueNotifyingHost(_normalised);
		}
		else
			setNormalised(*p, _normalised);
		wakeMaster(*p);
		repaint(toPx(_cell.area().expanded(0.5f)));
	}

	void Editor::wakeMaster(const juce::RangedAudioParameter& _p)
	{
		static const juce::StringArray woken{"master_threshold", "master_ratio", "master_attack", "master_release",
			"master_makeup", "master_mix", "master_filter", "master_drive"};
		auto* on = m_processor.parameter("master_on");
		if(on && on->getValue() < 0.5f && woken.contains(_p.getParameterID()))
			setNormalised(*on, 1);
	}

	// One host gesture
	void Editor::setNormalised(juce::RangedAudioParameter& _p, const float _value)
	{
		_p.beginChangeGesture();
		_p.setValueNotifyingHost(_value);
		_p.endChangeGesture();
	}

	bool Editor::lockOf(const Cell& _cell, float& _normalised) const
	{
		if(!lockEdit() || !lockable(_cell))
			return false;
		const int first = *lockSteps().begin();
		const auto& step = pattern().step(m_track, first);
		const auto* locks = pattern().locks(m_track, first);
		const auto index = static_cast<uint16_t>(_cell.parameter->getParameterIndex());
		for(int i = 0; locks && i < step.lockCount; ++i)
			if(locks[i].parameter == index)
			{
				_normalised = _cell.parameter->convertTo0to1(locks[i].value);
				return true;
			}
		return false;
	}

	void Editor::removeLocks(const Cell& _cell)
	{
		const auto index = static_cast<uint16_t>(_cell.parameter->getParameterIndex());
		const std::set<int> steps = lockSteps();
		editPattern([&](Pattern& _p)
		{
			for(const int s : steps)
				_p.removeLock(m_track, s, index);
		});
	}

	// ---- values ----

	juce::RangedAudioParameter* Editor::trackParameter(const juce::String& _suffix, const int _track) const
	{
		const int t = _track < 0 ? m_track : _track;
		auto* p = m_processor.parameter(juce::String::formatted("t%02d_", t + 1) + _suffix);
		jassert(p);
		return p;
	}

	int Editor::choiceOf(const juce::String& _id) const
	{
		const auto* p = m_processor.parameter(_id);
		return p ? choiceOf(*p) : 0;
	}

	const Machine& Editor::trackMachine(const int _track) const
	{
		const auto& machines = m_processor.machines();
		const int choice = choiceOf(*m_keyChoices[static_cast<size_t>(_track)].machine);
		return machines[static_cast<size_t>(juce::jlimit(0, static_cast<int>(machines.size()) - 1, choice))];
	}

	float Editor::valueOf(const juce::String& _id) const
	{
		const auto* p = m_processor.parameter(_id);
		return p ? p->getValue() : 0;
	}

	juce::String Editor::machineName(const int _track) const
	{
		const auto* p = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine", _track));
		return p ? p->getCurrentChoiceName().toUpperCase() : juce::String();
	}

	int Editor::trackGrain(const int _track) const
	{
		return samplerPage(_track).grain;
	}

	vintage::SamplerPage Editor::samplerPage(const int _track) const
	{
		const auto at = [&](const char* _id)
		{
			const auto* p = trackParameter(_id, _track);
			return p ? juce::roundToInt(p->convertFrom0to1(p->getValue())) : 0;
		};
		const auto* sample = m_processor.trackSample(_track);
		const auto frames = sample && sample->source
			? static_cast<uint32_t>(std::min<size_t>(sample->source->size(), Sample::MaxSourceLength)) : 0u;
		return {at("m9"), at("m3"), at("m4"), Dt2Player::sliceCount(&m_processor.slices(_track), frames)};
	}

	juce::String Editor::lockName(const juce::RangedAudioParameter& _parameter) const
	{
		const auto& target = m_processor.lockTarget(_parameter.getParameterIndex());
		if(target.kind == Processor::LockKind::Machine)
			if(const char* name = names::control(trackMachine(target.track), target.a, samplerPage(target.track)))
				return name;
		return _parameter.getName(32).fromFirstOccurrenceOf(" ", false, false).toUpperCase();
	}

	bool Editor::sectionOff(const juce::String& _section) const
	{
		if(_section == "d1" || _section == "d2")
			return choiceOf(trackParameter(_section == "d1" ? "drv1_type" : "drv2_type")->getParameterID()) == 0;
		if(_section == "l1" || _section == "l2")
			return choiceOf(trackParameter(_section == "l1" ? "lfo1_target" : "lfo2_target")->getParameterID()) == 0;
		// The Amp block's envelope, while AMP is off
		if(_section == "ae")
			return trackParameter("amp_on")->getValue() < 0.5f;
		// The filter's envelope, while ENV AMT is 0
		if(_section == "fe")
		{
			const auto* d = trackParameter("fenv_depth");
			return juce::roundToInt(d->convertFrom0to1(d->getValue())) == 0;
		}
		// The sample layer's values, while LAYER is off
		if(_section == "le")
			return trackParameter("layer_on")->getValue() < 0.5f;
		return false;
	}

	// ---- the sequencer: the pattern playing, edited on the message thread's copy ----

	const Pattern& Editor::pattern() const
	{
		return m_processor.sequencer().pattern(m_processor.currentPattern());
	}

	void Editor::editPattern(const std::function<void(Pattern&)>& _edit)
	{
		const int current = m_processor.currentPattern();
		m_processor.editSequencer([&](Sequencer& _s) { _edit(_s.editPattern(current)); });
		// Detail draws its lanes as the pattern has them at once, a drag's edits too, before the release lays it out
		if(m_page == Page::Seq)
			m_seq.refreshLines();
		repaint();
	}

	std::set<int> Editor::lockSteps() const
	{
		std::set<int> steps;
		for(auto it = m_chosen.lower_bound(m_track * SeqSteps); it != m_chosen.end() && *it < (m_track + 1) * SeqSteps;
			++it)
			steps.insert(*it - m_track * SeqSteps);
		return steps;
	}

	std::vector<std::pair<int, int>> Editor::chosenSteps() const
	{
		std::vector<std::pair<int, int>> steps;
		for(const int s : m_chosen)
			steps.emplace_back(s / SeqSteps, s % SeqSteps);
		return steps;
	}

	void Editor::openTrack(const int _track)
	{
		showTrack(_track);
		showPage(Page::Track);
	}

	void Editor::toggleTrig(const int _track, const int _step)
	{
		// A trig set has the highest velocity (t-ui-spec, direct trig editing)
		editPattern([&](Pattern& _p) { _p.setTrig(_track, _step, !_p.step(_track, _step).trig, 127); });
	}

	int Editor::trackLength(const int _track) const
	{
		return pattern().trackLength[static_cast<size_t>(_track)];
	}

	void Editor::openSelector(const float _x, const float _y, const juce::StringArray& _items,
		std::function<bool(int)> _current, std::function<void(int)> _choose, std::function<bool(int)> _disabled,
		const bool _stays, std::vector<juce::Colour> _swatches)
	{
		m_selector = {true, _items, std::move(_current), std::move(_choose), std::move(_disabled), _x, _y, _stays,
			std::move(_swatches)};
		layout();
		repaint();
	}

	void Editor::selectInPlace(const juce::String& _title, const float _x, const float _baseline, const int _px,
		const juce::Rectangle<float> _area)
	{
		m_selector.y = _baseline;
		m_selector.cell = _area;
		m_selector.title = _title;
		m_selector.titleX = _x;
		m_selector.titlePx = _px;
		layout();	// the entries' areas under the title
		repaint();
	}

	void Editor::chooseColour(const int _track, const float _x, const float _y)
	{
		static_assert(Processor::TrackColours == 10, "trackColourNames and trackHue name ten");
		std::vector<juce::Colour> swatches;
		for(int i = 0; i < Processor::TrackColours; ++i)
			swatches.push_back(trackHue(i).c[0]);
		openSelector(_x, _y, trackColourNames(), [this, _track](const int _i) { return m_processor.trackColour(_track) == _i; },
			[this, _track](const int _i)
			{
				m_processor.setTrackColour(_track, _i);
				repaint();
			}, {}, false, std::move(swatches));
	}

	// ---- samples ----

	bool Editor::isInterestedInFileDrag(const juce::StringArray& _files)
	{
		for(const auto& f : _files)
			if(isSampleFile(f) || (m_page == Page::Track && isSoundDump(f))
				|| (m_page == Page::Browse && juce::File(f).isDirectory()))
				return true;
		return false;
	}

	void Editor::filesDropped(const juce::StringArray& _files, const int _x, const int _y)
	{
		// A folder on Browse is ADD FOLDER (ticket 20): it joins the Locker linked, a flash image in it gives FACTORY
		if(m_page == Page::Browse)
		{
			bool folders = false;
			for(const auto& f : _files)
				if(juce::File(f).isDirectory())
				{
					startLocker(juce::File(f), false);
					folders = true;
					break;
				}
			if(folders)
				return;
		}
		juce::String file;
		for(const auto& f : _files)
			if(isSampleFile(f) || isSoundDump(f))
			{
				file = f;
				break;
			}
		if(file.isEmpty())
			return;
		const auto mm = toMm({static_cast<float>(_x), static_cast<float>(_y)});
		// On the SAMPLE LAYER block, the layer's own
		const bool onLayer = m_page == Page::Track && m_trackPage.layerBlockArea().contains(_x, _y);
		if(isSoundDump(file))
		{
			if(onLayer)
				importRytmSound(m_track, juce::File(file));
			else
				toast("A Rytm sound goes on the layer's row or its detail", true);
			return;
		}
		// On the Library: on a pad, its Track's; elsewhere the Track selected's, the Locker then showing IN THIS SET
		if(m_page == Page::Browse)
		{
			const int k = screen::padAt(mm - juce::Point<float>(PageDX, PageDY));
			loadSample(k >= 0 ? k : m_track, juce::File(file));
			return;
		}
		// On a Track's name or PLAY, that Track's
		if(const int k = trackAt(mm); k >= 0 && mm.y < StepTop)
		{
			loadSample(k, juce::File(file));
			return;
		}
		if(m_page == Page::Track
			&& m_trackPage.voiceDropBox().contains(mm - juce::Point<float>(PageDX, PageDY)))
			loadSample(m_track, juce::File(file));
		else if(onLayer)
			loadSample(Processor::layerSlot(m_track), juce::File(file));
	}

	void Editor::loadSample(const int _track, const juce::File& _file)
	{
		juce::String error;
		if(!m_processor.loadSample(_track, _file, error))
		{
			toast(error, true);
			return;
		}
		sampleLoaded(_track);
	}

	// A sample of a source by its file, a factory one or one of the set by its fingerprint
	void Editor::loadSample(const int _track, const SampleLibrary::Entry& _entry)
	{
		if(_entry.folder >= 0)
		{
			loadSample(_track, _entry.file);
			return;
		}
		juce::String error;
		if(!m_processor.loadLibrarySample(_track, _entry.fingerprint, error))
		{
			toast(error, true);
			return;
		}
		sampleLoaded(_track);
	}

	void Editor::pickSample(const int _step, const int _line)
	{
		// Browse on the Locker's samples, unless it lists samples already (SAMPLES BY TYPE)
		m_browse.showSamples();
		// Before showPage, which keeps it on Browse: one layout
		m_pickStep = _step;
		m_pickLine = _line;
		m_pickPattern = m_processor.currentPattern();
		showPage(Page::Browse);
	}

	bool Editor::lockEntry(const int _pattern, const int _step, const SampleLibrary::Entry& _entry, const bool _layer)
	{
		if(!m_processor.lockSample(_pattern, m_track, _step, _entry.fingerprint, _entry.name, _layer))
		{
			toast(_entry.name + " has no fingerprint to lock", true);
			return false;
		}
		toast("Step " + juce::String(_step + 1) + (_layer ? "'s layer plays " : " plays ") + _entry.name);
		return true;
	}

	void Editor::lockDropped(const int _step, const SampleLibrary::Entry& _entry)
	{
		// The Sampler's sample on a Sampler Track, else its layer's
		lockEntry(m_processor.currentPattern(), _step, _entry, !(trackMachine(m_track) == Sampler));
	}

	void Editor::putSample(const SampleLibrary::Entry& _entry)
	{
		if(m_pickStep >= 0)
			lockPicked(_entry);
		else if(m_pickLayer)
			layerPicked(_entry);
		else
			loadSample(m_track, _entry);
	}

	void Editor::dropSample(const int _track, const SampleLibrary::Entry& _entry)
	{
		// On a step's strip, a Lock of it there (ticket 08; none beside the Library); on a Track's pad or keys, its
		// sample, which gives up choosing the layer's (a Rytm sound imported)
		if(m_page != Page::Browse && onStrip(unitOf(m_press.last)))
			lockDropped(m_stepPage * 16 + _track, _entry);
		else
		{
			m_pickLayer = false;
			loadSample(_track, _entry);
		}
	}

	void Editor::lockPicked(const SampleLibrary::Entry& _entry)
	{
		// The pattern whose lane was clicked, though another plays since
		const int step = m_pickStep;
		if(!lockEntry(m_pickPattern, step, _entry, m_pickLine == SampleLayerLock))
			return;
		m_seq.showStep(step);
		showPage(Page::Seq);
	}

	void Editor::importRytmSound(const int _track, const juce::File& _file)
	{
		juce::MemoryBlock data;
		if(_file.getSize() > 4096 || !_file.loadFileAsData(data))
		{
			toast(_file.getFileName() + " is not a Rytm sound", true);
			return;
		}
		std::string error;
		const auto sound = rytm::readSound(static_cast<const uint8_t*>(data.getData()), data.getSize(), error);
		if(!sound)
		{
			toast(_file.getFileName() + ": " + juce::String(error), true);
			return;
		}
		const juce::String name = sound->name.empty() ? _file.getFileNameWithoutExtension() : juce::String(sound->name);
		if(!sound->sample)
		{
			toast("Rytm sound " + name + " plays no sample", true);
			return;
		}
		const auto values = parameters::valuesOf(rytm::layerOf(*sound));
		for(size_t i = 0; i < values.size(); ++i)
			if(auto* p = trackParameter(parameters::layerSpecs[i].id, _track))
				setNormalised(*p, p->convertTo0to1(static_cast<float>(values[i])));
		// Without LOOP it ends as the Rytm's
		m_processor.setRytmEnd(_track, true);
		// Its sample from the Locker: the dump holds the +Drive's slot alone
		m_browse.showSamples();
		showTrack(_track);
		showPage(Page::Browse);
		m_pickLayer = true;
		toast("Rytm sound " + name + " on Track " + juce::String(_track + 1)
			+ "'s layer: choose its sample (+Drive slot " + juce::String(sound->sample) + ")");
		layout();
		repaint();
	}

	void Editor::layerPicked(const SampleLibrary::Entry& _entry)
	{
		m_pickLayer = false;
		loadSample(Processor::layerSlot(m_track), _entry);
		// The sample loaded ends as the Rytm sound imported says, not as another sample loaded would (sampleLoaded)
		m_processor.setRytmEnd(m_track, true);
		showPage(Page::Track);
	}

	void Editor::sampleLoaded(const int _track)
	{
		// A sample loaded puts the Track on the Sampler; a layer's leaves the machine as it is, and ends as the DT2's
		// (a Rytm sound imported gives its own end again, layerPicked)
		const bool layer = Processor::isLayerSlot(_track);
		if(layer)
			m_processor.setRytmEnd(Processor::trackOfSlot(_track), false);
		else
		{
			auto* machine = trackParameter("machine", _track);
			const float sampler = machine->convertTo0to1(static_cast<float>(m_processor.samplerChoice()));
			if(machine->getValue() != sampler)
				setNormalised(*machine, sampler);
		}
		layout();
		repaint();
	}

	void Editor::chooseSample(const int _track)
	{
		// The layer's LOAD takes a Rytm sound's dump too (ticket 21 of the v2 map)
		const bool layer = Processor::isLayerSlot(_track);
		m_chooser = std::make_unique<juce::FileChooser>(layer ? "Load a sample, or a Rytm sound" : "Load a sample",
			juce::File(), layer ? "*.wav;*.aif;*.aiff;*.flac;*.syx" : "*.wav;*.aif;*.aiff;*.flac");
		juce::Component::SafePointer<Editor> self(this);
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
			[self, _track, layer](const juce::FileChooser& _c)
			{
				if(!self || !_c.getResult().existsAsFile())
					return;
				if(layer && isSoundDump(_c.getResult().getFullPathName()))
					self->importRytmSound(Processor::trackOfSlot(_track), _c.getResult());
				else
					self->loadSample(_track, _c.getResult());
			});
	}

	void Editor::chooseFolder(const bool _copy)
	{
		m_chooser = std::make_unique<juce::FileChooser>(_copy ? "Import a pack into the Locker: its samples are copied"
			: "Add a folder to the Locker: linked where it lies, nothing copied");
		juce::Component::SafePointer<Editor> self(this);
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
			[self, _copy](const juce::FileChooser& _c)
			{
				if(self && _c.getResult().isDirectory())
					self->startLocker(_c.getResult(), _copy);
			});
	}

	void Editor::startLocker(const juce::File& _folder, const bool _copy)
	{
		if(!m_processor.addToLocker(_folder, _copy))
		{
			toast(m_processor.importing() ? "The Locker reads a folder: wait for its end"
				: _folder.getFileName() + " cannot be read", true);
			return;
		}
		m_browse.showLocker();
		toast((_copy ? "Importing " : "Reading ") + _folder.getFileName());
		layout();
		repaint();
	}

	// What a walk found: its samples, those the Locker had, those copied; a factory bank; the files not read
	juce::String Editor::lockerSummary() const
	{
		const auto& r = m_processor.lastImport();
		if(r.error.isNotEmpty())
			return r.error;
		juce::StringArray parts;
		parts.add(r.audio == 0 ? juce::String("no sample") : juce::String(r.audio) + (r.audio == 1 ? " sample" : " samples")
			+ (r.known > 0 ? ", " + juce::String(r.known) + " already in the Locker" : juce::String())
			+ (r.copy != juce::File() ? ", " + juce::String(r.copied) + " copied" : juce::String())
			+ (r.left > 0 ? ", " + juce::String(r.left) + " left out (too large or too many)" : juce::String()));
		if(r.image.isNotEmpty())
			parts.add("factory bank from " + r.image + ", in the Locker at next load");
		else if(r.refused > 0)
			parts.add("no factory bank among " + juce::String(r.refused) + " image-sized files");
		if(!r.kitSlots.empty())
			parts.add(juce::String(static_cast<int>(r.kitSlots.size())) + (r.kitSlots.size() == 1 ? " kit" : " kits")
				+ " in the Kits from Slot " + juce::String(r.kitSlots.front() + 1));
		if(r.unread > 0)
			parts.add(juce::String(r.unread) + " files not read");
		// What was not taken: the first line, the rest counted (the log holds them all)
		if(!r.notTaken.isEmpty())
			parts.add("not taken: " + r.notTaken[0] + (r.notTaken.size() > 1
				? " (and " + juce::String(r.notTaken.size() - 1) + " more)" : juce::String()));
		return r.folder.getFileName() + ": " + parts.joinIntoString("; ");
	}

	void Editor::startRename(const juce::String& _text, std::function<void(const juce::String&)> _done)
	{
		m_renameDone = std::move(_done);
		m_rename.setText(_text, false);
		m_rename.setVisible(true);
		m_rename.grabKeyboardFocus();
		m_rename.selectAll();
	}

	void Editor::endRename(const bool _keep)
	{
		// Taken first: hiding the field takes its focus, which calls this again
		auto done = std::move(m_renameDone);
		m_renameDone = nullptr;
		if(!done)
			return;
		const auto text = m_rename.getText().trim();
		m_rename.setVisible(false);
		resized();		// the field back where Browse's RENAME opens it (Kits' moves it over the Kit's name)
		if(_keep && text.isNotEmpty())
			done(text);
		repaint();
	}

	void Editor::toast(const juce::String& _text, const bool _error)
	{
		m_toast = _text;
		m_toastError = _error;
		m_toastUntil = juce::Time::getMillisecondCounterHiRes() + 2200;
		repaint(toPx({ScreenX, ToastBase - 6, ScreenW, 9}));
	}

	void Editor::saveTrackSound()
	{
		const int track = m_track;
		// Deleted by the modal manager after its callback, which reads the name first
		auto* window = new juce::AlertWindow("Save Track " + juce::String(track + 1) + "'s sound", {},
			juce::MessageBoxIconType::NoIcon, this);
		window->addTextEditor("name", machineName(track));
		window->getTextEditor("name")->setInputRestrictions(24);
		window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
		window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
		juce::Component::SafePointer<Editor> self(this);
		window->enterModalState(true, juce::ModalCallbackFunction::create([self, window, track](const int _result)
		{
			const auto name = window->getTextEditorContents("name").trim();
			if(!self || _result != 1 || name.isEmpty())
				return;
			const auto file = self->m_processor.saveTrackSound(track, name);
			const bool saved = file.existsAsFile();
			self->toast(saved ? "Saved the sound " + name : "The sound could not be written", !saved);
			self->layout();
			self->repaint();
		}), true);
	}

	void Editor::loadTrackSound(const int _track, const juce::File& _file)
	{
		if(!m_processor.loadTrackSound(_track, _file))
		{
			toast(_file.getFileNameWithoutExtension() + " could not be read", true);
			return;
		}
		layout();
		repaint();
	}

	void Editor::exportPatternMidi(const int _pattern)
	{
		const auto name = "Pattern " + screen::patternName(_pattern) + ".mid";
		m_chooser = std::make_unique<juce::FileChooser>("Export the pattern as MIDI",
			juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(name), "*.mid");
		m_chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
			| juce::FileBrowserComponent::warnAboutOverwriting, [this, _pattern](const juce::FileChooser& _c)
			{
				const auto file = _c.getResult();
				if(file == juce::File())
					return;
				const auto mid = file.withFileExtension("mid");
				const bool written = m_processor.exportPatternMidi(_pattern, mid);
				toast(written ? "Exported " + mid.getFileName() : "Could not write " + mid.getFileName(), !written);
			});
	}

	void Editor::chooseFile(const juce::String& _title, const juce::String& _pattern, const bool _save,
		std::function<void(const juce::File&)> _then)
	{
		if(chooseFileForTests)
		{
			if(const auto file = chooseFileForTests(_title); file != juce::File())
				_then(file);
			return;
		}
		m_chooser = std::make_unique<juce::FileChooser>(_title, juce::File(), _pattern);
		juce::Component::SafePointer<Editor> self(this);
		const int flags = juce::FileBrowserComponent::canSelectFiles | (_save
			? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
			: juce::FileBrowserComponent::openMode);
		m_chooser->launchAsync(flags, [self, then = std::move(_then)](const juce::FileChooser& _c)
		{
			if(self && _c.getResult() != juce::File())
			{
				then(_c.getResult());
				self->repaint();
			}
		});
	}
}
