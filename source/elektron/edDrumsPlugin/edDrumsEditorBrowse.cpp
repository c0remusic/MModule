#include "edDrumsEditorBrowse.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"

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
		constexpr float BrowsePutX = 16, BrowseWordsX = 900, BrowseTargetX = 900;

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

	float BrowsePage::titleY() const
	{
		return m_tree == 3 ? BrowseLineC + 30 : BrowseLineA + 30;
	}

	int BrowsePage::rowsShown() const
	{
		return static_cast<int>((674 - (titleY() + 14)) / BrowseRowH);
	}

	juce::Rectangle<float> BrowsePage::rowBox(const int _row) const
	{
		return {sx(8), sy(titleY() + 14 + static_cast<float>(_row) * BrowseRowH), (1398.0f - 16) / 3,
			(BrowseRowH - 4) / 3};
	}

	juce::Rectangle<int> BrowsePage::rowsArea() const
	{
		return m_host.toPx(rowBox(0).getUnion(rowBox(rowsShown() - 1)));
	}

	juce::Rectangle<int> BrowsePage::treeArea(const int _tree) const
	{
		return m_host.toPx(libraryBox(juce::jlimit(0, 4, _tree)));
	}

	juce::Rectangle<int> BrowsePage::rowArea(const int _row) const
	{
		return m_detail ? juce::Rectangle<int>() : m_host.toPx(rowBox(_row));
	}

	juce::Rectangle<int> BrowsePage::playArea(const int _row) const
	{
		if(m_detail)
			return m_host.toPx(BrowsePlay);
		const auto r = rowBox(_row);
		return m_host.toPx({r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3});
	}

	juce::Rectangle<int> BrowsePage::sortArea(const int _column) const
	{
		const auto columns = listColumns();
		if(m_detail || _column < 0 || _column >= static_cast<int>(columns.size()))
			return {};
		const auto& c = columns[static_cast<size_t>(_column)];
		return m_host.toPx({sx(c.x), sy(titleY()) - 4, Painter::textWidth(c.title + " ^", Px{12}, 600) + 1, 5});
	}

	juce::Rectangle<int> BrowsePage::backArea() const
	{
		return m_detail ? m_host.toPx(BrowseBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> BrowsePage::listenArea() const
	{
		return m_detail ? juce::Rectangle<int>() : m_host.toPx(listenBox());
	}

	juce::Rectangle<float> BrowsePage::listenBox() const
	{
		const float w = Painter::textWidth("listen while choosing off", Px{14}, 600) + 1;
		return {sx(1382) - w, sy(BrowseLineA) - 4.5f, w, 6};
	}

	std::vector<juce::Rectangle<float>> BrowsePage::categoryBoxes() const
	{
		return Painter::wordBoxes(sx(16), sy(BrowseLineA), filters(), Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> BrowsePage::gestureBoxes() const
	{
		const auto cats = categoryBoxes();
		const float x = cats.empty() ? sx(16) : cats.back().getRight() + 30.0f / 3;
		return Painter::wordBoxes(x, sy(BrowseLineA), LockerGestures, Px{14}, WordGap);
	}

	std::vector<juce::Rectangle<float>> BrowsePage::familyBoxes() const
	{
		juce::StringArray families{"all"};
		for(const auto& f : machineFamilies())
			families.add(f.toLowerCase());
		return Painter::wordBoxes(sx(16), sy(BrowseLineB), families, Px{14}, WordGap);
	}

	juce::Rectangle<int> BrowsePage::machineFamilyArea(const int _chip) const
	{
		const auto boxes = familyBoxes();
		return m_detail || m_tree != 3 || _chip < 0 || _chip >= static_cast<int>(boxes.size())
			? juce::Rectangle<int>() : m_host.toPx(boxes[static_cast<size_t>(_chip)]);
	}

	juce::Rectangle<int> BrowsePage::machineSourceArea(const int _chip) const
	{
		const auto boxes = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
		return m_detail || m_tree != 3 || _chip < 0 || _chip > 2 ? juce::Rectangle<int>()
			: m_host.toPx(boxes[static_cast<size_t>(_chip)]);
	}

	std::vector<juce::String> BrowsePage::machineFamilies() const
	{
		std::vector<juce::String> families;
		for(const auto& m : processor().machines())
			if(const char* f = names::family(m); f && std::find(families.begin(), families.end(), f) == families.end())
				families.emplace_back(f);
		return families;
	}

	std::vector<int> BrowsePage::machineList() const
	{
		const auto& machines = processor().machines();
		const auto families = machineFamilies();
		const juce::String family = m_machineFamily >= 0 && m_machineFamily < static_cast<int>(families.size())
			? families[static_cast<size_t>(m_machineFamily)] : juce::String();
		std::vector<int> list;
		for(size_t i = 0; i < machines.size(); ++i)
		{
			const auto& m = machines[i];
			if(m_filter > 0 && static_cast<int>(names::type(m)) != m_filter - 1)
				continue;
			if(family.isNotEmpty() && family != juce::String(names::family(m)))
				continue;
			if(m_machineSource && (m.family == Family::Off || names::playsSamples(m) != (m_machineSource == 2)))
				continue;
			list.push_back(static_cast<int>(i));
		}
		return list;
	}

	juce::Rectangle<int> BrowsePage::buttonArea(const Button _button) const
	{
		const auto word = [&](const std::vector<Word>& _words, const int _action)
		{
			for(const auto& w : _words)
				if(w.action == _action)
					return m_host.toPx(w.box);
			return juce::Rectangle<int>();
		};
		switch(_button)
		{
		case Button::AddFolder:
		case Button::ImportPack:
			if(m_detail || m_tree != 2)
				return {};
			return m_host.toPx(gestureBoxes()[_button == Button::AddFolder ? 0 : 1]);
		case Button::Type:
			return m_detail && samples() && m_item >= 0 ? m_host.toPx(factBox(4)) : juce::Rectangle<int>();
		case Button::Rename: return m_detail ? word(footWords(), 0) : juce::Rectangle<int>();
		case Button::Remove: return m_detail ? word(footWords(), 1) : juce::Rectangle<int>();
		case Button::Load: return m_detail ? word(footWords(), 2) : juce::Rectangle<int>();
		}
		return {};
	}

	juce::Rectangle<int> BrowsePage::segmentArea(const int _segment) const
	{
		const auto boxes = categoryBoxes();
		return m_detail || _segment < 0 || _segment >= static_cast<int>(boxes.size()) ? juce::Rectangle<int>()
			: m_host.toPx(boxes[static_cast<size_t>(_segment)]);
	}

	std::vector<int> BrowsePage::listed() const
	{
		std::vector<int> list;
		if(m_tree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				if(!processor().kitSlot(i).empty())
					list.push_back(i);
			return list;
		}
		if(m_tree == 1)
		{
			const auto& sounds = processor().trackSounds().entries();
			for(size_t i = 0; i < sounds.size(); ++i)
				if(m_search.isEmpty() || sounds[i].name.containsIgnoreCase(m_search)
					|| processor().trackSoundMachine(sounds[i]).containsIgnoreCase(m_search))
					list.push_back(static_cast<int>(i));
			return list;
		}
		if(m_tree == 3)
			return machineList();
		// The sources' entries, then FACTORY's, then IN THIS SET's (browseEntry): ALL and the types hold the first two
		const auto& entries = processor().sampleLibrary().entries();
		const auto& factory = processor().factorySamples();
		const int segment = lockerSegment();
		const auto add = [&](const SampleLibrary::Entry& _e, const size_t _index)
		{
			if(m_search.isEmpty() || _e.name.containsIgnoreCase(m_search))
				list.push_back(static_cast<int>(_index));
		};
		if(segment == SetSegment)
		{
			const auto& set = processor().setSamples();
			for(size_t i = 0; i < set.size(); ++i)
				add(set[i], entries.size() + factory.size() + i);
			return list;
		}
		for(size_t i = 0; i < entries.size() + factory.size(); ++i)
		{
			const auto& e = i < entries.size() ? entries[i] : factory[i - entries.size()];
			if(m_tree == 4 ? m_filter > 0 && static_cast<int>(e.type) != m_filter - 1
				: segment != AllSegment
					&& e.folder != (segment == FactorySegment ? SampleLibrary::FactoryFolder : segment))
				continue;
			add(e, i);
		}
		return list;
	}

	std::vector<int> BrowsePage::lockerSegments() const
	{
		std::vector<int> segments{AllSegment};
		const int sources = static_cast<int>(processor().sampleLibrary().sources().size());
		for(int s = 0; s < std::min(sources, BrowseFolderSegments); ++s)
			segments.push_back(s);
		if(!processor().factorySamples().empty())
			segments.push_back(FactorySegment);
		if(!processor().setSamples().empty())
			segments.push_back(SetSegment);
		return segments;
	}

	int BrowsePage::lockerSegment() const
	{
		if(m_tree != 2)
			return AllSegment;
		const auto segments = lockerSegments();
		return m_filter >= 0 && m_filter < static_cast<int>(segments.size())
			? segments[static_cast<size_t>(m_filter)] : AllSegment;
	}

	const SampleLibrary::Entry& BrowsePage::entryAt(const int _index) const
	{
		const auto& entries = processor().sampleLibrary().entries();
		const auto& factory = processor().factorySamples();
		const auto i = static_cast<size_t>(_index);
		return i < entries.size() ? entries[i] : i < entries.size() + factory.size() ? factory[i - entries.size()]
			: processor().setSamples()[i - entries.size() - factory.size()];
	}

	juce::StringArray BrowsePage::filters() const
	{
		juce::StringArray filters;
		if(m_tree == 3)
		{
			filters.add("all");
			for(int t = 0; t < names::Types; ++t)
				filters.add(juce::String(names::typeName(static_cast<names::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_tree == 4)
		{
			filters.add("all");
			for(int t = 0; t < SampleLibrary::Types; ++t)
				filters.add(juce::String(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t))).toLowerCase());
			return filters;
		}
		if(m_tree != 2)
			return filters;
		// A source's name cut to 16 characters: the line holds several
		const auto& sources = processor().sampleLibrary().sources();
		for(const int s : lockerSegments())
			filters.add(s == AllSegment ? juce::String("all") : s == FactorySegment ? juce::String("factory")
				: s == SetSegment ? juce::String("in this set") : sources[static_cast<size_t>(s)].name.substring(0,
					16));
		return filters;
	}

	std::vector<BrowsePage::Column> BrowsePage::listColumns() const
	{
		switch(m_tree)
		{
		case 0: return {{"name", 52}, {"slot", 420}, {"saved", 520}, {"state", 840}};
		case 1: return {{"name", 52}, {"machine", 420}, {"saved", 680}};
		case 3: return {{"name", 52}, {"type", 420}, {"family", 520}, {"plays", 680}, {"on Track", 1150}};
		default: return {{"name", 52}, {"type", 420}, {"source", 520}, {"length", 840}, {"rate", 940}, {"channels",
			1030},
			{"on Track", 1150}};
		}
	}

	std::vector<BrowsePage::Row> BrowsePage::listRows() const
	{
		const double text = std::numeric_limits<double>::quiet_NaN();
		std::vector<Row> rows;
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", -1));
		const auto& machines = processor().machines();
		const auto& library = processor().sampleLibrary();
		for(const int entry : listed())
		{
			Row r;
			r.entry = entry;
			switch(m_tree)
			{
			case 0:
			{
				const auto& s = processor().kitSlot(entry);
				const bool played = entry == processor().currentKit();
				r.cells = {s.name, slotNumber(entry), s.written.toString(true, true, false), played
					? (processor().kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
						: juce::String("playing"))
					: juce::String()};
				r.keys = {text, static_cast<double>(entry), static_cast<double>(s.written.toMilliseconds()), played
					? 0.0 : 1.0};
				break;
			}
			case 1:
			{
				const auto& e = processor().trackSounds().entries()[static_cast<size_t>(entry)];
				r.cells = {e.name, sentence(processor().trackSoundMachine(e)), e.written.toString(true, true, false)};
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
					if(choiceOf(*m_host.trackParameter("machine", t)) == entry)
					{
						r.track = t;
						r.keys[4] = t;
						break;
					}
				break;
			}
			default:
			{
				const auto& e = entryAt(entry);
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
					if(processor().sampleFingerprint(t) == e.fingerprint)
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
		if(m_sort >= 0 && !rows.empty() && m_sort < rows.front().cells.size())
		{
			const auto k = static_cast<size_t>(m_sort);
			std::stable_sort(rows.begin(), rows.end(), [this, k](const Row& _a, const Row& _b)
			{
				const double a = _a.keys[k], b = _b.keys[k];
				const int d = std::isnan(a) || std::isnan(b)
					? _a.cells[static_cast<int>(k)].compareNatural(_b.cells[static_cast<int>(k)])
					: (a < b ? -1 : a > b ? 1 : 0);
				return m_sortUp ? d < 0 : d > 0;
			});
		}
		return rows;
	}

	bool BrowsePage::playable() const
	{
		return m_tree == 1 || m_tree == 3 || samples();
	}

	bool BrowsePage::valid(const int _entry) const
	{
		if(_entry < 0)
			return m_tree == 2;
		switch(m_tree)
		{
		case 0: return _entry < Processor::KitSlots && !processor().kitSlot(_entry).empty();
		case 1: return _entry < static_cast<int>(processor().trackSounds().entries().size());
		case 3: return _entry < static_cast<int>(processor().machines().size());
		default:
			return _entry < static_cast<int>(processor().sampleLibrary().entries().size()
				+ processor().factorySamples().size() + processor().setSamples().size());
		}
	}

	bool BrowsePage::sounding(const int _entry) const
	{
		if(processor().auditionProgress() < 0 || !playable())
			return false;
		if(m_tree == 3)
			return m_auditionRef == "machine:" + juce::String(_entry);
		if(m_tree == 1)
			return m_auditionFile == processor().trackSounds().entries()[static_cast<size_t>(_entry)].file;
		const auto& e = entryAt(_entry);
		return e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file;
	}

	const Sample* BrowsePage::soundOf(const int _entry) const
	{
		// A machine's rendered apart (ticket 08); another's, what the audition played of it
		if(m_tree == 3)
			return processor().machinePreview(_entry);
		const auto* heard = processor().auditioned();
		if(!heard || heard->pcm.empty() || !playable())
			return nullptr;
		if(m_tree == 1)
			return m_auditionFile == processor().trackSounds().entries()[static_cast<size_t>(_entry)].file ? heard
				: nullptr;
		const auto& e = entryAt(_entry);
		return (e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file) ? heard : nullptr;
	}

	std::vector<int> BrowsePage::machinesWanted() const
	{
		// The machine opened first, then the rows shown, then the rest in the rows' order
		std::vector<int> wanted;
		if(m_detail && m_item >= 0)
			wanted.push_back(m_item);
		const int shown = rowsShown();
		for(int i = 0; i < shown && m_scroll + i < static_cast<int>(m_rows.size()); ++i)
			wanted.push_back(m_rows[static_cast<size_t>(m_scroll + i)].entry);
		for(const auto& r : m_rows)
			wanted.push_back(r.entry);
		return wanted;
	}

	void BrowsePage::playEntry(const int _entry)
	{
		if(!playable())
			return;
		// A second press on what plays stops it
		if(sounding(_entry))
		{
			processor().stopAudition();
			m_host.redraw();
			return;
		}
		if(m_tree == 3)
		{
			if(!processor().auditionMachine(_entry))
			{
				m_host.toast(processor().machinePreview(_entry) ? "No sound at its defaults"
					: "Its sound is on its way");
				return;
			}
			m_auditionRef = "machine:" + juce::String(_entry);
			m_auditionFile = juce::File();
			m_host.redraw();
		}
		else if(m_tree == 1)
			auditionSound(processor().trackSounds().entries()[static_cast<size_t>(_entry)].file);
		else
			audition(entryAt(_entry));
	}

	void BrowsePage::putEntry(const int _entry)
	{
		switch(m_tree)
		{
		case 0:
			processor().loadKit(_entry);
			return;
		case 1:
			m_host.loadTrackSound(m_host.track(),
				processor().trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = m_host.trackParameter("machine", -1);
			m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			return;
		}
		default:
		{
			m_host.putSample(entryAt(_entry));
			return;
		}
		}
	}

	void BrowsePage::dropEntry(const int _entry)
	{
		const int k = m_host.dropTrack();
		if(k < 0)
			return;
		switch(m_tree)
		{
		case 0:
			return;
		case 1:
			m_host.loadTrackSound(k, processor().trackSounds().entries()[static_cast<size_t>(_entry)].file);
			return;
		case 3:
		{
			auto* p = m_host.trackParameter("machine", k);
			m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			return;
		}
		default:
		{
			m_host.dropSample(k, entryAt(_entry));
			return;
		}
		}
	}

	void BrowsePage::show(const int _tree)
	{
		m_tree = juce::jlimit(0, 4, _tree);
		m_item = -1;
		m_scroll = m_filter = 0;
		m_machineFamily = -1;
		m_machineSource = 0;
		m_removeArmed = AllSegment;
		m_detail = false;
		m_sort = -1;
		m_sortUp = true;
	}

	void BrowsePage::choose(const int _tree)
	{
		show(_tree);
		m_host.pageChanged();
	}

	void BrowsePage::open(const int _entry)
	{
		m_item = _entry;
		m_detail = _entry >= 0 || m_tree == 2;
		m_host.pageChanged();
	}

	void BrowsePage::showMachine(const int _machine)
	{
		m_tree = 3;
		m_filter = 0;
		m_machineFamily = -1;
		m_machineSource = 0;
		m_detail = false;
		m_sort = -1;
		m_item = _machine;
		m_scroll = juce::jlimit(0, std::max(0, static_cast<int>(processor().machines().size()) - 15), m_item - 8);
	}

	void BrowsePage::showSamples()
	{
		// The Locker's samples, unless it lists samples already (SAMPLES BY TYPE)
		if(!samples())
		{
			m_tree = 2;
			m_filter = 0;
			m_scroll = 0;
			m_sort = -1;
		}
		m_item = -1;
		m_detail = false;
	}

	void BrowsePage::showLocker()
	{
		m_tree = 2;
		m_filter = 0;
		m_item = -1;
		m_scroll = 0;
		m_detail = false;
		m_sort = -1;
	}

	void BrowsePage::search(const juce::String& _text)
	{
		m_search = _text;
		m_item = -1;
		m_scroll = 0;
	}

	void BrowsePage::scroll(const int _rows, const bool _rowsOnly)
	{
		m_scroll = juce::jlimit(0, std::max(0, count() - rowsShown()), m_scroll + _rows);
		m_scrolling = _rowsOnly;
	}

	int BrowsePage::takeOpener()
	{
		const int opener = m_opener;
		m_opener = -1;
		return opener;
	}

	void BrowsePage::putOpened(const int _entry)
	{
		m_detail = false;
		putEntry(_entry);
	}

	juce::String BrowsePage::dragged() const
	{
		if(m_drag < 0)
			return {};
		const auto at = static_cast<size_t>(m_drag);
		auto& p = processor();
		if(m_tree == 1)
			return at < p.trackSounds().entries().size() ? p.trackSounds().entries()[at].name : "";
		if(m_tree == 3)
		{
			const auto* c = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", -1));
			return c && at < static_cast<size_t>(c->choices.size()) ? c->choices[static_cast<int>(at)].toUpperCase()
				: juce::String();
		}
		return at < p.sampleLibrary().entries().size() + p.factorySamples().size() + p.setSamples().size()
			? entryAt(m_drag).name : "";
	}

	juce::String BrowsePage::key() const
	{
		juce::String key;
		key << m_item << "/" << m_scroll << "/" << m_tree << "/" << m_filter << "/" << m_machineFamily << "/"
			<< m_machineSource << "/" << m_search << "/" << (m_detail ? 1 : 0) << "," << m_sort << ","
			<< (m_sortUp ? 1 : 0);
		return key;
	}

	juce::String BrowsePage::contentKey() const
	{
		juce::String key;
		auto& p = processor();
		// The LOCKER: FACTORY, IN THIS SET, the source whose REMOVE asks again, the walks ended
		if(samples())
			key << p.factorySamples().size() << "," << p.setSamples().size() << "," << m_removeArmed << ","
				<< static_cast<int>(p.imports()) << "/";
		// The rows (built by the layout): what each Track plays, their ON TRACK; KITS' a row each Slot that holds a
		// Kit, the one played and whether it was edited
		for(int t = 0; t < 16; ++t)
			key << p.sampleFingerprint(t) << "," << choiceOf(*m_host.trackParameter("machine", t)) << ",";
		if(m_tree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				key << (p.kitSlot(i).empty() ? "0" : "1");
			key << p.currentKit() << (p.kitDiffers() ? "e" : "");
		}
		return key;
	}

	std::vector<int> BrowsePage::order() const
	{
		std::vector<int> order;
		for(const auto& r : listRows())
			order.push_back(r.entry);
		return order;
	}

	void BrowsePage::audition(const juce::File& _file)
	{
		juce::String error;
		if(!processor().auditionSample(_file, error))
			m_host.toast(error, true);
		m_auditionFile = _file;
		m_auditionRef.clear();
		m_host.redraw();
	}

	void BrowsePage::audition(const SampleLibrary::Entry& _entry)
	{
		if(_entry.folder >= 0)
		{
			audition(_entry.file);
			return;
		}
		juce::String error;
		const bool played = _entry.folder == SampleLibrary::SetFolder
			? processor().auditionSetSample(_entry.fingerprint, error)
			: processor().auditionFactorySample(
				_entry.fingerprint.fromFirstOccurrenceOf(":", false, false).getIntValue(), error);
		if(!played)
			m_host.toast(error, true);
		m_auditionFile = juce::File();
		m_auditionRef = _entry.fingerprint;
		m_host.redraw();
	}

	void BrowsePage::auditionSound(const juce::File& _file)
	{
		if(!processor().auditionTrackSound(_file))
			m_host.toast(_file.getFileNameWithoutExtension() + " could not be read", true);
		m_auditionFile = _file;
		m_auditionRef.clear();
		m_host.redraw();
	}

	juce::Rectangle<float> BrowsePage::targetBox() const
	{
		if(m_tree == 0)
			return {};
		const float x = sx(BrowseTargetX) + Painter::textWidth("for", Px{12}) + 1;
		return Painter::wordBoxes(x, sy(31), {"Track " + juce::String(m_host.track() + 1)}, Px{12}, WordGap)[0];
	}

	void BrowsePage::drawTarget(Painter& _p) const
	{
		const auto box = targetBox();
		if(box.isEmpty())
			return;
		const auto track = "Track " + juce::String(m_host.track() + 1);
		_p.text(sx(BrowseTargetX), sy(31), "for", Px{12}, look::mid);
		_p.text(box.getX(), sy(31), track, Px{12}, look::ink, 600);
		_p.text(box.getX() + Painter::textWidth(track, Px{12}, 600) + 2, sy(31),
			sentence(m_host.machineName(m_host.track())), Px{12}, look::mid);
	}

	juce::Rectangle<int> BrowsePage::targetArea() const
	{
		return m_host.toPx(targetBox());
	}

	bool BrowsePage::onShownTrack() const
	{
		if(!m_detail || m_item < 0 || m_host.pickingStep() >= 0 || m_host.pickingLayer())
			return false;
		const int t = m_host.track();
		if(m_tree == 3)
			return choiceOf(*m_host.trackParameter("machine", t)) == m_item;
		return samples() && processor().sampleFingerprint(t) == entryAt(m_item).fingerprint;
	}

	std::vector<BrowsePage::Word> BrowsePage::footWords() const
	{
		// 0 RENAME, 1 REMOVE SOURCE or KEEP IN LOCKER, 2 PUT ON TRACK (or LOAD KIT, LOCK ON STEP, LOAD ON LAYER)
		std::vector<Word> words;
		const auto add = [&](const int _action, const juce::String& _label, const float _x, const Px _size)
		{
			const auto box = Painter::wordBoxes(sx(_x), sy(692 - 18), {_label}, _size, WordGap)[0];
			words.push_back({_action, _label, box});
		};
		if(!m_detail)
			return words;
		if(m_item < 0)
		{
			// A source's card: RENAME a folder's; REMOVE a folder's, FACTORY's where the Locker keeps it
			const int s = lockerSegment();
			if(s >= 0)
				add(0, "rename", BrowsePutX, Px{16});
			if(s >= 0 || (s == FactorySegment && processor().libraryFromWords()))
				add(1, m_removeArmed == s ? "remove source?" : "remove source", s >= 0 ? 110 : BrowsePutX, Px{16});
			return words;
		}
		const int step = m_host.pickingStep();
		const juce::String put = m_tree == 0 ? "load kit" : step >= 0 && samples()
			? "lock on step " + juce::String(step + 1) : m_host.pickingLayer() && samples() ? "load on layer"
			: (onShownTrack() ? "on Track " : "load on Track ") + juce::String(m_host.track() + 1);
		add(2, put, BrowsePutX, Px{20});
		if(samples())
		{
			const bool set = entryAt(m_item).folder == SampleLibrary::SetFolder;
			if(!set)
				add(0, "rename", BrowseWordsX, Px{16});
			else
				add(1, "keep in Locker", BrowseWordsX, Px{16});
		}
		return words;
	}

	void BrowsePage::build()
	{
		for(int tree = 0; tree < 5; ++tree)
		{
			Hit library;
			library.r = libraryBox(tree);
			library.click = [this, tree] { choose(tree); };
			m_host.addHit(std::move(library));
		}
		// FOR TRACK n: the Tracks in its place, each by its machine; one chosen is the Track shown, where loads go
		if(const auto box = targetBox(); !box.isEmpty())
		{
			Hit target;
			target.r = box;
			target.click = [this, box]
			{
				juce::StringArray tracks;
				for(int t = 0; t < 16; ++t)
					tracks.add("Track " + juce::String(t + 1) + "  " + sentence(m_host.machineName(t)));
				m_host.select(box.getX(), 0, tracks, [this](const int _t) { return _t == m_host.track(); },
					[this](const int _t) { m_host.showTrack(_t); });
				const float end = box.getRight() + 2
					+ Painter::textWidth(sentence(m_host.machineName(m_host.track())), Px{12});
				m_host.selectInPlace("for", sx(BrowseTargetX), sy(31), 12,
					{sx(BrowseTargetX), sy(31) - 5, end - sx(BrowseTargetX), 7});
			};
			m_host.addHit(std::move(target));
		}
		// The wheel's flag, this layout's alone
		const bool scrolling = m_scrolling;
		m_scrolling = false;
		// The Locker scanned once Browse shows it
		if(samples())
			processor().sampleLibrary().scanOnce();
		if(m_detail && !valid(m_item))
			m_detail = false;
		// What the page shows changes: the Kits, the audition and where it stands, the Track's sample and machine, the
		// Locker's scan and import
		m_host.watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			uint64_t h = mix(0, static_cast<uint64_t>(processor().currentKit() + 1));
			h = mix(h, processor().kitDiffers() ? 1 : 0);
			h = mix(h, reinterpret_cast<uintptr_t>(processor().auditioned()));
			h = mix(h, processor().auditionProgress() < 0 ? 0 : 1);
			for(int t = 0; t < 16; ++t)
			{
				h = mix(h, static_cast<uint64_t>(processor().sampleFingerprint(t).hashCode64()));
				h = mix(h, static_cast<uint64_t>(choiceOf(*m_host.trackParameter("machine", t))));
			}
			h = mix(h, processor().sampleLibrary().scanning() ? 1 : 0);
			h = mix(h, static_cast<uint64_t>(processor().importing() ? 1 : 0));
			h = mix(h, processor().sampleLibrary().generation());
			// A machine's sound rendered: the detail's facts (the list's drawings have their own watch)
			if(m_tree == 3 && m_detail)
				h = mix(h, reinterpret_cast<uintptr_t>(processor().machinePreview(m_item)));
			for(int i = 0; i < Processor::KitSlots; ++i)
				h = mix(h, static_cast<uint64_t>(processor().kitSlot(i).written.toMilliseconds()));
			return h;
		});

		// Where the audition stands, a frame each: the rows' drawings, or the detail's play and drawing
		const auto progress = [this] { return static_cast<uint64_t>(juce::roundToInt(processor().auditionProgress()
			* 400) + 1); };
		if(m_detail)
		{
			m_host.watch(BrowsePlay.getUnion(BrowseDrawing), progress);
			{
				Hit back;
				back.r = BrowseBack;
				back.click = [this] { m_detail = false; m_removeArmed = AllSegment; };
				m_host.addHit(std::move(back));
			}
			for(const auto& w : footWords())
			{
				Hit word;
				word.r = w.box;
				switch(w.action)
				{
				case 0:
					word.click = [this]
					{
						if(m_item >= 0)
						{
							const auto fingerprint = entryAt(m_item).fingerprint;
							m_host.rename(BrowseName, entryAt(m_item).name,
								[this, fingerprint](const juce::String& _name)
								{
									if(!processor().sampleLibrary().renameSample(fingerprint, _name))
										m_host.toast("The name could not be kept", true);
								});
							return;
						}
						const int s = lockerSegment();
						m_host.rename(BrowseName, processor().sampleLibrary().sources()[static_cast<size_t>(s)].name,
							[this, s](const juce::String& _n)
							{
								if(!processor().sampleLibrary().renameSource(s, _n))
									m_host.toast("The name could not be kept", true);
							});
					};
					break;
				case 1:
					word.click = [this]
					{
						if(m_item >= 0)
						{
							// KEEP IN LOCKER one of the set
							const auto& e = entryAt(m_item);
							const auto name = e.name;
							juce::String error;
							if(!processor().keepInLocker(e.fingerprint, error))
							{
								m_host.toast(error, true);
								return;
							}
							m_filter = m_scroll = 0;
							m_item = -1;
							m_detail = false;
							m_host.toast(name + " kept in the Locker, in FROM SETS");
							return;
						}
						// REMOVE SOURCE, a second click where it erases the Locker's copy
						const int s = lockerSegment();
						auto& library = processor().sampleLibrary();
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
						const bool removed = s == FactorySegment ? processor().removeFactory()
							: library.removeSource(s);
						if(!removed)
						{
							m_host.toast(name + " could not be removed", true);
							return;
						}
						m_filter = m_scroll = 0;
						m_detail = false;
						m_host.toast(erases ? name + " left the Locker, its copy erased"
							: name + " left the Locker, its files stay on the disk");
					};
					break;
				default:
					word.click = [this] { if(!onShownTrack()) putEntry(m_item); };	// a state once loaded
					break;
				}
				m_host.addHit(std::move(word));
			}
			if(m_item < 0)
				return;
			// The large play, the drawing replays; a sample's TYPE: a click opens the types, the one chosen kept as the
			// user's, by fingerprint, a factory sample's too; one of the set has no file to keep it by
			if(playable())
			{
				for(const auto& r : {BrowsePlay, BrowseDrawing})
				{
					Hit play;
					play.r = r;
					play.click = [this] { playEntry(m_item); };
					m_host.addHit(std::move(play));
				}
			}
			if(samples() && entryAt(m_item).folder != SampleLibrary::SetFolder)
			{
				const auto fingerprint = entryAt(m_item).fingerprint;
				Hit type;
				type.r = factBox(4);
				type.click = [this, fingerprint]
				{
					juce::StringArray types;
					for(int t = 0; t < SampleLibrary::Types; ++t)
						types.add(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t)));
					const auto b = factBox(4);
					m_host.select(b.getX() + 58.0f / 3, 0, types, [this, fingerprint](const int _t)
					{
						const auto* e = processor().sampleLibrary().find(fingerprint);
						for(const auto& f : processor().factorySamples())
							if(f.fingerprint == fingerprint)
								e = &f;
						return e && static_cast<int>(e->type) == _t;
					}, [this, fingerprint](const int _t)
					{
						if(!processor().sampleLibrary().setType(fingerprint, static_cast<SampleLibrary::Type>(_t)))
							m_host.toast("The type could not be kept", true);
					});
					// In the fact's place: its name kept, the types under it from where its value starts (ticket 40)
					m_host.selectInPlace("type", b.getX() + 20, b.getY() + 16.0f / 3, 14, b);
				};
				m_host.addHit(std::move(type));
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
				if(m_tree == 2 && m_filter == i && i > 0)
				{
					m_item = -1;
					m_detail = true;
					return;
				}
				m_filter = i;
				m_scroll = 0;
				m_removeArmed = AllSegment;
			};
			m_host.addHit(std::move(cat));
		}
		if(m_tree == 2)
		{
			const auto gestures = gestureBoxes();
			for(int i = 0; i < 2; ++i)
			{
				Hit gesture;
				gesture.r = gestures[static_cast<size_t>(i)];
				gesture.click = [this, i] { m_host.chooseFolder(i == 1); };
				m_host.addHit(std::move(gesture));
			}
		}
		if(m_tree == 3)
		{
			const auto families = familyBoxes();
			for(size_t i = 0; i < families.size(); ++i)
			{
				Hit family;
				family.r = families[i];
				family.click = [this, i] { m_machineFamily = static_cast<int>(i) - 1; m_scroll = 0; };
				m_host.addHit(std::move(family));
			}
			const auto sources = Painter::wordBoxes(sx(16), sy(BrowseLineC), MachineSources, Px{14}, WordGap);
			for(int i = 0; i < 3; ++i)
			{
				Hit source;
				source.r = sources[static_cast<size_t>(i)];
				source.click = [this, i] { m_machineSource = i; m_scroll = 0; };
				m_host.addHit(std::move(source));
			}
		}
		{
			Hit listen;
			listen.r = listenBox();
			listen.click = [this] { m_listenChoosing = !m_listenChoosing; m_host.redraw(); };
			m_host.addHit(std::move(listen));
		}
		// The columns' titles: a click sorts by one, a second the other way
		const auto columns = listColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			Hit sort;
			sort.r = {sx(columns[static_cast<size_t>(c)].x), sy(titleY()) - 4,
				Painter::textWidth(columns[static_cast<size_t>(c)].title + " ^", Px{12}, 600) + 1, 5};
			sort.click = [this, c]
			{
				m_sortUp = m_sort == c ? !m_sortUp : true;
				m_sort = c;
				m_scroll = 0;
			};
			m_host.addHit(std::move(sort));
		}
		// The rows: a click opens the entry (and plays it while LISTEN WHILE CHOOSING is on), a double-click puts it on
		// the Track shown, a drag onto a Track there. Choosing a step's sample (pickStep): the pointer over a row
		// plays it. The play triangle plays it without leaving the list
		// The rows, built once a layout (but the wheel's, which keeps them): a frame draws them as they are
		if(!scrolling)
			m_rows = listRows();
		const auto& rows = m_rows;
		const bool picking = m_host.pickingStep() >= 0 && samples();
		// The rows' drawings: where the audition stands, and each machine's sound as it is rendered (the screen whole
		// repainted at each of them)
		m_host.watch({sx(250), sy(titleY() + 14), 140.0f / 3, static_cast<float>(rowsShown()) * BrowseRowH / 3},
			[this, progress]
			{
				uint64_t h = progress();
				if(m_tree == 3)
					for(int i = 0; i < rowsShown() && m_scroll + i < static_cast<int>(m_rows.size()); ++i)
						h = mix(h, reinterpret_cast<uintptr_t>(processor().machinePreview(
							m_rows[static_cast<size_t>(m_scroll + i)].entry)));
				return h;
			});
		const int shown = rowsShown();
		m_scroll = juce::jlimit(0, std::max(0, static_cast<int>(rows.size()) - shown), m_scroll);
		for(int i = 0; i < shown && m_scroll + i < static_cast<int>(rows.size()); ++i)
		{
			const int entry = rows[static_cast<size_t>(m_scroll + i)].entry;
			Hit row;
			row.r = rowBox(i);
			row.click = [this, entry]
			{
				m_opener = entry;
				if(m_listenChoosing && !sounding(entry))
					playEntry(entry);
				open(entry);
			};
			if(picking)
				row.hover = [this, entry]
				{
					if(m_item == entry)
						return;
					m_item = entry;
					playEntry(entry);
				};
			row.doubleClick = [this, entry] { putEntry(entry); };
			if(m_tree != 0)
			{
				row.drag = [this, entry](float, float) { m_drag = entry; };
				row.end = [this, entry]
				{
					m_drag = -1;
					dropEntry(entry);
				};
			}
			m_host.addHit(std::move(row));
			if(playable())
			{
				Hit play;
				const auto r = rowBox(i);
				play.r = {r.getX() + 4.0f / 3, r.getY() + 4.0f / 3, 28.0f / 3, 28.0f / 3};
				play.click = [this, entry] { m_item = entry; playEntry(entry); };
				if(picking)
					play.hover = [this, entry]
					{
						if(m_item == entry)
							return;
						m_item = entry;
						playEntry(entry);
					};
				m_host.addHit(std::move(play));
			}
		}
	}

	void BrowsePage::draw(Painter& _p)
	{
		m_host.drawTop(_p, "Browse");
		drawTarget(_p);
		const auto accent = look::blue;
		if(m_detail && valid(m_item))
		{
			drawDetail(_p);
			return;
		}
		_p.words(sx(130), sy(31), BrowseLibraries, m_tree, Px{14}, accent, WordGap);
		// The categories, the Locker's gestures, Machines' families and sources
		const auto cats = filters();
		if(!cats.isEmpty())
			_p.words(sx(16), sy(BrowseLineA), cats, m_filter, Px{14}, accent, WordGap);
		if(m_tree == 2)
		{
			const auto g = gestureBoxes();
			const bool reading = processor().importing();
			_p.words(g[0].getX(), sy(BrowseLineA), reading ? juce::StringArray{"reading the folder"} : LockerGestures,
				-1,
				Px{14}, accent, WordGap);
		}
		if(m_tree == 3)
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
		const float hy = titleY();
		const auto columns = listColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			const bool on = c == m_sort;
			const auto title = columns[static_cast<size_t>(c)].title + (on ? juce::String::fromUTF8(m_sortUp
				? " \xe2\x96\xb4" : " \xe2\x96\xbe") : juce::String());
			_p.text(sx(columns[static_cast<size_t>(c)].x), sy(hy), title, Px{12}, on ? look::ink : look::mid,
				on ? 600 : 500);
		}
		_p.line(sx(8), sy(hy + 8), sx(1390), sy(hy + 8), look::hair, 0.33f);

		const auto& rows = m_rows;
		const int shown = rowsShown();
		const float progress = processor().auditionProgress();
		for(int i = 0; i < shown && m_scroll + i < static_cast<int>(rows.size()); ++i)
		{
			const auto& row = rows[static_cast<size_t>(m_scroll + i)];
			const auto b = rowBox(i);
			// A row this paint does not redraw: its cut texts and its drawing's columns, each a pass over the sound,
			// cost the page whole at every LED of the plates
			if(_p.misses(b))
				continue;
			const float y = b.getY();
			const bool sel = row.entry == m_item, playing = sounding(row.entry);
			if(sel)
				_p.rect(b.getX(), y, b.getWidth(), b.getHeight(), juce::Colour(0xff0F0F10), 2);
			// The play triangle, or two bars while it plays
			if(playable())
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
			if(const auto* sound = soundOf(row.entry); sound && !sound->pcm.empty())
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
			const auto& library = processor().sampleLibrary();
			const juce::String why = m_tree == 0 ? "No Kit saved: save one on the Kits page."
				: m_tree == 1 ? (m_search.isNotEmpty() ? "Nothing matches."
					: "No sound saved: save the Track's sound on the Kits page.")
				: m_tree == 3 ? "No machine of these."
				: library.sources().empty() && processor().factorySamples().empty()
					? "Drop a folder of samples here, or add folder." : library.scanning() ? "Scanning the Locker."
				: m_search.isEmpty() ? "No WAV, AIFF or FLAC file here." : "Nothing matches.";
			_p.text(sx(52), sy(hy + 40), why, Px{14}, look::mid);
		}
	}

	void BrowsePage::drawDetail(Painter& _p)
	{
		const auto accent = look::blue;
		const auto library = BrowseLibraries[m_tree];
		_p.text(sx(110), sy(31), library, Px{16}, look::ink, 600);
		_p.text(BrowseBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all ") + library, Px{14}, look::mid);
		const auto words = footWords();
		for(const auto& w : words)
		{
			const bool put = w.action == 2;
			_p.text(w.box.getX(), sy(692 - 18), w.label, put ? Px{20} : Px{16}, w.label.endsWith("?") ? look::red
				: put && onShownTrack() ? accent : put ? look::ink : look::mid, put ? 600 : 500);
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
			if(sounding(m_item))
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
			_p.text(sx(88), sy(210), sounding(m_item) ? "stop" : "play", Px{16}, look::ink, 600);
			_p.text(sx(88), sy(230), _sub, Px{14}, look::mid);
		};
		const auto drawing = [&]
		{
			const auto r = BrowseDrawing;
			if(const auto* sound = soundOf(m_item); sound && !sound->pcm.empty())
			{
				drawWave(_p, r.getX(), r.getCentreY(), r.getWidth(), r.getHeight(), sound->pcm, accent);
				if(sounding(m_item))
					_p.rect(r.getX() + r.getWidth() * processor().auditionProgress(), r.getY(), 2.0f / 3, r.getHeight(),
						look::ink);
			}
			else
				_p.text(r.getCentreX(), r.getCentreY(), m_tree != 3 ? "play to see its sound"
					: soundOf(m_item) ? "no sound at its defaults" : "its sound on its way", Px{14},
						look::low,
					500, Align::Centre);
			_p.line(sx(420), sy(341), sx(1382), sy(341), look::hair, 0.5f);
		};
		// The name large, up to the drawing where there is one
		const auto large = [&](const juce::String& _name, const juce::String& _sub)
		{
			const bool drawn = m_item >= 0 && playable();
			const float w = (drawn ? 400.0f - 16 : 1382.0f - 16) / 3;
			auto name = _name;
			while(name.length() > 1 && Painter::thinWidth(name, Px{64}) > w)
				name = name.dropLastCharacters(1);
			if(!m_host.renaming())
				_p.thin(sx(16), sy(112), name, Px{64}, look::ink);
			_p.text(sx(16), sy(142), _sub, Px{14}, look::mid);
		};

		if(m_item < 0)
		{
			// A source's card
			const auto& lib = processor().sampleLibrary();
			const int s = lockerSegment();
			std::array<int, SampleLibrary::Types> types{};
			int64_t bytes = 0;
			const auto list = listed();
			for(const int i : list)
			{
				const auto& e = entryAt(i);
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
			const juce::String kind = s == FactorySegment ? (processor().libraryFromWords()
				? "the factory bank, kept by the Locker" : "the factory bank, read from your flash image")
				: s == SetSegment ? "the samples this set holds; keep one in the Locker from its detail"
				: s == AllSegment ? "every source" : erases ? "imported: the Locker keeps a copy"
				: "linked: its files stay where they are";
			large(name, kind);
			const int64_t space = s == FactorySegment ? processor().factoryBytes() : bytes;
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

		switch(m_tree)
		{
		case 0:
		{
			const auto& s = processor().kitSlot(m_item);
			const bool played = m_item == processor().currentKit();
			large(s.name, played ? (processor().kitDiffers() ? juce::String::fromUTF8("playing \xc2\xb7 edited")
				: juce::String("playing")) : juce::String("not playing"));
			fact(0, Icon::Choice, "slot", slotNumber(m_item));
			fact(1, Icon::Delay, "saved", s.written.toString(true, true, false));
			break;
		}
		case 1:
		{
			const auto& e = processor().trackSounds().entries()[static_cast<size_t>(m_item)];
			large(e.name, sentence(processor().trackSoundMachine(e)));
			playButton("as it was saved");
			drawing();
			fact(0, Icon::Choice, "machine", sentence(processor().trackSoundMachine(e)));
			fact(1, Icon::Delay, "saved", e.written.toString(true, true, false));
			fact(2, Icon::Choice, "file", e.file.getFileName());
			break;
		}
		case 3:
		{
			// Its Hit rendered apart (ticket 08): at its defaults, velocity 127
			const auto& m = processor().machines()[static_cast<size_t>(m_item)];
			const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", -1));
			const char* family = names::family(m);
			large(choice ? sentence(choice->choices[m_item]) : juce::String(),
				family ? juce::String(family).toLowerCase() : juce::String());
			playButton("at its defaults, velocity 127");
			drawing();
			if(const auto* sound = processor().machinePreview(m_item); sound && !sound->pcm.empty())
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
				if(choiceOf(*m_host.trackParameter("machine", t)) == m_item)
					on.add(juce::String(t + 1));
			fact(3, Icon::Choice, "plays on", on.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x93")
				: on.joinIntoString(" "));
			break;
		}
		default:
		{
			const auto& e = entryAt(m_item);
			const auto& lib = processor().sampleLibrary();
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
				if(processor().sampleFingerprint(t) == e.fingerprint)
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
