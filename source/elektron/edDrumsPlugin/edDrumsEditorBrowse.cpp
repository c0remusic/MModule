#include "edDrumsEditorBrowse.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"

// The Library page: its geometry, its areas for tests, its rows, its words and what they do, its drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;
	using Align = Painter::Align;

	namespace
	{
		// The mockup's pixels in the pages' mm, its grid and the Pattern page's rows, which the Library takes
		float vx(const float _px) { return v25(_px) - PageDX; }
		float vy(const float _px) { return v25(_px) - PageDY; }
		constexpr float M = 16, C = 116, G = 16, RowH = 26, HeadBase = 77, TitleBase = 124;
		constexpr float colX(const int _i) { return M + static_cast<float>(_i) * (C + G); }
		constexpr float span(const int _n) { return static_cast<float>(_n) * C + static_cast<float>(_n - 1) * G; }
		constexpr float rowY(const int _r) { return 136 + static_cast<float>(_r) * 32; }
		constexpr int RowsShown = 16;
		float px(const float _mm) { return _mm / v25(1); }

		const juce::StringArray Trees{"kits", "track sounds", "locker", "machines", "samples"};
		constexpr int LockerFolders = 7;
		const juce::StringArray MachineSources{"all", "synthesis", "samples"};
		// The first column's filters, under the libraries: a rule, its name, a filter every 24 px
		constexpr float FiltersBase = rowY(5) + 18;
		// The band (libraryDetail()): its rule at 664, the entry's name and its words at 690, its sound from 704
		constexpr float BandY = 664, BandBase = BandY + 26, WaveY = BandY + 40, WaveH = 44;

		juce::Rectangle<float> treeBox(const int _tree)
		{
			return wordHitV25(vx(M), vy(rowY(_tree) + 18), Painter::widthV25(Trees[_tree], 15, 600), 15);
		}
		juce::Rectangle<float> filterBox(const int _i)
		{
			return {vx(M), vy(FiltersBase + 42 + 24 * static_cast<float>(_i) - 17), v25(C), v25(24)};
		}
		juce::Rectangle<float> rowBox(const int _row)
		{
			return {vx(colX(1) - 8), vy(rowY(_row) - 3), v25(1584 - colX(1) + 8), v25(RowH + 6)};
		}
		juce::Rectangle<float> playBox(const int _row)
		{
			return {vx(colX(1) - 4), vy(rowY(_row)), v25(20), v25(RowH)};
		}
		juce::Rectangle<float> nameField() { return {vx(M), vy(BandBase - 20), v25(400), v25(26)}; }
		juce::Rectangle<float> waveBox() { return {vx(M), vy(WaveY), v25(1568), v25(WaveH)}; }

		juce::String lengthText(const int64_t _frames, const double _rate)
		{
			const double s = _rate > 0 ? static_cast<double>(_frames) / _rate : 0;
			return juce::String(s, 2) + " s";
		}

		// What an audition played, _w mm wide about _mid, _h high: min and max a column 0.8 mm apart
		void drawWave(const Painter& _p, const float _x, const float _mid, const float _w, const float _h,
			const std::vector<int16_t>& _pcm, const juce::Colour _colour)
		{
			const int columns = static_cast<int>(_w / 0.8f);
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
				const float x = _x + static_cast<float>(col) * 0.8f + 0.4f;
				_p.line(x, _mid - static_cast<float>(hi) / 32768.0f * _h / 2, x,
					_mid - static_cast<float>(lo) / 32768.0f * _h / 2 + 0.2f, _colour, 0.8f);
			}
		}

		// Words laid from _x, gap _gap px, at the head's baseline, 13 px
		std::vector<juce::Rectangle<float>> headBoxes(float _x, const juce::StringArray& _words, const float _gap)
		{
			std::vector<juce::Rectangle<float>> boxes;
			for(const auto& w : _words)
			{
				const float width = Painter::widthV25(w, 13, 600);
				boxes.push_back(wordHitV25(vx(_x), vy(HeadBase), width, 13));
				_x += px(width) + _gap;
			}
			return boxes;
		}
	}

	// ---- geometry and areas ----

	juce::Rectangle<int> BrowsePage::treeArea(const int _tree) const
	{
		return m_host.toPx(treeBox(juce::jlimit(0, 4, _tree)));
	}

	juce::Rectangle<int> BrowsePage::rowArea(const int _row) const
	{
		return m_host.toPx(rowBox(_row));
	}

	juce::Rectangle<int> BrowsePage::rowsArea() const
	{
		// With the count over them at the grid's right end, which the scroll changes
		return m_host.toPx(rowBox(0).getUnion(rowBox(RowsShown - 1)).getUnion({vx(colX(9)), vy(TitleBase - 14),
			v25(span(3)), v25(18)}));
	}

	juce::Rectangle<int> BrowsePage::playArea(const int _row) const
	{
		return playable() ? m_host.toPx(playBox(_row)) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> BrowsePage::sortArea(const int _column) const
	{
		const auto columns = listColumns();
		if(_column < 0 || _column >= static_cast<int>(columns.size()))
			return {};
		const auto& c = columns[static_cast<size_t>(_column)];
		return m_host.toPx(wordHitV25(vx(colX(c.col) + (_column ? 0 : 18)), vy(TitleBase),
			Painter::widthV25(c.title + " ^", 12, 600), 12));
	}

	juce::Rectangle<float> BrowsePage::listenBox() const
	{
		return {vx(colX(8)), vy(HeadBase - 17), v25(44) + Painter::widthV25("off", 13, 600), v25(26)};
	}

	juce::Rectangle<int> BrowsePage::listenArea() const
	{
		return m_host.toPx(listenBox());
	}

	std::vector<juce::Rectangle<float>> BrowsePage::sourceBoxes() const
	{
		return headBoxes(colX(5) + px(Painter::widthV25("plays", 13)) + 10, MachineSources, 14);
	}

	juce::Rectangle<float> BrowsePage::familyBox() const
	{
		const auto families = machineFamilies();
		const auto word = m_machineFamily < 0 ? juce::String("all")
			: families[static_cast<size_t>(m_machineFamily)].toLowerCase();
		return wordHitV25(vx(colX(10) + 48), vy(HeadBase), Painter::widthV25(word, 13, 600), 13);
	}

	juce::Rectangle<int> BrowsePage::familyArea() const
	{
		return m_tree == 3 ? m_host.toPx(familyBox()) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> BrowsePage::machineSourceArea(const int _chip) const
	{
		return m_tree != 3 || _chip < 0 || _chip > 2 ? juce::Rectangle<int>()
			: m_host.toPx(sourceBoxes()[static_cast<size_t>(_chip)]);
	}

	juce::Rectangle<int> BrowsePage::segmentArea(const int _segment) const
	{
		return _segment < 0 || _segment >= segments() ? juce::Rectangle<int>() : m_host.toPx(filterBox(_segment));
	}

	juce::Rectangle<int> BrowsePage::padArea(const int _track) const
	{
		return m_host.toPx(padBox(juce::jlimit(0, 15, _track)));
	}

	juce::Rectangle<int> BrowsePage::buttonArea(const Button _button) const
	{
		if(_button == Button::Type)
		{
			for(const auto& f : fields())
				if(f.name.startsWith("type"))
					return samples() && entryAt(m_item).folder != SampleLibrary::SetFolder ? m_host.toPx(f.box)
						: juce::Rectangle<int>();
			return {};
		}
		for(const auto& words : {headWords(), bandWords()})
			for(const auto& w : words)
				if(w.button == _button)
					return m_host.toPx(w.box);
		return {};
	}

	// ---- the lists ----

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
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", -1));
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
			if(m_search.isNotEmpty() && choice && !choice->choices[static_cast<int>(i)].containsIgnoreCase(m_search))
				continue;
			list.push_back(static_cast<int>(i));
		}
		return list;
	}

	std::vector<int> BrowsePage::listed() const
	{
		std::vector<int> list;
		if(m_tree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				if(const auto& s = processor().kitSlot(i); !s.empty()
					&& (m_search.isEmpty() || s.name.containsIgnoreCase(m_search)))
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
		// The sources' entries, then FACTORY's, then IN THIS SET's (entryAt): ALL and the types hold the first two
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
		for(int s = 0; s < std::min(sources, LockerFolders); ++s)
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
		const auto& sources = processor().sampleLibrary().sources();
		for(const int s : lockerSegments())
			filters.add(s == AllSegment ? juce::String("all") : s == FactorySegment ? juce::String("factory")
				: s == SetSegment ? juce::String("in this set") : sources[static_cast<size_t>(s)].name);
		return filters;
	}

	std::vector<BrowsePage::Column> BrowsePage::listColumns() const
	{
		switch(m_tree)
		{
		case 0: return {{"name", 1}, {"slot", 4}, {"saved", 5}, {"state", 7}};
		case 1: return {{"name", 1}, {"machine", 4}, {"saved", 6}};
		case 3: return {{"name", 1}, {"type", 4}, {"family", 5}, {"plays", 7}, {"on track", 9}};
		default: return {{"name", 1}, {"type", 4}, {"source", 5}, {"length", 7}, {"rate", 8}, {"channels", 9},
			{"on track", 10}};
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
					? (processor().kitDiffers() ? juce::String("playing, edited") : juce::String("playing"))
					: juce::String()};
				r.keys = {text, static_cast<double>(entry), static_cast<double>(s.written.toMilliseconds()), played
					? 0.0 : 1.0};
				break;
			}
			case 1:
			{
				const auto& e = processor().trackSounds().entries()[static_cast<size_t>(entry)];
				r.cells = {e.name, processor().trackSoundMachine(e).toLowerCase(),
					e.written.toString(true, true, false)};
				r.keys = {text, text, static_cast<double>(e.written.toMilliseconds())};
				break;
			}
			case 3:
			{
				const auto& m = machines[static_cast<size_t>(entry)];
				const char* family = names::family(m);
				r.cells = {choice ? choice->choices[entry].toLowerCase() : juce::String(), m.family == Family::Off
					? juce::String() : juce::String(names::typeName(names::type(m))).toLowerCase(),
					family ? juce::String(family).toLowerCase() : juce::String(), m.family == Family::Off
						? juce::String()
					: names::playsSamples(m) ? juce::String("samples") : juce::String("synthesis"), juce::String()};
				r.keys = {text, text, text, text, 99.0};
				for(int t = 0; t < 16; ++t)
					if(choiceOf(*m_host.trackParameter("machine", t)) == entry)
						r.tracks.push_back(t);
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
						r.tracks.push_back(t);
				break;
			}
			}
			if(!r.tracks.empty())
				r.keys.back() = r.tracks.front();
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

	const BrowsePage::Row* BrowsePage::chosenRow() const
	{
		for(const auto& r : m_rows)
			if(r.entry == m_item)
				return &r;
		return nullptr;
	}

	std::vector<int> BrowsePage::order() const
	{
		std::vector<int> order;
		for(const auto& r : listRows())
			order.push_back(r.entry);
		return order;
	}

	std::vector<int> BrowsePage::machinesWanted() const
	{
		std::vector<int> wanted;
		if(m_item >= 0)
			wanted.push_back(m_item);
		for(int i = 0; i < RowsShown && m_scroll + i < static_cast<int>(m_rows.size()); ++i)
			wanted.push_back(m_rows[static_cast<size_t>(m_scroll + i)].entry);
		for(const auto& r : m_rows)
			wanted.push_back(r.entry);
		return wanted;
	}

	// ---- the words ----

	std::vector<BrowsePage::Word> BrowsePage::headWords() const
	{
		// At the head's right: the Locker's ADD FOLDER at the eleventh column, IMPORT PACK ending the grid (samples
		// by type's too); the Kits' SAVE NEW and IMPORT; the Track sounds' SAVE TRACK n
		std::vector<Word> words;
		const auto right = [&](const Button _b, const juce::String& _label)
		{
			const float w = Painter::widthV25(_label, 13, 600);
			words.push_back({_b, _label, wordHitV25(vx(colX(11) + C) - w, vy(HeadBase), w, 13)});
		};
		const auto at = [&](const Button _b, const juce::String& _label)
		{
			words.push_back({_b, _label, wordHitV25(vx(colX(10)), vy(HeadBase), Painter::widthV25(_label, 13, 600),
				13)});
		};
		switch(m_tree)
		{
		case 0: at(Button::SaveNew, "save new"); right(Button::ImportKit, "import"); break;
		case 1: at(Button::SaveSound, "save track " + juce::String(m_host.track() + 1)); break;
		case 2: at(Button::AddFolder, processor().importing() ? "reading" : "add folder");
			right(Button::ImportPack, "import pack"); break;
		case 4: right(Button::ImportPack, "import pack"); break;
		default: break;
		}
		return words;
	}

	std::vector<BrowsePage::Word> BrowsePage::bandWords() const
	{
		// From the grid's right end leftwards, 24 apart: what the entry chosen does
		std::vector<Word> words;
		if(!chosenRow())
			return words;
		std::vector<std::pair<Button, juce::String>> acts;
		const auto armed = [this](const Button _b, const juce::String& _label)
		{
			return m_armed == static_cast<int>(_b) ? _label + "?" : _label;
		};
		if(m_tree == 0)
		{
			const int pattern = processor().currentPattern();
			acts.push_back({Button::PatternKit, processor().patternKit(pattern) == m_item
				? patternName(pattern) + " loads it" : "load at " + patternName(pattern)});
			acts.push_back({Button::SaveHere, armed(Button::SaveHere, "save here")});
			acts.push_back({Button::Rename, "rename"});
			acts.push_back({Button::Export, "export"});
			acts.push_back({Button::Delete, armed(Button::Delete, "delete")});
		}
		else
		{
			acts.push_back({Button::Play, sounding(m_item) ? "stop" : "play"});
			if(samples())
			{
				const auto& e = entryAt(m_item);
				if(e.folder == SampleLibrary::SetFolder)
					acts.push_back({Button::Remove, "keep in locker"});
				else
				{
					acts.push_back({Button::Rename, "rename"});
					if(e.folder >= 0 || (e.folder == SampleLibrary::FactoryFolder && processor().libraryFromWords()))
						acts.push_back({Button::Remove, armed(Button::Remove, "remove source")});
				}
			}
		}
		float x = 1584;
		for(auto it = acts.rbegin(); it != acts.rend(); ++it)
		{
			const float w = Painter::widthV25(it->second, 14, 600);
			x -= px(w);
			words.push_back({it->first, it->second, wordHitV25(vx(x), vy(BandBase), w, 14)});
			x -= 24;
		}
		return words;
	}

	std::vector<BrowsePage::Field> BrowsePage::fields() const
	{
		// After the name: each field but the name and ON TRACK, its name and its value, 16 apart
		std::vector<Field> fields;
		const auto* row = chosenRow();
		if(!row)
			return fields;
		const auto columns = listColumns();
		float x = M + px(Painter::widthV25(row->cells[0], 18, 600)) + 20;
		for(size_t c = 1; c < columns.size(); ++c)
		{
			const auto& v = row->cells[static_cast<int>(c)];
			if(columns[c].title == "on track" || v.isEmpty())
				continue;
			const auto& name = columns[c].title;
			const float vxAt = x + px(Painter::widthV25(name, 13)) + 4, w = Painter::widthV25(v, 13, 600);
			fields.push_back({name, v, wordHitV25(vx(vxAt), vy(BandBase), w, 13)});
			x = vxAt + px(w) + 16;
		}
		return fields;
	}

	// ---- what it does ----

	bool BrowsePage::playable() const
	{
		return m_tree != 0;
	}

	bool BrowsePage::valid(const int _entry) const
	{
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
		if(_entry < 0 || !valid(_entry) || processor().auditionProgress() < 0 || !playable())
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
		// A machine's rendered apart; another's, what the audition played of it
		if(_entry < 0 || !valid(_entry) || !playable())
			return nullptr;
		if(m_tree == 3)
			return processor().machinePreview(_entry);
		const auto* heard = processor().auditioned();
		if(!heard || heard->pcm.empty())
			return nullptr;
		if(m_tree == 1)
			return m_auditionFile == processor().trackSounds().entries()[static_cast<size_t>(_entry)].file ? heard
				: nullptr;
		const auto& e = entryAt(_entry);
		return (e.folder < 0 ? m_auditionRef == e.fingerprint : m_auditionFile == e.file) ? heard : nullptr;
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

	void BrowsePage::putEntry(const int _entry, const int _track)
	{
		m_item = _entry;
		switch(m_tree)
		{
		case 0:
			// A Kit replaces all 16: the second time it is asked
			if(m_confirm != _entry)
			{
				m_confirm = _entry;
				return;
			}
			m_confirm = -1;
			processor().loadKit(_entry);
			return;
		case 1:
			m_host.loadTrackSound(_track, processor().trackSounds().entries()[static_cast<size_t>(_entry)].file);
			break;
		case 3:
		{
			auto* p = m_host.trackParameter("machine", _track);
			m_host.setNormalised(*p, p->convertTo0to1(static_cast<float>(_entry)));
			break;
		}
		default:
			if(_track == m_host.track())
				m_host.putSample(entryAt(_entry));
			else
				m_host.dropSample(_track, entryAt(_entry));
			break;
		}
		if(_track != m_host.track() && m_host.pickingStep() < 0 && !m_host.pickingLayer())
			m_host.showTrack(_track);
	}

	bool BrowsePage::again(const Button _button, const juce::String& _what)
	{
		if(m_armed == static_cast<int>(_button))
		{
			m_armed = -1;
			return false;
		}
		m_armed = static_cast<int>(_button);
		m_host.toast("Click again to " + _what);
		return true;
	}

	void BrowsePage::act(const Button _button)
	{
		if(m_armed != static_cast<int>(_button))
			m_armed = -1;
		auto& p = processor();
		// The first empty Slot, -1 none: where SAVE NEW and IMPORT put a Kit
		const auto emptySlot = [&p]
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				if(p.kitSlot(i).empty())
					return i;
			return -1;
		};
		switch(_button)
		{
		case Button::AddFolder:
		case Button::ImportPack:
			m_host.chooseFolder(_button == Button::ImportPack);
			return;
		case Button::SaveSound:
			m_host.saveTrackSound();
			return;
		case Button::SaveNew:
		{
			const int slot = emptySlot();
			if(slot < 0)
				m_host.toast("Every slot holds a Kit: save over one", true);
			else if(p.saveKit(slot))
			{
				m_item = slot;
				m_host.toast("Saved in slot " + slotNumber(slot));
			}
			else
				m_host.toast("Slot " + slotNumber(slot) + " could not be written", true);
			return;
		}
		case Button::ImportKit:
		{
			const int slot = emptySlot();
			if(slot < 0)
			{
				m_host.toast("Every slot holds a Kit: delete one first", true);
				return;
			}
			m_host.chooseFile("Import a kit into slot " + slotNumber(slot), "*.edkit", false,
				[this, slot](const juce::File& _f)
				{
					if(processor().importKit(slot, _f))
					{
						m_item = slot;
						m_host.toast("Imported " + processor().kitSlot(slot).name + " in slot " + slotNumber(slot));
					}
					else
						m_host.toast(_f.getFileName() + " is not a kit", true);
				});
			return;
		}
		default:
			break;
		}
		const int entry = m_item;
		if(entry < 0 || !valid(entry))
			return;
		switch(_button)
		{
		case Button::Play:
			playEntry(entry);
			return;
		case Button::Rename:
			if(m_tree == 0)
			{
				m_host.rename(nameField(), p.kitSlot(entry).name, [this, entry](const juce::String& _name)
				{
					if(!processor().renameKit(entry, _name.substring(0, 16)))
						m_host.toast("Slot " + slotNumber(entry) + " could not be renamed", true);
				});
				return;
			}
			{
				const auto fingerprint = entryAt(entry).fingerprint;
				m_host.rename(nameField(), entryAt(entry).name, [this, fingerprint](const juce::String& _name)
				{
					if(!processor().sampleLibrary().renameSample(fingerprint, _name))
						m_host.toast("The name could not be kept", true);
				});
			}
			return;
		case Button::Remove:
		{
			const auto& e = entryAt(entry);
			if(e.folder == SampleLibrary::SetFolder)
			{
				// KEEP IN LOCKER one of the set
				const auto name = e.name;
				juce::String error;
				if(!p.keepInLocker(e.fingerprint, error))
				{
					m_host.toast(error, true);
					return;
				}
				m_filter = m_scroll = 0;
				m_item = -1;
				m_host.toast(name + " kept in the Locker, in FROM SETS");
				return;
			}
			// REMOVE SOURCE, the entry's: a second click where it erases the Locker's copy
			auto& library = p.sampleLibrary();
			const bool factory = e.folder == SampleLibrary::FactoryFolder;
			const auto name = factory ? juce::String("factory") : library.sources()[static_cast<size_t>(e.folder)].name;
			const bool erases = factory
				|| library.sources()[static_cast<size_t>(e.folder)].kind == SampleLibrary::Kind::Imported;
			if(erases && again(_button, "erase " + name + "'s copy"))
				return;
			m_armed = -1;
			const bool removed = factory ? p.removeFactory() : library.removeSource(e.folder);
			if(!removed)
			{
				m_host.toast(name + " could not be removed", true);
				return;
			}
			m_filter = m_scroll = 0;
			m_item = -1;
			m_host.toast(erases ? name + " left the Locker, its copy erased"
				: name + " left the Locker, its files stay on the disk");
			return;
		}
		case Button::SaveHere:
		{
			const auto& kit = p.kitSlot(entry);
			if(entry != p.currentKit() && again(_button, "save over " + kit.name))
				return;
			m_armed = -1;
			if(p.saveKit(entry))
				m_host.toast("Saved in slot " + slotNumber(entry));
			else
				m_host.toast("Slot " + slotNumber(entry) + " could not be written", true);
			return;
		}
		case Button::Export:
			m_host.chooseFile("Export kit " + slotNumber(entry), "*.edkit", true, [this, entry](const juce::File& _f)
			{
				const auto file = _f.withFileExtension(".edkit");
				if(processor().exportKit(entry, file))
					m_host.toast("Exported to " + file.getFileName());
				else
					m_host.toast(file.getFileName() + " could not be written", true);
			});
			return;
		case Button::Delete:
			if(again(_button, "empty slot " + slotNumber(entry)))
				return;
			if(p.clearKit(entry))
			{
				m_item = m_confirm = -1;
				m_host.toast("Slot " + slotNumber(entry) + " emptied");
			}
			else
				m_host.toast("Slot " + slotNumber(entry) + " could not be emptied", true);
			return;
		case Button::PatternKit:
		{
			// The pattern playing loads the Kit at its start; a second click: it keeps the Kit playing
			const int pattern = p.currentPattern();
			const bool bound = p.patternKit(pattern) == entry;
			p.setPatternKit(pattern, bound ? -1 : entry);
			m_host.toast(bound ? patternName(pattern) + " keeps the kit playing"
				: patternName(pattern) + " loads slot " + slotNumber(entry) + " at its start");
			return;
		}
		default:
			return;
		}
	}

	void BrowsePage::show(const int _tree)
	{
		m_tree = juce::jlimit(0, 4, _tree);
		m_item = m_confirm = m_armed = -1;
		m_scroll = m_filter = 0;
		m_machineFamily = -1;
		m_machineSource = 0;
		m_sort = -1;
		m_sortUp = true;
	}

	void BrowsePage::showMachine(const int _machine)
	{
		show(3);
		m_item = _machine;
		const auto order = this->order();
		const auto at = std::find(order.begin(), order.end(), _machine);
		m_scroll = juce::jlimit(0, std::max(0, static_cast<int>(order.size()) - RowsShown),
			static_cast<int>(at - order.begin()) - 8);
	}

	void BrowsePage::showSamples()
	{
		// The Locker's samples, unless it lists samples already (samples by type)
		if(!samples())
			show(2);
		m_item = -1;
	}

	void BrowsePage::showLocker()
	{
		show(2);
	}

	void BrowsePage::search(const juce::String& _text)
	{
		m_search = _text;
		m_item = -1;
		m_scroll = 0;
	}

	void BrowsePage::scroll(const int _rows, const bool _rowsOnly)
	{
		m_scroll = juce::jlimit(0, std::max(0, count() - RowsShown), m_scroll + _rows);
		m_scrolling = _rowsOnly;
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
			return c && at < static_cast<size_t>(c->choices.size()) ? c->choices[static_cast<int>(at)].toLowerCase()
				: juce::String();
		}
		return at < p.sampleLibrary().entries().size() + p.factorySamples().size() + p.setSamples().size()
			? entryAt(m_drag).name : "";
	}

	juce::String BrowsePage::key() const
	{
		juce::String key;
		key << m_item << "/" << m_scroll << "/" << m_tree << "/" << m_filter << "/" << m_machineFamily << "/"
			<< m_machineSource << "/" << m_search << "/" << m_sort << "," << (m_sortUp ? 1 : 0) << "/" << m_confirm
			<< "/" << m_armed << "/" << (m_listen ? 1 : 0);
		return key;
	}

	juce::String BrowsePage::contentKey() const
	{
		juce::String key;
		auto& p = processor();
		// The Locker: FACTORY, IN THIS SET, the walks ended
		if(samples())
			key << p.factorySamples().size() << "," << p.setSamples().size() << "," << static_cast<int>(p.imports())
				<< "," << static_cast<int>(p.sampleLibrary().generation()) << "/";
		// The rows (built by the layout): what each Track plays, their ON TRACK; the Kits' Slots, the one played and
		// whether it was edited; the pattern's Kit; the Track shown (SAVE TRACK n)
		for(int t = 0; t < 16; ++t)
			key << p.sampleFingerprint(t) << "," << choiceOf(*m_host.trackParameter("machine", t)) << ",";
		if(m_tree == 0)
		{
			for(int i = 0; i < Processor::KitSlots; ++i)
				key << static_cast<juce::int64>(p.kitSlot(i).written.toMilliseconds()) << ",";
			key << p.currentKit() << (p.kitDiffers() ? "e" : "") << "," << p.currentPattern() << ","
				<< p.patternKit(p.currentPattern());
		}
		if(m_tree == 1)
			key << static_cast<int>(p.trackSounds().generation()) << "," << m_host.track();
		key << "," << (p.importing() ? 1 : 0) << "," << (sounding(m_item) ? 1 : 0);
		return key;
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

	// ---- the layout ----

	void BrowsePage::build()
	{
		const bool scrolling = m_scrolling;
		m_scrolling = false;
		if(samples())
			processor().sampleLibrary().scanOnce();
		if(m_item >= 0 && !valid(m_item))
			m_item = m_confirm = -1;
		// The rows, built once a layout (but the wheel's, which keeps them), before the band's words that follow the
		// entry chosen among them
		if(!scrolling)
			m_rows = listRows();

		// The libraries: a click shows one, nothing chosen
		for(int tree = 0; tree < 5; ++tree)
		{
			Hit library;
			library.r = treeBox(tree);
			library.click = [this, tree] { show(tree); };
			m_host.addHit(std::move(library));
		}
		// The filters: a click chooses one; a Locker source chosen again renames it in place
		for(int i = 0; i < segments(); ++i)
		{
			Hit filter;
			filter.r = filterBox(i);
			filter.click = [this, i]
			{
				const int s = lockerSegment();
				if(m_tree == 2 && m_filter == i && s >= 0)
				{
					m_host.rename(filterBox(i), processor().sampleLibrary().sources()[static_cast<size_t>(s)].name,
						[this, s](const juce::String& _n)
						{
							if(!processor().sampleLibrary().renameSource(s, _n))
								m_host.toast("The name could not be kept", true);
						});
					return;
				}
				m_filter = i;
				m_scroll = 0;
				m_armed = -1;
			};
			m_host.addHit(std::move(filter));
		}
		// The head: LISTEN; Machines' sources and family; the library's words
		{
			Hit listen;
			listen.r = listenBox();
			listen.click = [this] { m_listen = !m_listen; m_armed = -1; };
			m_host.addHit(std::move(listen));
		}
		if(m_tree == 3)
		{
			const auto sources = sourceBoxes();
			for(int i = 0; i < 3; ++i)
			{
				Hit source;
				source.r = sources[static_cast<size_t>(i)];
				source.click = [this, i] { m_machineSource = i; m_scroll = 0; };
				m_host.addHit(std::move(source));
			}
			Hit family;
			family.r = familyBox();
			const int families = static_cast<int>(machineFamilies().size());
			family.click = [this, r = family.r]
			{
				juce::StringArray items{"all"};
				for(const auto& f : machineFamilies())
					items.add(f.toLowerCase());
				m_host.select(r.getX(), r.getBottom(), items,
					[this](const int _i) { return _i == m_machineFamily + 1; },
					[this](const int _i) { m_machineFamily = _i - 1; m_scroll = 0; m_host.pageChanged(); });
			};
			family.wheel = [this, families](const int _up)
			{
				m_machineFamily = juce::jlimit(-1, families - 1, m_machineFamily - _up);
				m_scroll = 0;
			};
			m_host.addHit(std::move(family));
		}
		for(const auto& words : {headWords(), bandWords()})
			for(const auto& w : words)
			{
				Hit word;
				word.r = w.box;
				word.click = [this, b = w.button] { act(b); };
				m_host.addHit(std::move(word));
			}
		// A sample's TYPE in the band: a click opens the types, the one chosen kept as the user's
		if(const auto type = buttonArea(Button::Type); !type.isEmpty())
			for(const auto& f : fields())
				if(f.name == "type")
				{
					const auto fingerprint = entryAt(m_item).fingerprint;
					Hit hit;
					hit.r = f.box;
					hit.click = [this, fingerprint, r = f.box]
					{
						juce::StringArray types;
						for(int t = 0; t < SampleLibrary::Types; ++t)
							types.add(juce::String(SampleLibrary::typeName(static_cast<SampleLibrary::Type>(t)))
								.toLowerCase());
						m_host.select(r.getX(), r.getBottom(), types, [this, fingerprint](const int _t)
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
					};
					m_host.addHit(std::move(hit));
				}
		// The columns' titles: a click sorts by one, a second the other way
		const auto columns = listColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			Hit sort;
			sort.r = wordHitV25(vx(colX(columns[static_cast<size_t>(c)].col) + (c ? 0 : 18)), vy(TitleBase),
				Painter::widthV25(columns[static_cast<size_t>(c)].title + " ^", 12, 600), 12);
			sort.click = [this, c]
			{
				m_sortUp = m_sort == c ? !m_sortUp : true;
				m_sort = c;
				m_scroll = 0;
				m_armed = -1;
			};
			m_host.addHit(std::move(sort));
		}

		// The rows: a click chooses the entry (and plays it while LISTEN is on), a double-click puts it on the Track
		// selected, a drag onto a pad there. Choosing a step's sample: the pointer over a row plays it
		const auto& rows = m_rows;
		const bool picking = m_host.pickingStep() >= 0 && samples();
		m_scroll = juce::jlimit(0, std::max(0, static_cast<int>(rows.size()) - RowsShown), m_scroll);
		for(int i = 0; i < RowsShown && m_scroll + i < static_cast<int>(rows.size()); ++i)
		{
			const int entry = rows[static_cast<size_t>(m_scroll + i)].entry;
			Hit row;
			row.r = rowBox(i);
			row.click = [this, entry]
			{
				if(m_item != entry)
					m_confirm = m_armed = -1;
				m_item = entry;
				if(m_listen && !sounding(entry))
					playEntry(entry);
			};
			if(picking)
				row.hover = [this, entry]
				{
					if(m_item == entry)
						return;
					m_item = entry;
					playEntry(entry);
				};
			row.doubleClick = [this, entry]
			{
				if(m_tree == 0)
					m_confirm = entry;
				putEntry(entry, m_host.track());
			};
			if(m_tree != 0)
			{
				row.drag = [this, entry](float, float) { m_drag = entry; };
				row.end = [this, entry]
				{
					m_drag = -1;
					if(const int k = m_host.dropTrack(); k >= 0)
						putEntry(entry, k);
				};
			}
			m_host.addHit(std::move(row));
			if(playable())
			{
				Hit play;
				play.r = playBox(i);
				play.click = [this, entry] { m_item = entry; playEntry(entry); };
				m_host.addHit(std::move(play));
			}
		}

		// The pads: with an entry chosen a click puts it there (a Kit frames all 16, a second click loads it);
		// nothing chosen, it selects its Track
		for(int k = 0; k < 16; ++k)
		{
			Hit pad;
			pad.r = padBox(k);
			pad.click = [this, k]
			{
				m_armed = -1;
				if(m_item >= 0 && chosenRow())
					putEntry(m_item, k);
				else
					m_host.showTrack(k);
			};
			m_host.addHit(std::move(pad));
			m_host.watch(padBox(k), [this, k, machine = m_host.trackParameter("machine", k)]
			{
				uint64_t h = mix(0, k == m_host.track() ? 1 : 0);
				h = mix(h, m_host.sounding(k) ? 1 : 0);
				h = mix(h, static_cast<uint64_t>(processor().trackColour(k)));
				h = mix(h, static_cast<uint64_t>(choiceOf(*machine)));
				return mix(h, reinterpret_cast<uintptr_t>(processor().trackSample(k)));
			});
		}

		// Where the audition stands, a frame each: the band's sound and its head, the rows' triangles; a machine's
		// sound rendered
		m_host.watch(waveBox(), [this]
		{
			uint64_t h = static_cast<uint64_t>(juce::roundToInt(processor().auditionProgress() * 800) + 1);
			h = mix(h, reinterpret_cast<uintptr_t>(processor().auditioned()));
			if(m_tree == 3)
				h = mix(h, reinterpret_cast<uintptr_t>(processor().machinePreview(m_item)));
			return h;
		});
		m_host.watch(playBox(0).getUnion(playBox(RowsShown - 1)), [this]
		{
			uint64_t h = 0;
			for(int i = 0; i < RowsShown && m_scroll + i < static_cast<int>(m_rows.size()); ++i)
				h = mix(h, sounding(m_rows[static_cast<size_t>(m_scroll + i)].entry) ? 1 : 0);
			return h;
		});
		m_host.watch({vx(M), vy(BandY), v25(1568), v25(BandBase + 8 - BandY)}, [this]
		{
			return static_cast<uint64_t>(sounding(m_item) ? 1 : 0);
		});
		if(samples())
			m_host.watch({vx(colX(10)), vy(HeadBase - 17), v25(span(2)), v25(26)}, [this]
			{
				return static_cast<uint64_t>(processor().importing() ? 1 : 0);
			});
	}

	// ---- the drawing ----

	void BrowsePage::draw(Painter& _p)
	{
		// The head: SEARCH's line (the field is the editor's), LISTEN, Machines' sources and family, the words
		_p.textV25(vx(M), vy(HeadBase), "search", 13, look::mid);
		_p.rect(vx(M + 52), vy(82), v25(span(3) - 52), v25(1), juce::Colour(0xff5A5A58));
		_p.textV25(vx(colX(8)), vy(HeadBase), "listen", 13, look::mid);
		_p.textV25(vx(colX(8) + 44), vy(HeadBase), m_listen ? "on" : "off", 13, m_listen ? look::ink : look::mid, 600);
		if(m_tree == 3)
		{
			_p.textV25(vx(colX(5)), vy(HeadBase), "plays", 13, look::mid);
			const auto boxes = sourceBoxes();
			for(int i = 0; i < 3; ++i)
			{
				const auto b = boxes[static_cast<size_t>(i)];
				const float w = Painter::widthV25(MachineSources[i], 13, 600), x = b.getCentreX() - w / 2;
				_p.textV25(x, vy(HeadBase), MachineSources[i], 13, i == m_machineSource ? look::ink : look::mid, 600);
				if(i == m_machineSource)
					_p.rect(x, vy(HeadBase + 3), w, v25(1), look::ink);
			}
			_p.textV25(vx(colX(10)), vy(HeadBase), "family", 13, look::mid);
			const auto families = machineFamilies();
			_p.textV25(vx(colX(10) + 48), vy(HeadBase), m_machineFamily < 0 ? juce::String("all")
				: families[static_cast<size_t>(m_machineFamily)].toLowerCase(), 13, look::ink, 600);
		}
		for(const auto& w : headWords())
			_p.textV25(w.box.getCentreX() - Painter::widthV25(w.label, 13, 600) / 2, vy(HeadBase), w.label, 13,
				look::ink, 600);

		// The first column: the libraries, the one shown underlined; its filters under a rule
		for(int t = 0; t < 5; ++t)
		{
			const bool on = t == m_tree;
			_p.textV25(vx(M), vy(rowY(t) + 18), Trees[t], 15, on ? look::ink : look::mid, 600);
			if(on)
				_p.rect(vx(M), vy(rowY(t) + 21), Painter::widthV25(Trees[t], 15, 600), v25(1), look::ink);
		}
		const auto cats = filters();
		if(!cats.isEmpty())
		{
			_p.rect(vx(M), vy(FiltersBase - 4), v25(C), v25(1), look::hair);
			_p.textV25(vx(M), vy(FiltersBase + 18), m_tree == 2 ? "source" : "type", 12, look::mid);
			for(int i = 0; i < cats.size(); ++i)
			{
				const bool on = i == m_filter;
				const float y = vy(FiltersBase + 42 + 24 * static_cast<float>(i));
				const auto word = fit(cats[i], 13, v25(C), on ? 600 : 500);
				if(!(on && m_host.renaming()))
					_p.textV25(vx(M), y, word, 13, on ? look::ink : look::mid, on ? 600 : 500);
				if(on)
					_p.rect(vx(M), y + v25(3), Painter::widthV25(word, 13, 600), v25(1), look::ink);
			}
		}

		// The columns' titles, the one sorted by in ink with its way; how many and which shown
		const auto columns = listColumns();
		for(int c = 0; c < static_cast<int>(columns.size()); ++c)
		{
			const bool on = c == m_sort;
			const auto title = columns[static_cast<size_t>(c)].title + (on ? juce::String::fromUTF8(m_sortUp
				? " \xe2\x86\x93" : " \xe2\x86\x91") : juce::String());
			_p.textV25(vx(colX(columns[static_cast<size_t>(c)].col) + (c ? 0 : 18)), vy(TitleBase), title, 12,
				on ? look::ink : look::mid, 600);
		}
		const auto& rows = m_rows;
		const int shown = std::min(RowsShown, static_cast<int>(rows.size()) - m_scroll);
		const auto count = rows.empty() ? juce::String("nothing found") : juce::String(m_scroll + 1) + "-"
			+ juce::String(m_scroll + shown) + " of " + juce::String(static_cast<int>(rows.size()));
		_p.textV25(vx(colX(11) + C) - Painter::widthV25(count, 12), vy(TitleBase), count, 12, look::mid);

		// The rows: the one chosen on a grey ground with an ink edge; the play triangle (two bars while it plays);
		// the name, its fields, the Tracks that play it in their colours
		for(int i = 0; i < shown; ++i)
		{
			const auto& row = rows[static_cast<size_t>(m_scroll + i)];
			const auto b = rowBox(i);
			if(_p.misses(b))
				continue;
			const float y = rowY(i);
			const bool sel = row.entry == m_item;
			if(sel)
			{
				_p.rect(b.getX(), b.getY(), b.getWidth(), b.getHeight(), juce::Colour(0xff1E1E1D));
				_p.rect(b.getX(), b.getY(), v25(3), b.getHeight(), look::ink);
			}
			if(playable())
			{
				const auto c = sel ? look::ink : look::low;
				if(sounding(row.entry))
				{
					_p.rect(vx(colX(1)), vy(y + 9), v25(3), v25(10), c);
					_p.rect(vx(colX(1) + 6), vy(y + 9), v25(3), v25(10), c);
				}
				else
					_p.textV25(vx(colX(1)), vy(y + 18), juce::String::fromUTF8("\xe2\x96\xb6"), 11, c);
			}
			for(int c = 0; c < static_cast<int>(columns.size()); ++c)
			{
				const auto& col = columns[static_cast<size_t>(c)];
				const float x = colX(col.col) + (c ? 0 : 18);
				if(col.title == "on track")
				{
					for(size_t m = 0; m < row.tracks.size() && m < 8; ++m)
					{
						const float bx = vx(x + static_cast<float>(m) * 28);
						const int t = row.tracks[m];
						_p.rect(bx, vy(y + 5), v25(22), v25(16), trackHue(processor().trackColour(t)).c[0], v25(2));
						_p.textV25(bx + v25(11), vy(y + 17), juce::String(t + 1), 11, look::black, 600, Align::Centre);
					}
					continue;
				}
				const float next = c + 1 < static_cast<int>(columns.size())
					? colX(columns[static_cast<size_t>(c + 1)].col) : colX(11) + C;
				const auto& text = row.cells[c];
				const bool ink = c == 0 || (col.title == "state" && text.isNotEmpty());
				_p.textV25(vx(x), vy(y + 18), fit(text, c ? 13.0f : 15.0f, v25(next - x - 12), c ? 500 : 600),
					c ? 13.0f : 15.0f, ink ? look::ink : look::mid, c ? 500 : 600);
			}
		}
		if(rows.empty())
		{
			const auto& library = processor().sampleLibrary();
			const juce::String why = m_tree == 0 ? (m_search.isEmpty() ? "No Kit saved: save new." : "Nothing matches.")
				: m_tree == 1 ? (m_search.isNotEmpty() ? "Nothing matches."
					: "No sound saved: save the Track's sound.")
				: m_tree == 3 ? "No machine of these."
				: library.sources().empty() && processor().factorySamples().empty()
					? "Drop a folder of samples here, or add folder." : library.scanning() ? "Scanning the Locker."
				: m_search.isEmpty() ? "No WAV, AIFF or FLAC file here." : "Nothing matches.";
			_p.textV25(vx(colX(1) + 18), vy(rowY(0) + 18), why, 15, look::mid);
		}

		// The band: its rule (ink with an entry chosen), the entry's name, its fields, its words, its sound and where
		// it plays
		const auto* row = chosenRow();
		_p.rect(vx(M), vy(BandY), v25(1568), v25(2), row ? look::ink : juce::Colour(0xff2A2A28));
		if(row)
		{
			if(!m_host.renaming())
				_p.textV25(vx(M), vy(BandBase), row->cells[0], 18, look::ink, 600);
			for(const auto& f : fields())
			{
				const float nameW = Painter::widthV25(f.name, 13);
				_p.textV25(f.box.getCentreX() - Painter::widthV25(f.value, 13, 600) / 2 - nameW - v25(4), vy(BandBase),
					f.name, 13, look::mid);
				_p.textV25(f.box.getCentreX() - Painter::widthV25(f.value, 13, 600) / 2, vy(BandBase), f.value, 13,
					look::ink, 600);
			}
			for(const auto& w : bandWords())
				_p.textV25(w.box.getCentreX() - Painter::widthV25(w.label, 14, 600) / 2, vy(BandBase), w.label, 14,
					w.label.endsWith("?") ? look::red : look::ink, 600);
			if(m_tree == 0 && m_confirm == m_item)
				_p.textV25(vx(M), vy(WaveY + 26), "a pad again replaces all 16 Tracks", 13, look::red);
			const auto wave = waveBox();
			if(const auto* sound = soundOf(m_item); sound && !sound->pcm.empty())
			{
				drawWave(_p, wave.getX(), wave.getCentreY(), wave.getWidth(), wave.getHeight(), sound->pcm,
					juce::Colour(0xff5A5A58));
				if(sounding(m_item))
					_p.rect(wave.getX() + wave.getWidth() * processor().auditionProgress(), wave.getY(), v25(2),
						wave.getHeight(), look::green);
			}
			else if(playable())
				_p.textV25(vx(M), vy(WaveY + 26), m_tree != 3 ? "play to see its sound"
					: soundOf(m_item) ? "no sound at its defaults" : "its sound on its way", 13, look::low);
		}

		// The pads: a Kit asked to load frames all 16, each with the machine it would play
		const bool confirm = m_tree == 0 && m_confirm >= 0 && m_confirm == m_item;
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", -1));
		for(int k = 0; k < 16; ++k)
		{
			const int machine = confirm ? processor().kitMachine(m_confirm, k) : -1;
			drawPad(_p, m_host, k, confirm, choice && machine >= 0 && machine < choice->choices.size()
				? choice->choices[machine].toLowerCase() : juce::String());
		}
	}
}
