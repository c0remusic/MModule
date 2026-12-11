#include "edDrumsEditorKits.h"

#include <cmath>

#include "edDrumsEditorScreen.h"
#include "edDrumsNames.h"
#include "edDrumsProcessor.h"

// The Kits page: the Bank's Slots as rows, or one's detail (ticket 06 of .scratch/lockstep-redesign): its geometry,
// its areas for tests, its words and what they do, its drawing
namespace elektron::drums
{
	using namespace ui;
	using namespace screen;

	// Kits in the v17 grammar (ticket 06 of .scratch/lockstep-redesign, mockup concepts/v17-kits.html, in its pixels).
	// The rows: the Bank's 64 Slots sixteen a page, each its number, its name, PLAYING and EDITED for the Kit played,
	// its sixteen machines drawn small. A Slot's detail: its name large, its sixteen Tracks on four rows of four, and
	// at the right in words what can be done: the Kit's LOAD, SAVE, RENAME; the pattern playing's LOAD KIT, KEEP KIT,
	// its IMPORT and EXPORT; the Kit's file; the Track shown's sound; DELETE. What loses something asks a second click
	namespace
	{
		constexpr int KitRows = 16, KitPages = Processor::KitSlots / KitRows;
		constexpr float KitRowH = 37, KitRowY0 = 46, KitSideX = 1190;

		juce::Rectangle<float> kitRowBox(const int _row)
		{
			return {sx(8), sy(KitRowY0 + static_cast<float>(_row) * KitRowH), (1398.0f - 16) / 3, (KitRowH - 4) / 3};
		}
		const juce::Rectangle<float> KitBack{sx(160), sy(17), 22, 7};
		const juce::Rectangle<float> KitName{sx(16), sy(56), 160, 22};
		juce::Rectangle<float> kitTrackBox(const int _track)
		{
			return {sx(16 + static_cast<float>(_track % 4) * 290), sy(176 + static_cast<float>(_track / 4) * 92),
				240.0f / 3, 76.0f / 3};
		}

		// A machine drawn by its type, small: a kick's falling sine, a snare's noise over a tone, a hat's short noise,
		// a clap's bursts, a tom's sine, a cymbal's long noise, a perc's ping, a synth's wave; nothing for none
		void drawMachine(const Painter& _p, const names::Type _type, const juce::Rectangle<float> _r,
			const juce::Colour _colour, const float _width)
		{
			const float x = _r.getX(), w = _r.getWidth(), c = _r.getCentreY(), a = _r.getHeight() / 2;
			const int n = std::max(24, juce::roundToInt(w * 4));
			const auto noise = [](const int _k)
			{
				const float s = std::sin(static_cast<float>(_k) * 12.9898f) * 43758.5453f;
				return (s - std::floor(s)) * 2 - 1;
			};
			const float tau = juce::MathConstants<float>::twoPi;
			std::vector<juce::Point<float>> pts;
			for(int k = 0; k <= n; ++k)
			{
				const float u = static_cast<float>(k) / static_cast<float>(n);
				float y = 0;
				switch(_type)
				{
				case names::Type::Kick: y = std::sin(tau * (6 * u - 4 * u * u)) * std::exp(-3 * u); break;
				case names::Type::Snare: y = (0.4f * std::sin(tau * 8 * u) + 0.6f * noise(k)) * std::exp(-5 * u); break;
				case names::Type::Hat: y = noise(k) * std::exp(-12 * u); break;
				case names::Type::Clap:
					y = noise(k) * (u < 0.3f ? std::exp(-30 * std::fmod(u, 0.1f)) : std::exp(-6 * (u - 0.3f)));
					break;
				case names::Type::Tom: y = std::sin(tau * 5 * u) * std::exp(-3 * u); break;
				case names::Type::Cymbal: y = noise(k) * std::exp(-1.5f * u); break;
				case names::Type::Perc: y = std::sin(tau * 10 * u) * std::exp(-8 * u); break;
				case names::Type::Synth:
				{
					const float p = std::fmod(u * 3, 1.0f);
					y = p < 0.5f ? p * 4 - 1 : 3 - p * 4;
					break;
				}
				case names::Type::Other: break;
				}
				pts.push_back({x + u * w, c - y * a * 0.9f});
			}
			_p.poly(pts, _colour, _width);
		}
	}

	juce::Rectangle<int> KitsPage::slotArea(const int _slot) const
	{
		if(m_detail || _slot / KitRows != m_page || _slot < 0)
			return {};
		return m_host.toPx(kitRowBox(_slot % KitRows));
	}

	juce::Rectangle<int> KitsPage::actionArea(const int _action) const
	{
		if(m_detail)
			for(const auto& w : words())
				if(w.action == _action)
					return m_host.toPx(w.box);
		return {};
	}

	juce::Rectangle<int> KitsPage::backArea() const
	{
		return m_detail ? m_host.toPx(KitBack) : juce::Rectangle<int>();
	}

	juce::Rectangle<int> KitsPage::pageArea(const int _page) const
	{
		return !m_detail && _page >= 0 && _page < KitPages ? m_host.toPx(pageDot(_page, KitPages).expanded(1))
			: juce::Rectangle<int>();
	}

	void KitsPage::show(const int _slot)
	{
		m_detail = _slot >= 0;
		if(m_detail)
		{
			m_sel = juce::jlimit(0, Processor::KitSlots - 1, _slot);
			m_page = m_sel / KitRows;
		}
		m_armed = -1;
	}

	void KitsPage::showPage(const int _page)
	{
		m_detail = false;
		m_page = juce::jlimit(0, KitPages - 1, _page);
		m_armed = -1;
	}

	void KitsPage::close()
	{
		m_detail = false;
		m_armed = -1;
	}

	void KitsPage::open(const int _slot)
	{
		show(_slot);
		m_host.pageChanged();
	}

	void KitsPage::turnTo(const int _page)
	{
		showPage(_page);
		m_host.pageChanged();
	}

	juce::String KitsPage::key() const
	{
		return juce::String(m_sel) + "," + juce::String(m_detail ? 1 : 0) + "," + juce::String(m_page) + ","
			+ juce::String(processor().kitSlot(m_sel).empty() ? 1 : 0);
	}

	std::vector<KitsPage::Word> KitsPage::words() const
	{
		// An empty Slot: SAVE HERE and IMPORT, the pattern's and the Track's
		const bool empty = processor().kitSlot(m_sel).empty();
		std::vector<Word> words;
		const auto line = [&](const float _baseline, const std::vector<std::pair<int, juce::String>>& _words)
		{
			juce::StringArray labels;
			std::vector<int> actions;
			for(const auto& [a, label] : _words)
			{
				if(empty && (a == KitLoad || a == KitRename || a == KitDelete || a == KitExport || a == KitPatternLoad))
					continue;
				actions.push_back(a);
				labels.add(label);
			}
			const auto boxes = Painter::wordBoxes(sx(KitSideX), sy(_baseline), labels, Px{16}, WordGap);
			for(size_t i = 0; i < boxes.size(); ++i)
				words.push_back({actions[i], labels[static_cast<int>(i)], boxes[i], sy(_baseline)});
		};
		line(222, {{KitLoad, "load"}, {KitSave, empty ? "save here" : "save"}, {KitRename, "rename"}});
		line(302, {{KitPatternLoad, "load kit"}, {KitPatternKeep, "keep kit"}});
		line(328, {{KitPatternImport, "import"}, {KitPatternExport, "export"}});
		line(408, {{KitImport, "import"}, {KitExport, "export"}});
		line(488, {{KitSoundSave, "save"}, {KitSoundLoad, "load"}});
		line(560, {{KitDelete, "delete"}});
		return words;
	}

	void KitsPage::build()
	{
		// Another instance's write, the sound changed, a Slot chosen, a word armed: the page again
		m_host.watch({ScreenX, ScreenY, ScreenW, ScreenH}, [this]
		{
			uint64_t h = mix(0, static_cast<uint64_t>(processor().currentKit() + 1));
			h = mix(h, processor().kitDiffers() ? 1 : 0);
			h = mix(mix(h, static_cast<uint64_t>(m_sel)), static_cast<uint64_t>(m_armed + 1));
			const int pattern = processor().currentPattern();
			h = mix(mix(h, static_cast<uint64_t>(pattern)), static_cast<uint64_t>(processor().patternKit(pattern) + 1));
			h = mix(mix(h, static_cast<uint64_t>(m_host.track())), processor().trackSounds().generation());
			for(int i = 0; i < Processor::KitSlots; ++i)
			{
				const auto& s = processor().kitSlot(i);
				h = mix(mix(h, static_cast<uint64_t>(s.size)), static_cast<uint64_t>(s.written.toMilliseconds()));
			}
			return h;
		});
		if(!m_detail)
		{
			// The rows: a click opens the Slot, empty or not; the pages as dots
			for(int r = 0; r < KitRows; ++r)
			{
				Hit row;
				row.r = kitRowBox(r);
				row.click = [this, slot = m_page * KitRows + r] { open(slot); };
				m_host.addHit(std::move(row));
			}
			for(int p = 0; p < KitPages; ++p)
			{
				Hit dot;
				dot.r = pageDot(p, KitPages).expanded(1);
				dot.click = [this, p] { turnTo(p); };
				m_host.addHit(std::move(dot));
			}
			return;
		}
		{
			Hit back;
			back.r = KitBack;
			back.click = [this] { turnTo(m_page); };
			m_host.addHit(std::move(back));
		}
		// A word that loses something asks again: LOAD over a Kit played and edited, SAVE over another Slot's Kit,
		// IMPORT over a Kit, DELETE
		const auto again = [this](const int _action, const juce::String& _what)
		{
			if(m_armed == _action)
			{
				m_armed = -1;
				return false;
			}
			m_armed = _action;
			m_host.toast("Click again to " + _what);
			return true;
		};
		const auto act = [this, again](const int _action)
		{
			const int slot = m_sel;
			const auto& kit = processor().kitSlot(slot);
			if(m_armed != _action)
				m_armed = -1;
			switch(_action)
			{
			case KitLoad:
				if(processor().currentKit() >= 0 && processor().kitDiffers()
					&& again(_action, "load " + kit.name + " over the edits"))
					return;
				m_armed = -1;
				processor().loadKit(slot);
				return;
			case KitSave:
				if(!kit.empty() && slot != processor().currentKit() && again(_action, "save over " + kit.name))
					return;
				m_armed = -1;
				if(processor().saveKit(slot))
					m_host.toast("Saved in slot " + slotNumber(slot));
				else
					m_host.toast("Slot " + slotNumber(slot) + " could not be written", true);
				return;
			case KitRename:
				rename(slot);
				return;
			case KitDelete:
				if(again(_action, "empty slot " + slotNumber(slot)))
					return;
				if(processor().clearKit(slot))
					m_host.toast("Slot " + slotNumber(slot) + " emptied");
				return;
			case KitImport:
				if(!kit.empty() && again(_action, "import over " + kit.name))
					return;
				m_armed = -1;
				m_host.chooseFile("Import a kit into slot " + slotNumber(slot), "*.edkit", false,
					[this, slot](const juce::File& _f)
					{
						if(processor().importKit(slot, _f))
							m_host.toast("Imported " + processor().kitSlot(slot).name + " in slot " + slotNumber(slot));
						else
							m_host.toast(_f.getFileName() + " is not a kit", true);
					});
				return;
			case KitExport:
				m_host.chooseFile("Export kit " + slotNumber(slot), "*.edkit", true, [this, slot](const juce::File& _f)
				{
					const auto file = _f.withFileExtension(".edkit");
					if(processor().exportKit(slot, file))
						m_host.toast("Exported to " + file.getFileName());
					else
						m_host.toast(file.getFileName() + " could not be written", true);
				});
				return;
			case KitPatternLoad:
			{
				const int pattern = processor().currentPattern();
				processor().setPatternKit(pattern, slot);
				m_host.toast("Pattern " + juce::String(pattern + 1) + " loads slot " + slotNumber(slot)
					+ " at its start");
				return;
			}
			case KitPatternKeep:
			{
				const int pattern = processor().currentPattern();
				processor().setPatternKit(pattern, -1);
				m_host.toast("Pattern " + juce::String(pattern + 1) + " keeps the kit playing");
				return;
			}
			case KitPatternImport:
			{
				const int pattern = processor().currentPattern();
				m_host.chooseFile("Import into pattern " + juce::String(pattern + 1), "*.edpattern", false,
					[this, pattern](const juce::File& _f)
					{
						if(processor().importPattern(pattern, _f))
							m_host.toast("Imported " + _f.getFileNameWithoutExtension() + " in pattern "
								+ juce::String(pattern + 1));
						else
							m_host.toast(_f.getFileName() + " is not a pattern", true);
					});
				return;
			}
			case KitPatternExport:
			{
				const int pattern = processor().currentPattern();
				m_host.chooseFile("Export pattern " + juce::String(pattern + 1), "*.edpattern", true,
					[this, pattern](const juce::File& _f)
					{
						const auto file = _f.withFileExtension(".edpattern");
						if(processor().exportPattern(pattern, file))
							m_host.toast("Exported to " + file.getFileName());
						else
							m_host.toast(file.getFileName() + " could not be written", true);
					});
				return;
			}
			case KitSoundSave:
				m_host.saveTrackSound();
				return;
			case KitSoundLoad:
			{
				// The first 32 of the Library, eight a column; Browse lists them all
				juce::StringArray names;
				std::vector<juce::File> files;
				for(const auto& e : processor().trackSounds().entries())
				{
					if(names.size() == 32)
						break;
					names.add(e.name);
					files.push_back(e.file);
				}
				if(names.isEmpty())
				{
					m_host.toast("No track sound saved yet");
					return;
				}
				for(const auto& w : words())
					if(w.action == KitSoundLoad)
					{
						m_host.select(sx(KitSideX), 0, names, {}, [this, files](const int _i)
						{
							m_host.loadTrackSound(m_host.track(), files[static_cast<size_t>(_i)]);
						});
						// Under the block's name, over its words: what loads, and into which Track (ticket 40)
						m_host.selectInPlace("track " + juce::String(m_host.track() + 1) + " sound", sx(KitSideX),
							sy(462), 12, w.box.getUnion({sx(KitSideX), sy(462) - 4, 1, 1}));
					}
				return;
			}
			default:
				return;
			}
		};
		for(const auto& w : words())
		{
			Hit word;
			word.r = w.box;
			word.click = [act, a = w.action] { act(a); };
			m_host.addHit(std::move(word));
		}
	}

	void KitsPage::rename(const int _slot)
	{
		// In place, over the Kit's name; a Kit's name keeps 16 characters
		m_host.rename(KitName, processor().kitSlot(_slot).name, [this, _slot](const juce::String& _name)
		{
			if(!processor().renameKit(_slot, _name.substring(0, 16)))
				m_host.toast("Slot " + slotNumber(_slot) + " could not be renamed", true);
		});
	}

	void KitsPage::draw(Painter& _p)
	{
		m_host.drawTop(_p, "Kits");
		const int played = processor().currentKit();
		const bool edited = played >= 0 && processor().kitDiffers();
		const auto* machine = dynamic_cast<const juce::AudioParameterChoice*>(m_host.trackParameter("machine", 0));
		const auto& machines = processor().machines();
		const auto typeOf = [&](const int _choice)
		{
			return _choice >= 0 && _choice < static_cast<int>(machines.size())
				? names::type(machines[static_cast<size_t>(_choice)]) : names::Type::Other;
		};
		if(!m_detail)
		{
			int used = 0;
			for(int i = 0; i < Processor::KitSlots; ++i)
				used += processor().kitSlot(i).empty() ? 0 : 1;
			_p.text(sx(70), sy(31), "Bank, 64 Slots, " + juce::String(used) + (used == 1 ? " Kit" : " Kits"), Px{14},
				look::mid);
			for(int r = 0; r < KitRows; ++r)
			{
				const int slot = m_page * KitRows + r;
				const auto& kit = processor().kitSlot(slot);
				const float y = KitRowY0 + static_cast<float>(r) * KitRowH;
				const bool sel = slot == m_sel;
				if(sel)
					_p.rect(sx(8), sy(y), (1398.0f - 16) / 3, (KitRowH - 4) / 3, juce::Colour(0xff0F0F10), 2);
				_p.text(sx(16), sy(y + 22), slotNumber(slot), Px{14}, kit.empty() ? look::low : look::mid);
				_p.text(sx(60), sy(y + 22), kit.empty() ? juce::String("empty") : kit.name, Px{16}, kit.empty()
					? look::low : look::ink);
				if(slot == played)
				{
					_p.text(sx(250), sy(y + 22), "playing", Px{12}, look::orange);
					if(edited)
						_p.text(sx(310), sy(y + 22), "edited", Px{12}, look::mid);
				}
				if(kit.empty())
					continue;
				for(int t = 0; t < 16; ++t)
					drawMachine(_p, typeOf(processor().kitMachine(slot, t)), {sx(420 + static_cast<float>(t) * 58),
						sy(y + 6), 46.0f / 3, 20.0f / 3}, sel ? look::ink : look::mid.withMultipliedAlpha(0.6f), 0.47f);
			}
			for(int p = 0; p < KitPages; ++p)
			{
				const auto d = pageDot(p, KitPages);
				_p.dot(d.getCentreX(), d.getCentreY(), 1.3f, p == m_page ? look::mid : look::black, look::mid, 0.4f);
			}
			return;
		}

		const int slot = m_sel;
		const auto& kit = processor().kitSlot(slot);
		_p.text(sx(70), sy(31), "Slot " + slotNumber(slot), Px{14}, look::mid);
		_p.text(KitBack.getX(), sy(31), juce::String::fromUTF8("\xe2\x80\xb9 all Kits"), Px{14}, look::mid);
		if(!m_host.renaming())
			_p.thin(sx(16), sy(110), kit.empty() ? juce::String("empty") : kit.name, Px{64}, kit.empty() ? look::low
				: look::ink);
		if(kit.empty())
			_p.text(sx(16), sy(140), "An empty Slot: save the Kit playing here, or import a Kit's file.", Px{14},
				look::mid);
		else
		{
			const auto state = slot != played ? juce::String("not playing")
				: edited ? juce::String::fromUTF8("playing \xc2\xb7 edited") : juce::String("playing");
			_p.text(sx(16), sy(140), state, Px{14}, slot == played ? look::orange : look::mid);
		}
		// The sixteen Tracks: box, machine, its drawing
		if(!kit.empty())
			for(int t = 0; t < 16; ++t)
			{
				const auto b = kitTrackBox(t);
				const int choice = processor().kitMachine(slot, t);
				_p.box(b.getX(), b.getY() + 14.0f / 6, juce::String(t + 1), look::ink);
				const auto name = machine && choice >= 0 && choice < machine->choices.size()
					? sentence(machine->choices[choice]) : juce::String();
				_p.text(b.getX() + 34.0f / 3, b.getY() + 14.0f / 3, name, Px{16}, look::ink);
				drawMachine(_p, typeOf(choice), {b.getX(), b.getY() + 30.0f / 3, b.getWidth(), 44.0f / 3}, look::mid,
					0.53f);
			}
		// The words, their groups' names over them; a pattern's Kit chosen underlined
		const int pattern = processor().currentPattern(), loads = processor().patternKit(pattern);
		_p.text(sx(KitSideX), sy(196), "kit", Px{12}, look::mid);
		// Another Slot the pattern loads, named: neither word is its
		_p.text(sx(KitSideX), sy(276), "pattern " + juce::String(pattern + 1) + (loads >= 0 && loads != slot
			? juce::String::fromUTF8(" \xc2\xb7 loads ") + slotNumber(loads) : juce::String()), Px{12}, look::mid);
		_p.text(sx(KitSideX), sy(382), "kit file", Px{12}, look::mid);
		_p.text(sx(KitSideX), sy(462), "track " + juce::String(m_host.track() + 1) + " sound", Px{12}, look::mid);
		for(const auto& w : words())
		{
			const bool armed = m_armed == w.action;
			const bool chosen = (w.action == KitPatternLoad && loads == slot)
				|| (w.action == KitPatternKeep && loads < 0);
			const auto c = armed || w.action == KitDelete ? look::red : chosen ? look::ink : look::mid;
			// An armed word's "?" after its box, which keeps its place
			_p.text(w.box.getX(), w.baseline, armed ? w.label + "?" : w.label, Px{16}, c, chosen ? 600 : 500);
			if(chosen)
				_p.rect(w.box.getX(), w.baseline + 1, w.box.getWidth(), 2.5f / 3, look::ink);
		}
	}
}
