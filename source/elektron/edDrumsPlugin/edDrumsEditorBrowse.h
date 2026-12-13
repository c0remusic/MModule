#pragma once

#include <vector>

#include "edDrumsEditorPageHost.h"
#include "edDrumsSampleLibrary.h"

// The Library page (ticket 07 of .scratch/lockstep-v25, mockup v25-four-pages.html's renderLibrary() and
// libraryDetail()): the libraries (Kits, Track sounds, the Locker, Machines, samples by type) in the first column with
// the filters of the one shown, its entries as rows on the grid, a column a field; under them the entry chosen, its
// name renamed in place, its fields, its sound drawn, what it does; under it the 16 Tracks' pads, where an entry goes.
// It took over the Browse page and the Kits page's words; the class keeps Browse's name until Seq goes (ticket 08)
namespace elektron::drums
{
	struct Sample;

	class BrowsePage final : public ScreenPage
	{
	public:
		// The head's and the band's words: the Locker's ADD FOLDER, IMPORT PACK; a sample's TYPE (its field in the
		// band); PLAY, RENAME, REMOVE SOURCE or KEEP IN LOCKER; the Kits': SAVE NEW and IMPORT in the head, SAVE HERE,
		// EXPORT, DELETE and the pattern's kit in the band; the Track sounds': SAVE TRACK n
		enum class Button { AddFolder, ImportPack, Type, Play, Rename, Remove, SaveNew, ImportKit, SaveHere, Export,
			Delete, PatternKit, SaveSound };

		explicit BrowsePage(PageHost& _host) : m_host(_host) {}

		// A library (0 Kits, 1 Track sounds, 2 Locker, 3 Machines, 4 Samples by type) on its rows, nothing chosen;
		// Machines with machine _machine chosen, as its cell opens it; the Locker's samples, as a step's sample Lock or
		// a layer's sample asks; the Locker on ALL, a folder read. The state alone, the host lays out
		void show(int _tree);
		void showMachine(int _machine);
		void showSamples();
		void showLocker();
		// SEARCH's text; the wheel's rows (_rowsOnly: the next layout keeps the rows built)
		void search(const juce::String& _text);
		void scroll(int _rows, bool _rowsOnly);

		int tree() const { return m_tree; }
		// The entry chosen, an index of the library's, -1 none
		int item() const { return m_item; }
		bool chosen() const { return m_item >= 0; }
		bool listenWhileChoosing() const { return m_listen; }
		// Whether it lists samples (the Locker, by type)
		bool samples() const { return m_tree == 2 || m_tree == 4; }
		// The name of the entry a row's drag carries, empty for none
		juce::String dragged() const;
		// The machines to render first (ticket 08 of the redesign): the one chosen, the rows shown, then the rest
		std::vector<int> machinesWanted() const;

		juce::String key() const override;
		juce::String contentKey() const override;
		void build() override;
		void draw(ui::Painter& _p) override;

		// Areas, for tests: a library's word; a row shown and its play triangle; every row shown (which the wheel
		// repaints); a column's title; LISTEN; a word of the head or the band; a filter of the first column (0 all);
		// Machines' family word and its sources (0 all, 1 synthesis, 2 samples); Track _track's pad. Empty where not
		// shown
		juce::Rectangle<int> treeArea(int _tree) const;
		juce::Rectangle<int> rowArea(int _row) const;
		juce::Rectangle<int> rowsArea() const;
		juce::Rectangle<int> playArea(int _row) const;
		juce::Rectangle<int> sortArea(int _column) const;
		juce::Rectangle<int> listenArea() const;
		juce::Rectangle<int> buttonArea(Button _button) const;
		juce::Rectangle<int> segmentArea(int _segment) const;
		juce::Rectangle<int> familyArea() const;
		juce::Rectangle<int> machineSourceArea(int _chip) const;
		juce::Rectangle<int> padArea(int _track) const;
		int segments() const { return filters().size(); }
		// The list's length; its entries in the order shown; the machines listed, indices in machines()
		int count() const { return static_cast<int>(listed().size()); }
		std::vector<int> order() const;
		std::vector<int> machinesListed() const { return machineList(); }

	private:
		// LOCKER's filters: what each stands for, ALL, a source's index, FACTORY, IN THIS SET
		static constexpr int AllSegment = -1, FactorySegment = -2, SetSegment = -3;
		// The list shown: indices in the Locker's entries, then past them in FACTORY's, then past those in IN THIS
		// SET's (entryAt), filtered by the filter and the search; for KITS the Slots that hold one, for TRACK SOUNDS
		// indices in their Library's entries
		std::vector<int> listed() const;
		// The list's columns, each its title and its column of the grid; its rows in the order shown, each its entry,
		// its texts, what it sorts by (NaN: its text) and the Tracks that play it
		struct Column
		{
			juce::String title;
			int col;
		};
		std::vector<Column> listColumns() const;
		struct Row
		{
			int entry = 0;
			juce::StringArray cells;
			std::vector<double> keys;
			std::vector<int> tracks;
		};
		std::vector<Row> listRows() const;
		const Row* chosenRow() const;
		// The band's words: what each does, its label, its box
		struct Word
		{
			Button button;
			juce::String label;
			juce::Rectangle<float> box;
		};
		std::vector<Word> headWords() const;
		std::vector<Word> bandWords() const;
		// The band's fields after the name: each its name, its value and its value's box
		struct Field
		{
			juce::String name, value;
			juce::Rectangle<float> box;
		};
		std::vector<Field> fields() const;
		juce::Rectangle<float> listenBox() const;
		std::vector<juce::Rectangle<float>> sourceBoxes() const;
		juce::Rectangle<float> familyBox() const;
		bool playable() const;
		bool valid(int _entry) const;
		bool sounding(int _entry) const;
		const Sample* soundOf(int _entry) const;
		void playEntry(int _entry);
		// An entry on Track _track (a Kit on all 16, the second time it is asked), the Track then selected
		void putEntry(int _entry, int _track);
		void act(Button _button);
		// A word that loses something asks again: true the first time
		bool again(Button _button, const juce::String& _what);
		// Ticket 35 of the redesign: MACHINES' list, indices in machines(), by the type filter, the family and the
		// source chosen; the families in the list's order
		std::vector<int> machineList() const;
		std::vector<juce::String> machineFamilies() const;
		juce::StringArray filters() const;
		std::vector<int> lockerSegments() const;
		int lockerSegment() const;
		const SampleLibrary::Entry& entryAt(int _index) const;
		void audition(const juce::File& _file);
		void audition(const SampleLibrary::Entry& _entry);
		void auditionSound(const juce::File& _file);
		Processor& processor() const { return m_host.drumsProcessor(); }

		PageHost& m_host;
		int m_item = -1, m_scroll = 0;		// the entry chosen, the rows' scroll
		int m_sort = -1;					// the column the rows sort by, -1 the library's order
		bool m_sortUp = true;
		bool m_listen = true;				// LISTEN: a row chosen plays
		int m_tree = 4, m_filter = 0;		// the library shown, its filter
		// MACHINES': a family of machineFamilies or all; all, synthesis, samples
		int m_machineFamily = -1, m_machineSource = 0;
		juce::String m_search;
		int m_drag = -1;					// the entry a row's drag carries
		int m_confirm = -1;					// the Kit whose load asks again (its pads framed)
		int m_armed = -1;					// the word that asks again, a Button's index
		juce::File m_auditionFile;			// what the audition played last
		juce::String m_auditionRef;			// ... the fingerprint of a sample of no file (FACTORY, IN THIS SET)
		std::vector<Row> m_rows;			// the rows, as the last layout built them
		bool m_scrolling = false;			// a layout for the wheel alone, which keeps m_rows
	};
}
