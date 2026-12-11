#pragma once

#include <vector>

#include "edDrumsEditorPageHost.h"
#include "edDrumsSampleLibrary.h"

// The Browse page (ticket 07 of .scratch/lockstep-redesign, mockup concepts/v17-browse.html): the libraries (Kits,
// Track sounds, the Locker, Machines, samples by type) as lists, or an entry's detail
namespace elektron::drums
{
	struct Sample;

	class BrowsePage final : public ScreenPage
	{
	public:
		// Ticket 20: ADD FOLDER, a sample's TYPE, IMPORT PACK, a detail's RENAME, its REMOVE SOURCE or KEEP IN LOCKER,
		// its PUT ON TRACK
		enum class Button { AddFolder, Type, ImportPack, Rename, Remove, Load };

		explicit BrowsePage(PageHost& _host) : m_host(_host) {}

		// A library's word (0 Kits, 1 Track sounds, 2 Locker, 3 Machines, 4 Samples by type) shown on its rows. The
		// rows again, as another page leaves it; Machines on machine _machine, as its cell opens it; the Locker's
		// samples, as a step's sample Lock or a layer's sample asks (a list of samples kept); the Locker on ALL, a
		// folder read. The state alone, the host lays out
		void show(int _tree);
		void close() { m_detail = false; }
		void showMachine(int _machine);
		void showSamples();
		void showLocker();
		// SEARCH's text; the wheel's rows (_rowsOnly: the next layout keeps the rows built)
		void search(const juce::String& _text);
		void scroll(int _rows, bool _rowsOnly);
		// The entry whose row's click opened its detail, given once: a second press there puts it on the Track shown
		int takeOpener();
		void putOpened(int _entry);

		int tree() const { return m_tree; }
		bool detail() const { return m_detail; }
		int item() const { return m_item; }
		bool listenWhileChoosing() const { return m_listenChoosing; }
		// Whether it lists samples (the Locker, by type); whether SEARCH shows
		bool samples() const { return m_tree == 2 || m_tree == 4; }
		bool searches() const { return (samples() || m_tree == 1) && !m_detail; }
		// The name of the entry a row's drag carries, empty for none
		juce::String dragged() const;
		// The machines to render first (ticket 08): the one opened, the rows shown, then the rest
		std::vector<int> machinesWanted() const;

		// What of its state the layout depends on (the editor's layoutKey); what of the libraries its rows show, while
		// it shows; its cells and areas, its drawing
		juce::String key() const override;
		juce::String contentKey() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// A library's word, a row of the list shown and its play triangle (the large play in a detail), every row
		// shown (which the wheel repaints), a column's title, LISTEN WHILE CHOOSING, "all"; a button, a category of the
		// list (0 all, then the Locker's sources, factory, in this set); Machines' filters (ticket 35): a family
		// (0 all, then the families), a source (0 all, 1 synthesis, 2 samples). Empty where not shown
		juce::Rectangle<int> treeArea(int _tree) const;
		juce::Rectangle<int> rowArea(int _row) const;
		juce::Rectangle<int> rowsArea() const;
		juce::Rectangle<int> playArea(int _row) const;
		juce::Rectangle<int> sortArea(int _column) const;
		juce::Rectangle<int> listenArea() const;
		juce::Rectangle<int> backArea() const;
		juce::Rectangle<int> buttonArea(Button _button) const;
		juce::Rectangle<int> segmentArea(int _segment) const;
		juce::Rectangle<int> machineFamilyArea(int _chip) const;
		juce::Rectangle<int> machineSourceArea(int _chip) const;
		// The header's Track: where a load goes, a click choosing another (empty in Kits, which loads no Track)
		juce::Rectangle<int> targetArea() const;
		int segments() const { return filters().size(); }
		// The list's length; its entries in the order shown; the machines listed, indices in machines()
		int count() const { return static_cast<int>(listed().size()); }
		std::vector<int> order() const;
		std::vector<int> machinesListed() const { return machineList(); }

	private:
		// LOCKER's segments: what each stands for, ALL, a source's index, FACTORY, IN THIS SET
		static constexpr int AllSegment = -1, FactorySegment = -2, SetSegment = -3;
		// The list shown: indices in the Locker's entries, then past them in FACTORY's, then past those in IN THIS
		// SET's (entryAt), filtered by the segment and the search; for KITS the Slots that hold one, for TRACK SOUNDS
		// indices in their Library's entries, filtered by the search
		std::vector<int> listed() const;
		// The list's columns, each its title and its x in the mockup's pixels; its rows in the order shown, each its
		// entry, its texts, what it sorts by (NaN: its text) and the Track that plays it
		struct Column
		{
			juce::String title;
			float x;
		};
		std::vector<Column> listColumns() const;
		struct Row
		{
			int entry = 0;
			juce::StringArray cells;
			std::vector<double> keys;
			int track = -1;
		};
		std::vector<Row> listRows() const;
		float titleY() const;
		int rowsShown() const;
		juce::Rectangle<float> rowBox(int _row) const;
		juce::Rectangle<float> listenBox() const;
		std::vector<juce::Rectangle<float>> categoryBoxes() const;
		std::vector<juce::Rectangle<float>> gestureBoxes() const;
		std::vector<juce::Rectangle<float>> familyBoxes() const;
		// What an entry does: plays (Track sounds and samples), and stops when it plays; whether it plays, whether the
		// audition holds its sound; goes on the Track shown; goes where a drag of it ended
		bool playable() const;
		// Whether _entry is one of the library shown's: a detail of one gone (a Slot emptied, a source removed) shows
		// the rows again
		bool valid(int _entry) const;
		bool sounding(int _entry) const;
		// The sound drawn for an entry: a machine's rendered apart, another's as the audition played it; nullptr none
		const Sample* soundOf(int _entry) const;
		void playEntry(int _entry);
		void putEntry(int _entry);
		void dropEntry(int _entry);
		// A detail's words at its foot: 0 RENAME, 1 REMOVE SOURCE or KEEP IN LOCKER, 2 PUT ON TRACK
		struct Word
		{
			int action;
			juce::String label;
			juce::Rectangle<float> box;
		};
		std::vector<Word> footWords() const;
		// The header's FOR TRACK n and the Track's machine: "for", the Track's word (a click opens the Tracks in its
		// place), the machine; whether the detail shown is already on the Track shown (its LOAD then a state)
		juce::Rectangle<float> targetBox() const;
		void drawTarget(ui::Painter& _p) const;
		bool onShownTrack() const;
		void drawDetail(ui::Painter& _p);
		// Ticket 35: MACHINES' list, indices in machines(), by the type segment, the family and the source chosen; the
		// families in the list's order
		std::vector<int> machineList() const;
		std::vector<juce::String> machineFamilies() const;
		juce::StringArray filters() const;
		std::vector<int> lockerSegments() const;
		int lockerSegment() const;
		const SampleLibrary::Entry& entryAt(int _index) const;
		// The audition of a sample's file, of an entry, of a Track sound's file
		void audition(const juce::File& _file);
		void audition(const SampleLibrary::Entry& _entry);
		void auditionSound(const juce::File& _file);
		// A click: the state, then the host lays out
		void choose(int _tree);
		void open(int _entry);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		int m_item = 0, m_scroll = 0;		// the entry chosen (an index of the library's), the rows' scroll
		bool m_detail = false;
		int m_sort = -1;					// the column the rows sort by, -1 the library's order
		bool m_sortUp = true;
		bool m_listenChoosing = true;		// LISTEN WHILE CHOOSING: a row opened plays
		int m_opener = -1;					// the entry whose row's click opened its detail, until the next press
		int m_tree = 3, m_filter = 0;		// LIBRARY's entry, the list's segment
		// MACHINES': a family of machineFamilies or all; all, synthesis, samples
		int m_machineFamily = -1, m_machineSource = 0;
		juce::String m_search;
		int m_drag = -1;					// the Library entry a list row's drag carries
		juce::File m_auditionFile;			// what the audition played last
		juce::String m_auditionRef;			// ... the fingerprint of a sample of no file (FACTORY, IN THIS SET)
		int m_removeArmed = AllSegment;		// the LOCKER segment whose REMOVE SOURCE asks again
		std::vector<Row> m_rows;			// the rows shown, as the last layout built them
		bool m_scrolling = false;			// a layout for the wheel alone, which keeps m_rows
	};
}
