#include "edDrumsEditor.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"

// The Browse page: the libraries (Kits, Track sounds, the Locker, Machines, samples by type) as lists, or an entry's
// detail: its geometry, its areas for tests, its rows, its words and what they do, its drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Look = Cell::Look;
	using Format = Cell::Format;
	using Align = Painter::Align;

	// Browse in the v17 grammar (ticket 07 of .scratch/lockstep-redesign, mockup concepts/v17-browse.html, in its
	// pixels). The header names the libraries in words; under it the library's categories in words (the types; the
	// Locker's sources, then ADD FOLDER and IMPORT PACK; Machines' types, families and sources on three lines), LISTEN
	// WHILE CHOOSING at the right. The list: its columns' titles, a click sorting by one, a second the other way; a row
	// an entry, a play triangle at its head (two bars and a head on its drawing while it plays), a click opening its
	// detail, a double-click putting it on the Track shown, a drag onto a Track there. The detail: its name large, a
	// large play, its drawing, its facts in thin numerals, PUT ON TRACK. A source of the Locker chosen again opens its
	// card: its path, its samples, its space, RENAME and REMOVE
	namespace
	{
		const juce::StringArray BrowseLibraries{"Kits", "Track sounds", "Locker", "Machines", "Samples by type"};
		constexpr int BrowseFolderSegments = 7;
		constexpr float BrowseRowH = 40, BrowseLineA = 70, BrowseLineB = 94, BrowseLineC = 118;
		const juce::StringArray MachineSources{"all", "synthesis", "samples"};
		const juce::StringArray LockerGestures{"add folder", "import pack"};
		const juce::Rectangle<float> BrowseBack{sx(210), sy(17), 40, 7};
		const juce::Rectangle<float> BrowseDrawing{sx(420), sy(72), 962.0f / 3, 260.0f / 3};
		const juce::Rectangle<float> BrowsePlay{sx(16), sy(186), 56.0f / 3, 56.0f / 3};
		const juce::Rectangle<float> BrowseName{sx(16), sy(58), 128, 22};
		constexpr float BrowsePutX = 16, BrowseWordsX = 900;

		juce::Rectangle<float> libraryBox(const int _tree)
		{
			return Painter::wordBoxes(sx(130), sy(31), BrowseLibraries, Px{14}, WordGap)[static_cast<size_t>(_tree)];
		}

		// A fact's place in the detail's grid of eight
		juce::Rectangle<float> factBox(const int _i)
		{
			const float cw = 1366.0f / 4;
			return {sx(16 + static_cast<float>(_i % 4) * cw), sy(380 + static_cast<float>(_i / 4) * 130), (cw - 20) / 3,
				120.0f / 3};
		}

		juce::String lengthText(const int64_t _frames, const double _rate)
		{
			const double s = _rate > 0 ? static_cast<double>(_frames) / _rate : 0;
			return s < 1 ? juce::String(juce::roundToInt(s * 1000)) + " ms" : juce::String(s, 2) + " s";
		}

		juce::String bytesText(const int64_t _bytes)
		{
			const double kb = static_cast<double>(_bytes) / 1024;
			return kb < 1000 ? juce::String(juce::roundToInt(kb)) + " KB" : juce::String(kb / 1024, 1) + " MB";
		}

		// What an audition played, _w mm wide about _mid, _h high: min and max a column, 0.5 mm wide
		void drawWave(const Painter& _p, const float _x, const float _mid, const float _w, const float _h,
			const std::vector<int16_t>& _pcm, const juce::Colour _colour)
		{
			const int columns = static_cast<int>(_w / 0.5f);
			for(int col = 0; col < columns; ++col)
			{
				const size_t a = _pcm.size() * static_cast<size_t>(col) / static_cast<size_t>(columns);
				const size_t b = std::max(a + 1,
					_pcm.size() * static_cast<size_t>(col + 1) / static_cast<size_t>(columns));
				int lo = 0, hi = 0;
				for(size_t n = a; n < b && n < _pcm.size(); ++n)
				{
					lo = std::min(lo, static_cast<int>(_pcm[n]));
					hi = std::max(hi, static_cast<int>(_pcm[n]));
				}
				const float px = _x + static_cast<float>(col) * 0.5f + 0.25f;
				_p.line(px, _mid - static_cast<float>(hi) / 32768.0f * _h / 2, px,
					_mid - static_cast<float>(lo) / 32768.0f * _h / 2 + 0.2f, _colour, 0.4f);
			}
		}

		// A text cut to _w mm with an ellipsis
		juce::String cut(juce::String _text, const Px _size, const float _w, const int _weight = 500)
		{
			if(Painter::textWidth(_text, _size, _weight) <= _w)
				return _text;
			while(_text.length() > 1 && Painter::textWidth(_text + "...", _size, _weight) > _w)
				_text = _text.dropLastCharacters(1);
			return _text + "...";
		}
	}

	float Editor::browseTitleY() const
	{
		return m_browseTree == 3 ? BrowseLineC + 30 : BrowseLineA + 30;
	}

	int Editor::browseRowsShown() const
	{
		return static_cast<int>((674 - (browseTitleY() + 14)) / BrowseRowH);
	}

	juce::Rectangle<float> Editor::browseRowBox(const int _row) const
	{
		return {sx(8), sy(browseTitleY() + 14 + static_cast<float>(_row) * BrowseRowH), (1398.0f - 16) / 3,
			(BrowseRowH - 4) / 3};
	}

	juce::Rectangle<int> Editor::browseRowsArea() const
	{
		return toPx(browseRowBox(0).getUnion(browseRowBox(browseRowsShown() - 1)));
	}

	juce::Rectangle<int> Editor::browseTreeArea(const int _tree) const
	{
		return toPx(libraryBox(juce::jlimit(0, 4, _tree)));
	}

	juce::Rectangle<int> Editor::browseRowArea(const int _row) const
	{
		return m_browseDetail ? juce::Rectangle<int>() : toPx(browseRowBox(_row));
	}

	juce::Rectangle<int> Editor::browsePlayArea(const int _row) const
	{
		if(m_browseDetail)
			return toPx(BrowsePlay);
		const auto r = browseRowBox(_row);
		return toPx({r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3});
	}

	juce::Rectangle<int> Editor::browseSortArea(const int _column) const
	{
		const auto columns = browseColumns();
		if(m_browseDetail || _column < 0 || _column >= static_cast<int>(columns.size()))
			return {};
		const auto& c = columns[static_cast<size_t>(_column)];
		return toPx({sx(c.x), sy(browseTitleY()) - 4, Painter::textWidth(c.title + " ^", Px{12}, 600) + 1, 5});
	}

	juce::Rectangle<int> Editor::browseBackArea() const
	{
		return m_browseDetail ? toPx(BrowseBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> Editor::browseListenArea() const
	{
		return m_browseDetail ? juce::Rectangle<int>() : toPx(listenBox());
	}

	juce::Rectangle<float> Editor::listenBox() const
	{
		const float w = Painter::textWidth("listen while choosing off", Px{14}, 600) + 1;
		return {sx(1382) - w, sy(BrowseLineA) - 4.5f, w, 6};
	}

	std::vector<juce::Rectangle<float>> Editor::categoryBoxes() const
	{
		return Painter::wordBoxes(sx(16), sy(BrowseLineA), browseFilters(), Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> Editor::gestureBoxes() const
	{
		const auto cats = categoryBoxes();
		const float x = cats.empty() ? sx(16) : cats.back().getRight() + 30.0f / 3;
		return Painter::wordBoxes(x, sy(BrowseLineA), LockerGestures, Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> Editor::familyBoxes() const
	{
		juce::StringArray families{"all"};
		for(const auto& f : machineFamilies())
			families.add(f.toLowerCase());
		return Painter::wordBoxes(sx(16), sy(BrowseLineB), families, Px{14}, WordGap);
	}

	juce::Rectangle<int> Editor::machineFamilyArea(const int _chip) const
	{
		const auto boxes = familyBoxes();
		return m_browseDetail || m_browseTree != 3 || _chip < 0 || _chip >= static_cast<int>(boxes.size())
			? juce::Rectangle<int>() : toPx(boxes[static_cast<size_t>(_chip)]);
	}

	juce::Rectangle<int> Editor::machineSourceArea(const int _chip) const
	{
		const auto boxes = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
		return m_browseDetail || m_browseTree != 3 || _chip < 0 || _chip > 2 ? juce::Rectangle<int>()
			: toPx(boxes[static_cast<size_t>(_chip)]);
	}

	std::vector<juce::String> Editor::machineFamilies() const
	{
		std::vector<juce::String> families;
		for(const auto& m : m_processor.machines())
			if(const char* f = names::family(m); f && std::find(families.begin(), families.end(), f) == families.end())
				families.emplace_back(f);
		return families;
	}

	std::vector<int> Editor::machineList() const
	{
		const auto& machines = m_processor.machines();
		const auto families = machineFamilies();
		const juce::String family = m_machineFamily >= 0 && m_machineFamily < static_cast<int>(families.size())
			? families[static_cast<size_t>(m_machineFamily)] : juce::String();
		std::vector<int> list;
		for(size_t i = 0; i < machines.size(); ++i)
		{
			const auto& m = machines[i];
			if(m_browseFilter > 0 && static_cast<int>(names::type(m)) != m_browseFilter - 1)
				continue;
			if(family.isNotEmpty() && family != juce::String(names::family(m)))
				continue;
			if(m_machineSource && (m.family == Family::Off || names::playsSamples(m) != (m_machineSource == 2)))
				continue;
			list.push_back(static_cast<int>(i));
		}
		return list;
	}

	juce::Rectangle<int> Editor::browseButtonArea(const BrowseButton _button) const
	{
		const auto word = [&](const std::vector<BrowseWord>& _words, const int _action)
		{
			for(const auto& w : _words)
				if(w.action == _action)
					return toPx(w.box);
			return juce::Rectangle<int>();
		};
		switch(_button)
		{
		case BrowseButton::AddFolder:
		case BrowseButton::ImportPack:
			if(m_browseDetail || m_browseTree != 2)
				return {};
			return toPx(gestureBoxes()[_button == BrowseButton::AddFolder ? 0 : 1]);
		case BrowseButton::Type:
			return m_browseDetail && browseSamples() && m_browseItem >= 0 ? toPx(factBox(4)) : juce::Rectangle<int>();
		case BrowseButton::Rename: return m_browseDetail ? word(browseWords(), 0) : juce::Rectangle<int>();
		case BrowseButton::Remove: return m_browseDetail ? word(browseWords(), 1) : juce::Rectangle<int>();
		case BrowseButton::Load: return m_browseDetail ? word(browseWords(), 2) : juce::Rectangle<int>();
		}
		return {};
	}

	juce::Rectangle<int> Editor::browseSegmentArea(const int _segment) const
	{
		const auto boxes = categoryBoxes();
		return m_browseDetail || _segment < 0 || _segment >= static_cast<int>(boxes.size()) ? juce::Rectangle<int>()
			: toPx(boxes[static_cast<size_t>(_segment)]);
	}

	std::vector<int> Editor::browseList() const
	{
		std::vector<int> list;
		if(m_browseTree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				if(!m_processor.kitSlot(i).empty())
					list.push_back(i);
			return list;
		}
		if(m_browseTree == 1)
		{
			const auto& sounds = m_processor.trackSounds().entries();
			for(size_t i = 0; i < sounds.size(); ++i)
				if(m_browseSearch.isEmpty() || sounds[i].name.containsIgnoreCase(m_browseSearch)
					|| m_processor.trackSoundMachine(sounds[i]).containsIgnoreCase(m_browseSearch))
					list.push_back(static_cast<int>(i));
			return list;
		}
		if(m_browseTree == 3)
			return machineList();
		// The sources' entries, then FACTORY's, then IN THIS SET's (browseEntry): ALL and the types hold the first two
		const auto& entries = m_processor.sampleLibrary().entries();
		const auto& factory = m_processor.factorySamples();
		const int segment = lockerSegment();
		const auto add = [&](const SampleLibrary::Entry& _e, const size_t _index)
		{
			if(m_browseSearch.isEmpty() || _e.name.containsIgnoreCase(m_browseSearch))
				list.push_back(static_cast<int>(_index));
		};
		if(segment == SetSegment)
		{
			const auto& set = m_processor.setSamples();
			for(size_t i = 0; i < set.size(); ++i)
				add(set[i], entries.size() + factory.size() + i);
			return list;
		}
		for(size_t i = 0; i < entries.size() + factory.size(); ++i)
		{
			const auto& e = i < entries.size() ? entries[i] : factory[i - entries.size()];
			if(m_browseTree == 4 ? m_browseFilter > 0 && static_cast<int>(e.type) != m_browseFilter - 1
				: segment != AllSegment
					&& e.folder != (segment == FactorySegment ? SampleLibrary::FactoryFolder : segment))
				continue;
			add(e, i);
		}
		return list;
	}

	std::vector<int> Editor::lockerSegments() const
	{
		std::vector<int> segments{AllSegment};
		const int sources = static_cast<int>(m_processor.sampleLibrary().sources().size());
		for(int s = 0; s < std::min(sources, BrowseFolderSegments); ++s)
			segments.push_back(s);
		if(!m_processor.factorySamples().empty())
			segments.push_back(FactorySegment);
		if(!m_processor.setSamples().empty())
			segments.push_back(SetSegment);
		return segments;
	}

	int Editor::lockerSegment() const
	{
		if(m_browseTree != 2)
			return AllSegment;
		const auto segments = lockerSegments();
		return m_browseFilter >= 0 && m_browseFilter < static_cast<int>(segments.size())
			? segments[static_cast<size_t>(m_browseFilter)] : AllSegment;
	}

	const SampleLibrary::Entry& Editor::browseEntry(const int _index) const
	{
		const auto& entries = m_processor.sampleLibrary().entries();
		const auto& factory = m_processor.factorySamples();
		const auto i = static_cast<size_t>(_index);
		return i < entries.size() ? entries[i] : i < entries.size() + factory.size() ? factory[i - entries.size()]
			: m_processor.setSamples()[i - entries.size() - factory.size()];
	}

	juce::StringArray Editor::browseFilters() const
	{
		juce::StringArray filters;
		if(m_browseTree == 3)
		{
			filters.add("all");
			for(int t = 0; t < names::Types; ++t)
				filters.add(juce::String(names::typeName(static_cast<names::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_browseTree == 4)
		{
			filters.add("all");
			for(int t = 0; t < SampleLibrary::Types; ++t)
				filters.add(juce::String(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_browseTree != 2)
			return filters;
		// A source's name cut to 16 characters: the line holds several
		const auto& sources = m_processor.sampleLibrary().sources();
		for(const int s : lockerSegments())
			filters.add(s == AllSegment ? juce::String("all") : s == FactorySegment ? juce::String("factory")
				: s == SetSegment ? juce::String("in this set") : sources[static_cast<size_t>(s)].name.substring(0,
					16));
		return filters;
	}

	std::vector<Editor::BrowseColumn> Editor::browseColumns() const
	{
		switch(m_browseTree)
		{
		case 0: return {{"name", 52}, {"slot", 420}, {"saved", 520}, {"state", 840}};
		case 1: return {{"name", 52}, {"machine", 420}, {"saved", 680}};
		case 3: return {{"name", 52}, {"type", 420}, {"family", 520}, {"plays", 680}, {"on Track", 1150}};
		default: return {{"name", 52}, {"type", 420}, {"source", 520}, {"length", 840}, {"rate", 940}, {"channels",
			1030},
			{"on Track", 1150}};
		}
	}

	std::vector<Editor::BrowseRow> Editor::browseRows() const
	{
		const double text = std::numeric_limits<double>::quiet_NaN();
		std::vector<BrowseRow> rows;
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine"));
		const auto& machines = m_processor.machines();
		const auto& library = m_processor.sampleLibrary();
		for(const int entry : browseList())
		{
			BrowseRow r;
			r.entry = entry;
			switch(m_browseTree)
			{
			case 0:
			{
				const auto& s = m_processor.kitSlot(entry);
				const bool played = entry == m_processor.currentKit();
				r.cells = {s.name, slotNumber(entry), s.written.toString(true, true, false), played
					? (m_processor.kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
						: juce::String("playing"))
					: juce::String()};
				r.keys = {text, static_cast<double>(entry), static_cast<double>(s.written.toMilliseconds()), played
					? 0.0 : 1.0};
				break;
			}
			case 1:
			{
				const auto& e = m_processor.trackSounds().entries()[static_cast<size_t>(entry)];
				r.cells = {e.name, sentence(m_processor.trackSoundMachine(e)), e.written.toString(true, true, false)};
				r.keys = {text, text, static_cast<double>(e.written.toMilliseconds())};
				break;
			}
			case 3:
			{
				const auto& m = machines[static_cast<size_t>(entry)];
				const char* family = names::family(m);
				r.cells = {choice ? sentence(choice->choices[entry]) : juce::String(), m.family == Family::Off
					? juce::String() : juce::String(names::typeName(names::type(m))).toLowerCase(),
					family ? juce::String(family).toLowerCase() : juce::String(), m.family == Family::Off
						? juce::String()
					: names::playsSamples(m) ? juce::String("samples") : juce::String("synthesis"), juce::String()};
				r.keys = {text, text, text, text, 99.0};
				for(int t = 0; t < 16; ++t)
					if(choiceOf(*trackParameter("machine", t)) == entry)
					{
						r.track = t;
						r.keys[4] = t;
						break;
					}
				break;
			}
			default:
			{
				const auto& e = browseEntry(entry);
				const auto source = e.folder == SampleLibrary::FactoryFolder ? juce::String("factory")
					: e.folder == SampleLibrary::SetFolder ? juce::String("in this set")
					: library.sources()[static_cast<size_t>(e.folder)].name;
				r.cells = {e.name, juce::String(SampleLibrary::typeName(e.type)).toLowerCase(), source,
					lengthText(e.length, e.rate), juce::String(e.rate / 1000, 1) + " kHz", e.channels == 1
					? juce::String("mono") : e.channels == 2 ? juce::String("stereo") : juce::String(e.channels),
					juce::String()};
				r.keys = {text, text, text, e.rate > 0 ? static_cast<double>(e.length) / e.rate : 0, e.rate,
					static_cast<double>(e.channels), 99.0};
				for(int t = 0; t < 16; ++t)
					if(m_processor.sampleFingerprint(t) == e.fingerprint)
					{
						r.track = t;
						r.keys[6] = t;
						break;
					}
				break;
			}
			}
			rows.push_back(std::move(r));
		}
		// A column chosen: its numbers in order, its words alphabetically; the list's own order breaks ties
		if(m_browseSort >= 0 && !rows.empty() && m_browseSort < rows.front().cells.size())
		{
			const auto k = static_cast<size_t>(m_browseSort);
			std::stable_sort(rows.begin(), rows.end(), [this, k](const BrowseRow& _a, const BrowseRow& _b)
			{
				const double a = _a.keys[k], b = _b.keys[k];
				const int d = std::isnan(a) || std::isnan(b)
					? _a.cells[static_cast<int>(k)].compareNatural(_b.cells[static_cast<int>(k)])
					: (a < b ? -1 : a > b ? 1 : 0);
				return m_browseSortUp ? d < 0 : d > 0;
			});
		}
		return rows;
	}

	bool Editor::browsePlayable() const
	{
		return m_browseTree == 1 || m_browseTree == 3 || browseSamples();
	}

	bool Editor::browseValid(const int _entry) const
	{
		if(_entry < 0)
			return m_browseTree == 2;
		switch(m_browseTree)
		{
		case 0: return _entry < Processor::KitSlots && !m_processor.kitSlot(_entry).empty();
		case 1: return _entry < static_cast<int>(m_processor.trackSounds().entries().size());
		case 3: return _entry < static_cast<int>(m_processor.machines().size());
		default:
			return _entry < static_cast<int>(m_processor.sampleLibrary().entries().size()
				+ m_processor.factorySamples().size() + m_processor.setSamples().size());
		}
	}

	bool Editor::browsePlaying(const int _entry) const
	{
		if(m_processor.auditionProgress() < 0 || !browsePlayable())
			return false;
		if(m_browseTree == 3)
			return m_auditionRef == "machine:" + juce::String(_entry);
		if(m_browseTree == 1)
			return m_auditionFile == m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file;
		const auto& e = browseEntry(_entry);
		return e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file;
	}

	const Sample* Editor::browseSound(const int _entry) const
	{
		// A machine's rendered apart (ticket 08); another's, what the audition played of it
		if(m_browseTree == 3)
			return m_processor.machinePreview(_entry);
		const auto* heard = m_processor.auditioned();
		if(!heard || heard->pcm.empty() || !browsePlayable())
			return nullptr;
		if(m_browseTree == 1)
			return m_auditionFile == m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file ? heard
				: nullptr;
		const auto& e = browseEntry(_entry);
		return (e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file) ? heard : nullptr;
	}

	std::vector<int> Editor::machinesWanted() const
	{
		// The machine opened first, then the rows shown, then the rest in the rows' order
		std::vector<int> wanted;
		if(m_browseDetail && m_browseItem >= 0)
			wanted.push_back(m_browseItem);
		const int shown = browseRowsShown();
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(m_rows.size()); ++i)
			wanted.push_back(m_rows[static_cast<size_t>(m_browseScroll + i)].entry);
		for(const auto& r : m_rows)
			wanted.push_back(r.entry);
		return wanted;
	}

	void Editor::browsePlay(const int _entry)
	{
		if(!browsePlayable())
			return;
		// A second press on what plays stops it
		if(browsePlaying(_entry))
		{
			m_processor.stopAudition();
			repaint();
			return;
		}
		if(m_browseTree == 3)
		{
			if(!m_processor.auditionMachine(_entry))
			{
				toast(m_processor.machinePreview(_entry) ? "No sound at its defaults" : "Its sound is on its way");
				return;
			}
			m_auditionRef = "machine:" + juce::String(_entry);
			m_auditionFile = juce::File();
			repaint();
		}
		else if(m_browseTree == 1)
			auditionSound(m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
		else
			audition(browseEntry(_entry));
	}

	void Editor::browsePut(const int _entry)
	{
		switch(m_browseTree)
		{
		case 0:
			if(m_processor.loadKit(_entry))
				toast("Loaded " + m_processor.kitSlot(_entry).name);
			return;
		case 1:
			loadTrackSound(m_track, m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = trackParameter("machine");
			setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			toast(sentence(machineName(m_track)) + " on Track " + juce::String(m_track + 1));
			return;
		}
		default:
		{
			const auto e = browseEntry(_entry);
			if(m_pickStep >= 0)
				lockPicked(e);
			else if(m_pickLayer)
				layerPicked(e);
			else
				loadSample(m_track, e);
			return;
		}
		}
	}

	void Editor::browseDropped(const int _entry)
	{
		const auto at = unitOf(m_press.last);
		const int k = trackAt(at);
		if(k < 0)
			return;
		switch(m_browseTree)
		{
		case 0:
			return;
		case 1:
			loadTrackSound(k, m_processor.trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = trackParameter("machine", k);
			setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			toast(sentence(machineName(k)) + " on Track " + juce::String(k + 1));
			return;
		}
		default:
		{
			// On a step's strip, a Lock of it there (ticket 08); on a Track's pad or keys, its sample, which gives up
			// choosing the layer's (a Rytm sound imported)
			const auto e = browseEntry(_entry);
			if(onStrip(at))
				lockDropped(m_stepPage * 16 + k, e);
			else
			{
				m_pickLayer = false;
				loadSample(k, e);
			}
			return;
		}
		}
	}

	void Editor::showBrowseLibrary(const int _tree)
	{
		m_browseTree = juce::jlimit(0, 4, _tree);
		m_browseItem = -1;
		m_browseScroll = m_browseFilter = 0;
		m_machineFamily = -1;
		m_machineSource = 0;
		m_removeArmed = AllSegment;
		m_browseDetail = false;
		m_browseSort = -1;
		m_browseSortUp = true;
		layout();
		repaint();
	}

	void Editor::showBrowseEntry(const int _entry)
	{
		m_browseItem = _entry;
		m_browseDetail = _entry >= 0 || m_browseTree == 2;
		layout();
		repaint();
	}

	std::vector<Editor::BrowseWord> Editor::browseWords() const
	{
		// 0 RENAME, 1 REMOVE SOURCE or KEEP IN LOCKER, 2 PUT ON TRACK (or LOAD KIT, LOCK ON STEP, LOAD ON LAYER)
		std::vector<BrowseWord> words;
		const auto add = [&](const int _action, const juce::String& _label, const float _x, const Px _size)
		{
			const auto box = Painter::wordBoxes(sx(_x), sy(692 - 18), {_label}, _size, WordGap)[0];
			words.push_back({_action, _label, box});
		};
		if(!m_browseDetail)
			return words;
		if(m_browseItem < 0)
		{
			// A source's card: RENAME a folder's; REMOVE a folder's, FACTORY's where the Locker keeps it
			const int s = lockerSegment();
			if(s >= 0)
				add(0, "rename", BrowsePutX, Px{16});
			if(s >= 0 || (s == FactorySegment && m_processor.libraryFromWords()))
				add(1, m_removeArmed == s ? "remove source?" : "remove source", s >= 0 ? 110 : BrowsePutX, Px{16});
			return words;
		}
		const juce::String put = m_browseTree == 0 ? "load kit" : m_pickStep >= 0 && browseSamples()
			? "lock on step " + juce::String(m_pickStep + 1) : m_pickLayer && browseSamples() ? "load on layer"
			: "put on Track";
		add(2, put, BrowsePutX, Px{20});
		if(browseSamples())
		{
			const bool set = browseEntry(m_browseItem).folder == SampleLibrary::SetFolder;
			if(!set)
				add(0, "rename", BrowseWordsX, Px{16});
			else
				add(1, "keep in Locker", BrowseWordsX, Px{16});
		}
		return words;
	}

	void Editor::buildBrowse()
	{
		for(int tree = 0; tree < 5; ++tree)
		{
			Hit library;
			library.r = libraryBox(tree);
			library.click = [this, tree] { showBrowseLibrary(tree); };
			addHit(std::move(library));
		}
		// The Locker scanned once Browse shows it
		if(browseSamples())
			m_processor.sampleLibrary().scanOnce();
		if(m_browseDetail && !browseValid(m_browseItem))
			m_browseDetail = false;
		// What the page shows changes: the Kits, the audition and where it stands, the Track's sample and machine, the
		// Locker's scan and import
		watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			uint64_t h = mix(0, static_cast<uint64_t>(m_processor.currentKit() + 1));
			h = mix(h, m_processor.kitDiffers() ? 1 : 0);
			h = mix(h, reinterpret_cast<uintptr_t>(m_processor.auditioned()));
			h = mix(h, m_processor.auditionProgress() < 0 ? 0 : 1);
			for(int t = 0; t < 16; ++t)
			{
				h = mix(h, static_cast<uint64_t>(m_processor.sampleFingerprint(t).hashCode64()));
				h = mix(h, static_cast<uint64_t>(choiceOf(*trackParameter("machine", t))));
			}
			h = mix(h, m_processor.sampleLibrary().scanning() ? 1 : 0);
			h = mix(h, static_cast<uint64_t>(m_processor.importing() ? 1 : 0));
			h = mix(h, m_processor.sampleLibrary().generation());
			if(m_browseTree == 3)
				for(int i = 0; i < static_cast<int>(m_processor.machines().size()); ++i)
					h = mix(h, reinterpret_cast<uintptr_t>(m_processor.machinePreview(i)));
			for(int i = 0; i < Processor::KitSlots; ++i)
				h = mix(h, static_cast<uint64_t>(m_processor.kitSlot(i).written.toMilliseconds()));
			return h;
		});

		// Where the audition stands, a frame each: the rows' drawings, or the detail's play and drawing
		const auto progress = [this] { return static_cast<uint64_t>(juce::roundToInt(m_processor.auditionProgress()
			* 400) + 1); };
		if(m_browseDetail)
		{
			watch(BrowsePlay.getUnion(BrowseDrawing), progress);
			{
				Hit back;
				back.r = BrowseBack;
				back.click = [this] { m_browseDetail = false; m_removeArmed = AllSegment; };
				addHit(std::move(back));
			}
			for(const auto& w : browseWords())
			{
				Hit word;
				word.r = w.box;
				switch(w.action)
				{
				case 0:
					word.click = [this]
					{
						placeRename(BrowseName);
						if(m_browseItem >= 0)
						{
							const auto fingerprint = browseEntry(m_browseItem).fingerprint;
							startRename(browseEntry(m_browseItem).name, [this, fingerprint](const juce::String& _name)
							{
								if(!m_processor.sampleLibrary().renameSample(fingerprint, _name))
									toast("The name could not be kept");
							});
							return;
						}
						const int s = lockerSegment();
						startRename(m_processor.sampleLibrary().sources()[static_cast<size_t>(s)].name,
							[this, s](const juce::String& _n)
							{
								if(!m_processor.sampleLibrary().renameSource(s, _n))
									toast("The name could not be kept");
							});
					};
					break;
				case 1:
					word.click = [this]
					{
						if(m_browseItem >= 0)
						{
							// KEEP IN LOCKER one of the set
							const auto& e = browseEntry(m_browseItem);
							const auto name = e.name;
							juce::String error;
							if(!m_processor.keepInLocker(e.fingerprint, error))
							{
								toast(error);
								return;
							}
							m_browseFilter = m_browseScroll = 0;
							m_browseItem = -1;
							m_browseDetail = false;
							toast(name + " kept in the Locker, in FROM SETS");
							return;
						}
						// REMOVE SOURCE, a second click where it erases the Locker's copy
						const int s = lockerSegment();
						auto& library = m_processor.sampleLibrary();
						const bool erases = s == FactorySegment
							|| library.sources()[static_cast<size_t>(s)].kind == SampleLibrary::Kind::Imported;
						if(erases && m_removeArmed != s)
						{
							m_removeArmed = s;
							return;
						}
						m_removeArmed = AllSegment;
						const auto name = s == FactorySegment ? juce::String("factory")
							: library.sources()[static_cast<size_t>(s)].name;
						const bool removed = s == FactorySegment ? m_processor.removeFactory()
							: library.removeSource(s);
						if(!removed)
						{
							toast(name + " could not be removed");
							return;
						}
						m_browseFilter = m_browseScroll = 0;
						m_browseDetail = false;
						toast(erases ? name + " left the Locker, its copy erased"
							: name + " left the Locker, its files stay on the disk");
					};
					break;
				default:
					word.click = [this] { browsePut(m_browseItem); };
					break;
				}
				addHit(std::move(word));
			}
			if(m_browseItem < 0)
				return;
			// The large play, the drawing replays; a sample's TYPE: a click opens the types, the one chosen kept as the
			// user's, by fingerprint, a factory sample's too; one of the set has no file to keep it by
			if(browsePlayable())
			{
				for(const auto& r : {BrowsePlay, BrowseDrawing})
				{
					Hit play;
					play.r = r;
					play.click = [this] { browsePlay(m_browseItem); };
					addHit(std::move(play));
				}
			}
			if(browseSamples() && browseEntry(m_browseItem).folder != SampleLibrary::SetFolder)
			{
				const auto fingerprint = browseEntry(m_browseItem).fingerprint;
				Hit type;
				type.r = factBox(4);
				type.click = [this, fingerprint]
				{
					juce::StringArray types;
					for(int t = 0; t < SampleLibrary::Types; ++t)
						types.add(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t)));
					const auto b = factBox(4);
					openSelector(b.getX() + 20, b.getY() + 6, types, [this, fingerprint](const int _t)
					{
						const auto* e = m_processor.sampleLibrary().find(fingerprint);
						for(const auto& f : m_processor.factorySamples())
							if(f.fingerprint == fingerprint)
								e = &f;
						return e && static_cast<int>(e->type) == _t;
					}, [this, fingerprint](const int _t)
					{
						if(!m_processor.sampleLibrary().setType(fingerprint, static_cast<SampleLibrary::Type>(_t)))
							toast("The type could not be kept");
					});
				};
				addHit(std::move(type));
			}
			return;
		}

		// The categories: a click chooses; the Locker's source chosen again opens its card
		const auto cats = categoryBoxes();
		for(size_t i = 0; i < cats.size(); ++i)
		{
			Hit cat;
			cat.r = cats[i];
			cat.click = [this, i = static_cast<int>(i)]
			{
				if(m_browseTree == 2 && m_browseFilter == i && i > 0)
				{
					m_browseItem = -1;
					m_browseDetail = true;
					return;
				}
				m_browseFilter = i;
				m_browseScroll = 0;
				m_removeArmed = AllSegment;
			};
			addHit(std::move(cat));
		}
		if(m_browseTree == 2)
		{
			const auto gestures = gestureBoxes();
			for(int i = 0; i < 2; ++i)
			{
				Hit gesture;
				gesture.r = gestures[static_cast<size_t>(i)];
				gesture.click = [this, i] { chooseFolder(i == 1); };
				addHit(std::move(gesture));
			}
		}
		if(m_browseTree == 3)
		{
			const auto families = familyBoxes();
			for(size_t i = 0; i < families.size(); ++i)
			{
				Hit family;
				family.r = families[i];
				family.click = [this, i] { m_machineFamily = static_cast<int>(i) - 1; m_browseScroll = 0; };
				addHit(std::move(family));
			}
			const auto sources = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
			for(int i = 0; i < 3; ++i)
			{
				Hit source;
				source.r = sources[static_cast<size_t>(i)];
				source.click = [this, i] { m_machineSource = i; m_browseScroll = 0; };
				addHit(std::move(source));
			}
		}
		{
			Hit listen;
			listen.r = listenBox();
			listen.click = [this] { m_listenChoosing = !m_listenChoosing; repaint(); };
			addHit(std::move(listen));
		}
		// The columns' titles: a click sorts by one, a second the other way
		const auto columns = browseColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			Hit sort;
			sort.r = {sx(columns[static_cast<size_t>(c)].x), sy(browseTitleY()) - 4,
				Painter::textWidth(columns[static_cast<size_t>(c)].title + " ^", Px{12}, 600) + 1, 5};
			sort.click = [this, c]
			{
				m_browseSortUp = m_browseSort == c ? !m_browseSortUp : true;
				m_browseSort = c;
				m_browseScroll = 0;
			};
			addHit(std::move(sort));
		}
		// The rows: a click opens the entry (and plays it while LISTEN WHILE CHOOSING is on), a double-click puts it on
		// the Track shown, a drag onto a Track there. Choosing a step's sample (pickStep): the pointer over a row
		// plays it. The play triangle plays it without leaving the list
		// The rows, built once a layout (but the wheel's, which keeps them): a frame draws them as they are
		if(!m_scrolling)
			m_rows = browseRows();
		const auto& rows = m_rows;
		const bool picking = m_pickStep >= 0 && browseSamples();
		watch({sx(250), sy(browseTitleY() + 14), 140.0f / 3, static_cast<float>(browseRowsShown()) * BrowseRowH / 3},
			progress);
		const int shown = browseRowsShown();
		m_browseScroll = juce::jlimit(0, std::max(0, static_cast<int>(rows.size()) - shown), m_browseScroll);
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(rows.size()); ++i)
		{
			const int entry = rows[static_cast<size_t>(m_browseScroll + i)].entry;
			Hit row;
			row.r = browseRowBox(i);
			row.click = [this, entry]
			{
				m_browseOpener = entry;
				if(m_listenChoosing && !browsePlaying(entry))
					browsePlay(entry);
				showBrowseEntry(entry);
			};
			if(picking)
				row.hover = [this, entry]
				{
					if(m_browseItem == entry)
						return;
					m_browseItem = entry;
					browsePlay(entry);
				};
			row.doubleClick = [this, entry] { browsePut(entry); };
			if(m_browseTree != 0)
			{
				row.drag = [this, entry](float, float) { m_browseDrag = entry; };
				row.end = [this, entry]
				{
					m_browseDrag = -1;
					browseDropped(entry);
				};
			}
			addHit(std::move(row));
			if(browsePlayable())
			{
				Hit play;
				const auto r = browseRowBox(i);
				play.r = {r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3};
				play.click = [this, entry] { m_browseItem = entry; browsePlay(entry); };
				if(picking)
					play.hover = [this, entry]
					{
						if(m_browseItem == entry)
							return;
						m_browseItem = entry;
						browsePlay(entry);
					};
				addHit(std::move(play));
			}
		}
	}

	void Editor::drawBrowse(Painter& _p)
	{
		drawTop(_p, "Browse");
		const auto accent = look::blue;
		if(m_browseDetail && browseValid(m_browseItem))
		{
			drawBrowseDetail(_p);
			return;
		}
		_p.words(sx(130), sy(31), BrowseLibraries, m_browseTree, Px{14}, accent, WordGap);
		// The categories, the Locker's gestures, Machines' families and sources
		const auto cats = browseFilters();
		if(!cats.isEmpty())
			_p.words(sx(16), sy(BrowseLineA), cats, m_browseFilter, Px{14}, accent, WordGap);
		if(m_browseTree == 2)
		{
			const auto g = gestureBoxes();
			const bool reading = m_processor.importing();
			_p.words(g[0].getX(), sy(BrowseLineA), reading ? juce::StringArray{"reading the folder"} : LockerGestures,
				-1,
				Px{14}, accent, WordGap);
		}
		if(m_browseTree == 3)
		{
			juce::StringArray families{"all"};
			for(const auto& f : machineFamilies())
				families.add(f.toLowerCase());
			_p.words(sx(16), sy(BrowseLineB), families, m_machineFamily + 1, Px{14}, accent, WordGap);
			_p.words(sx(16), sy(BrowseLineC), MachineSources, m_machineSource, Px{14}, accent, WordGap);
		}
		{
			const auto b = listenBox();
			const auto on = m_listenChoosing ? juce::String("on") : juce::String("off");
			const float w = Painter::textWidth(on, Px{14}, 600);
			_p.text(b.getRight() - w, sy(BrowseLineA), on, Px{14}, look::ink, 600);
			_p.text(b.getRight() - w - 4.0f / 3, sy(BrowseLineA), "listen while choosing", Px{14}, look::mid, 500,
				Align::Right);
		}
		// The columns' titles, the one sorted by in ink with its way
		const float hy = browseTitleY();
		const auto columns = browseColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			const bool on = c == m_browseSort;
			const auto title = columns[static_cast<size_t>(c)].title + (on ? juce::String::fromUTF8(m_browseSortUp
				? " \xe2\x96\xb4" : " \xe2\x96\xbe") : juce::String());
			_p.text(sx(columns[static_cast<size_t>(c)].x), sy(hy), title, Px{12}, on ? look::ink : look::mid,
				on ? 600 : 500);
		}
		_p.line(sx(8), sy(hy + 8), sx(1390), sy(hy + 8), look::hair, 0.33f);

		const auto& rows = m_rows;
		const int shown = browseRowsShown();
		const float progress = m_processor.auditionProgress();
		for(int i = 0; i < shown && m_browseScroll + i < static_cast<int>(rows.size()); ++i)
		{
			const auto& row = rows[static_cast<size_t>(m_browseScroll + i)];
			const auto b = browseRowBox(i);
			const float y = b.getY();
			const bool sel = row.entry == m_browseItem, playing = browsePlaying(row.entry);
			if(sel)
				_p.rect(b.getX(), y, b.getWidth(), b.getHeight(), juce::Colour(0xff0F0F10), 2);
			// The play triangle, or two bars while it plays
			if(browsePlayable())
			{
				if(playing)
				{
					_p.rect(b.getX() + 12.0f / 3, y + 11.0f / 3, 4.0f / 3, 14.0f / 3, accent);
					_p.rect(b.getX() + 20.0f / 3, y + 11.0f / 3, 4.0f / 3, 14.0f / 3, accent);
				}
				else
				{
					juce::Path tri;
					tri.addTriangle(b.getX() + 12.0f / 3, y + 10.0f / 3, b.getX() + 25.0f / 3, y + 18.0f / 3,
						b.getX() + 12.0f / 3, y + 26.0f / 3);
					_p.g.setColour(sel ? look::ink : look::mid);
					_p.g.fillPath(tri);
				}
			}
			_p.text(sx(52), y + 24.0f / 3, cut(row.cells[0], Px{16}, (240.0f - 52) / 3), Px{16}, look::ink);
			// Its drawing: what the audition played of it, a head where it plays
			if(const auto* sound = browseSound(row.entry); sound && !sound->pcm.empty())
			{
				drawWave(_p, sx(250), y + 18.0f / 3, 140.0f / 3, 24.0f / 3, sound->pcm,
					sel || playing ? accent : look::mid);
				if(playing)
					_p.rect(sx(250) + 140.0f / 3 * progress, y + 4.0f / 3, 2.0f / 3, 28.0f / 3, look::ink);
			}
			for(int c = 1; c < static_cast<int>(columns.size()); ++c)
			{
				const float x = sx(columns[static_cast<size_t>(c)].x);
				if(columns[static_cast<size_t>(c)].title == "on Track")
				{
					if(row.track >= 0)
						_p.box(x, y + 18.0f / 3, juce::String(row.track + 1), look::ink);
					continue;
				}
				const float next = c + 1 < static_cast<int>(columns.size()) ? sx(columns[static_cast<size_t>(c + 1)].x)
					: sx(1382);
				_p.text(x, y + 24.0f / 3, cut(row.cells[c], Px{14}, next - x - 3), Px{14}, look::mid);
			}
		}
		if(rows.empty())
		{
			const auto& library = m_processor.sampleLibrary();
			const juce::String why = m_browseTree == 0 ? "No Kit saved: save one on the Kits page."
				: m_browseTree == 1 ? (m_browseSearch.isNotEmpty() ? "Nothing matches."
					: "No sound saved: save the Track's sound on the Kits page.")
				: m_browseTree == 3 ? "No machine of these."
				: library.sources().empty() && m_processor.factorySamples().empty()
					? "Drop a folder of samples here, or add folder." : library.scanning() ? "Scanning the Locker."
				: m_browseSearch.isEmpty() ? "No WAV, AIFF or FLAC file here." : "Nothing matches.";
			_p.text(sx(52), sy(hy + 40), why, Px{14}, look::mid);
		}
	}

	void Editor::drawBrowseDetail(Painter& _p)
	{
		const auto accent = look::blue;
		const auto library = BrowseLibraries[m_browseTree];
		_p.text(sx(110), sy(31), library, Px{16}, look::ink, 600);
		_p.text(BrowseBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all ") + library, Px{14}, look::mid);
		const auto words = browseWords();
		for(const auto& w : words)
		{
			const bool put = w.action == 2;
			_p.text(w.box.getX(), sy(692 - 18), w.label, put ? Px{20} : Px{16}, w.label.endsWith("?") ? look::red
				: put ? look::ink : look::mid, put ? 600 : 500);
			if(put)
			{
				_p.box(w.box.getRight() + 12.0f / 3, sy(692 - 25), juce::String(m_track + 1), look::ink);
				_p.text(w.box.getRight() + 52.0f / 3, sy(692 - 18), m_browseTree == 0
					? "a double-click on a row loads it too"
						: "a double-click on a row, or a drag onto a Track, does it too",
					Px{14}, look::mid);
			}
		}
		// A fact in the grid of eight: its drawing, its name, its value in thin numerals cut to its column
		const auto fact = [&](const int _i, const Icon _icon, const juce::String& _name, const juce::String& _value,
			const juce::String& _unit = {})
		{
			const auto b = factBox(_i);
			const auto col = look::column(_i % 4);
			_p.icon(_icon, b.getX(), b.getY(), 44.0f / 3, 0.5f, col);
			_p.text(b.getX() + 20, b.getY() + 16.0f / 3, _name, Px{14}, look::mid);
			int px = 52;
			while(px > 20 && Painter::thinWidth(_value, Px{px}) > b.getWidth() - 58.0f / 3 - 6)
				px -= 4;
			_p.value(b.getX() + 58.0f / 3, b.getY() + static_cast<float>(28 + px) / 3, _value, _unit, Px{px}, col,
				Px{16});
		};
		const auto playButton = [&](const juce::String& _sub)
		{
			const auto c = BrowsePlay.getCentre();
			_p.g.setColour(accent);
			_p.g.drawEllipse(c.x - 28.0f / 3, c.y - 28.0f / 3, 56.0f / 3, 56.0f / 3, 2.5f / 3);
			if(browsePlaying(m_browseItem))
			{
				_p.rect(c.x - 7.0f / 3, c.y - 8.0f / 3, 4.0f / 3, 16.0f / 3, accent);
				_p.rect(c.x + 3.0f / 3, c.y - 8.0f / 3, 4.0f / 3, 16.0f / 3, accent);
			}
			else
			{
				juce::Path tri;
				tri.addTriangle(c.x - 8.0f / 3, c.y - 14.0f / 3, c.x + 12.0f / 3, c.y, c.x - 8.0f / 3, c.y + 14.0f / 3);
				_p.g.fillPath(tri);
			}
			_p.text(sx(88), sy(210), browsePlaying(m_browseItem) ? "stop" : "play", Px{16}, look::ink, 600);
			_p.text(sx(88), sy(230), _sub, Px{14}, look::mid);
		};
		const auto drawing = [&]
		{
			const auto r = BrowseDrawing;
			if(const auto* sound = browseSound(m_browseItem); sound && !sound->pcm.empty())
			{
				drawWave(_p, r.getX(), r.getCentreY(), r.getWidth(), r.getHeight(), sound->pcm, accent);
				if(browsePlaying(m_browseItem))
					_p.rect(r.getX() + r.getWidth() * m_processor.auditionProgress(), r.getY(), 2.0f / 3, r.getHeight(),
						look::ink);
			}
			else
				_p.text(r.getCentreX(), r.getCentreY(), m_browseTree != 3 ? "play to see its sound"
					: browseSound(m_browseItem) ? "no sound at its defaults" : "its sound on its way", Px{14},
						look::low,
					500, Align::Centre);
			_p.line(sx(420), sy(341), sx(1382), sy(341), look::hair, 0.5f);
		};
		// The name large, up to the drawing where there is one
		const auto large = [&](const juce::String& _name, const juce::String& _sub)
		{
			const bool drawn = m_browseItem >= 0 && browsePlayable();
			const float w = (drawn ? 400.0f - 16 : 1382.0f - 16) / 3;
			auto name = _name;
			while(name.length() > 1 && Painter::thinWidth(name, Px{64}) > w)
				name = name.dropLastCharacters(1);
			if(!m_rename.isVisible())
				_p.thin(sx(16), sy(112), name, Px{64}, look::ink);
			_p.text(sx(16), sy(142), _sub, Px{14}, look::mid);
		};

		if(m_browseItem < 0)
		{
			// A source's card
			const auto& lib = m_processor.sampleLibrary();
			const int s = lockerSegment();
			std::array<int, SampleLibrary::Types> types{};
			int64_t bytes = 0;
			const auto list = browseList();
			for(const int i : list)
			{
				const auto& e = browseEntry(i);
				++types[static_cast<size_t>(e.type)];
				bytes += e.bytes;
			}
			juce::StringArray typeText;
			for(int n = 0; n < 3; ++n)
			{
				const auto most = std::max_element(types.begin(), types.end());
				if(*most == 0)
					break;
				const auto type = static_cast<SampleLibrary::Type>(most - types.begin());
				typeText.add(juce::String(SampleLibrary::typeName(type)).toLowerCase() + " " + juce::String(*most));
				*most = 0;
			}
			const auto* source = s >= 0 ? &lib.sources()[static_cast<size_t>(s)] : nullptr;
			const bool erases = s == FactorySegment || (source && source->kind == SampleLibrary::Kind::Imported);
			const juce::String name = s == AllSegment ? "Locker" : s == FactorySegment ? "factory" : s == SetSegment
				? "in this set" : source->name;
			const juce::String kind = s == FactorySegment ? (m_processor.libraryFromWords()
				? "the factory bank, kept by the Locker" : "the factory bank, read from your flash image")
				: s == SetSegment ? "the samples this set holds; keep one in the Locker from its detail"
				: s == AllSegment ? "every source" : erases ? "imported: the Locker keeps a copy"
				: "linked: its files stay where they are";
			large(name, kind);
			const int64_t space = s == FactorySegment ? m_processor.factoryBytes() : bytes;
			fact(0, Icon::Wave, "samples", juce::String(static_cast<int>(list.size())));
			fact(1, Icon::Level, "space", bytesText(space));
			fact(2, Icon::Choice, "types", typeText.joinIntoString("  "));
			if(source)
				fact(4, Icon::Choice, "path", source->folder.getFullPathName());
			if(m_removeArmed == s && erases)
				_p.text(sx(16), sy(692 - 46), "Remove source again erases " + bytesText(space) + " from the Locker.",
					Px{14}, look::red);
			return;
		}

		switch(m_browseTree)
		{
		case 0:
		{
			const auto& s = m_processor.kitSlot(m_browseItem);
			const bool played = m_browseItem == m_processor.currentKit();
			large(s.name, played ? (m_processor.kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
				: juce::String("playing")) : juce::String("not playing"));
			fact(0, Icon::Choice, "slot", slotNumber(m_browseItem));
			fact(1, Icon::Delay, "saved", s.written.toString(true, true, false));
			break;
		}
		case 1:
		{
			const auto& e = m_processor.trackSounds().entries()[static_cast<size_t>(m_browseItem)];
			large(e.name, sentence(m_processor.trackSoundMachine(e)));
			playButton("as it was saved");
			drawing();
			fact(0, Icon::Choice, "machine", sentence(m_processor.trackSoundMachine(e)));
			fact(1, Icon::Delay, "saved", e.written.toString(true, true, false));
			fact(2, Icon::Choice, "file", e.file.getFileName());
			break;
		}
		case 3:
		{
			// Its Hit rendered apart (ticket 08): at its defaults, velocity 127
			const auto& m = m_processor.machines()[static_cast<size_t>(m_browseItem)];
			const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(trackParameter("machine"));
			const char* family = names::family(m);
			large(choice ? sentence(choice->choices[m_browseItem]) : juce::String(),
				family ? juce::String(family).toLowerCase() : juce::String());
			playButton("at its defaults, velocity 127");
			drawing();
			if(const auto* sound = m_processor.machinePreview(m_browseItem); sound && !sound->pcm.empty())
			{
				int peak = 0;
				for(const auto v : sound->pcm)
					peak = std::max(peak, std::abs(static_cast<int>(v)));
				const double ms = 1000.0 * static_cast<double>(sound->pcm.size()) / sound->rate;
				fact(4, Icon::Decay, "length", juce::String(juce::roundToInt(ms)), "ms");
				fact(5, Icon::Level, "peak", peak > 0 ? juce::String(20 * std::log10(peak / 32768.0), 1)
					: juce::String::fromUTF8("\xe2\x88\x92inf"), "dB");
			}
			fact(0, Icon::Choice, "type", m.family == Family::Off ? juce::String("\xe2\x80\x93")
				: juce::String(names::typeName(names::type(m))).toLowerCase());
			fact(1, Icon::Choice, "family", family ? juce::String(family).toLowerCase() : juce::String("\xe2\x80\x93"));
			fact(2, Icon::Wave, "plays", m.family == Family::Off ? juce::String("\xe2\x80\x93")
				: names::playsSamples(m) ? juce::String("samples") : juce::String("synthesis"));
			juce::StringArray on;
			for(int t = 0; t < 16; ++t)
				if(choiceOf(*trackParameter("machine", t)) == m_browseItem)
					on.add(juce::String(t + 1));
			fact(3, Icon::Choice, "plays on", on.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93")
				: on.joinIntoString(" "));
			break;
		}
		default:
		{
			const auto& e = browseEntry(m_browseItem);
			const auto& lib = m_processor.sampleLibrary();
			const bool set = e.folder == SampleLibrary::SetFolder, factory = e.folder == SampleLibrary::FactoryFolder;
			const auto source = factory ? juce::String("factory") : set ? juce::String("in this set")
				: lib.sources()[static_cast<size_t>(e.folder)].name;
			large(e.name, juce::String(SampleLibrary::typeName(e.type)).toLowerCase() + juce::String::fromUTF8(
				"  \xc2\xb7  ") + source);
			playButton("as the Locker holds it");
			drawing();
			const double seconds = e.rate > 0 ? static_cast<double>(e.length) / e.rate : 0;
			fact(0, Icon::Decay, "length", seconds < 1 ? juce::String(juce::roundToInt(seconds * 1000))
				: juce::String(seconds, 2), seconds < 1 ? "ms" : "s");
			fact(1, Icon::Bit, "rate", juce::String(e.rate / 1000, 1), "kHz");
			fact(2, Icon::Choice, "channels", e.channels == 1 ? "mono" : e.channels == 2 ? "stereo"
				: juce::String(e.channels));
			fact(3, Icon::Level, "size", bytesText(e.bytes));
			// Guessed by its name or its sound until the user sets it, a click on it
			fact(4, Icon::Choice, e.typeFrom == SampleLibrary::TypeFrom::User ? "type" : "type, guessed",
				juce::String(SampleLibrary::typeName(e.type)).toLowerCase());
			fact(5, Icon::Choice, "source", source);
			juce::StringArray on;
			for(int t = 0; t < 16; ++t)
				if(m_processor.sampleFingerprint(t) == e.fingerprint)
					on.add(juce::String(t + 1));
			fact(6, Icon::Choice, "plays on", on.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93")
				: on.joinIntoString(" "));
			fact(7, Icon::Choice, "file", factory ? "slot " + e.fingerprint.fromFirstOccurrenceOf(":", false, false)
				: set ? juce::String("none, the set holds it") : e.file.getFileName());
			break;
		}
		}
	}
}
