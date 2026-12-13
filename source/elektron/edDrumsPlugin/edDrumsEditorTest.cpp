// The Lockstep editor, headless at 1920 x 1008: every host parameter of a Track's Sound page, of FX and of Master has
// exactly one control; a horizontal drag on a value cell changes its parameter inside one gesture; a click on a step
// key toggles its trig through the sequencer; a strip's step takes a Lock from a drag instead of the parameter; Browse's
// LOCKER takes a folder dropped, filters by SEARCH, loads a sample by a double-click, a drag onto a Track and LOAD ON
// TRACK, renames and removes its sources, keeps a set's sample; nothing drawn on Browse and the Menu names a brand; the
// names of ticket 27: every machine and control named, nothing the host sees or the pages draw names a brand or an old
// machine, every cell's name fits; Sound's LFO cards choose the LFO shown and a drive's TYPE stays live while it is off;
// Seq's lanes: empty ones open + LOCK's menu, the menu lists every parameter that takes a Lock and adds a lane, LANES
// turns their page, a lane's X asks again where it holds Locks; every gesture of the step box (ticket 23: VEL, ACCENT,
// SLIDE, a lane's cells, the strips' lock edit, LIVE) read back from the pattern; what a full repaint of Sound and Seq costs is printed;
// each page is rendered to a PNG (first argument: the folder, else the temporary folder's edDrumsEditor).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

#include <juce_audio_formats/juce_audio_formats.h>

#include "edDrumsEditor.h"
#include "edDrumsNames.h"
#include "edDrumsRytmSound.h"
#include "mdProtocol/mdmachines.h"

namespace
{
	using namespace elektron::drums;

	int g_failures = 0;

	void check(const bool _ok, const juce::String& _what)
	{
		std::printf("%s %s\n", _ok ? "PASS" : "FAIL", _what.toRawUTF8());
		if(!_ok)
			++g_failures;
	}

	struct Gestures : juce::AudioProcessorListener
	{
		int begun = 0, ended = 0, changes = 0;
		void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++changes; }
		void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
		void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override { ++begun; }
		void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override { ++ended; }
	};

	juce::MouseEvent mouse(juce::Component& _c, const juce::Point<int> _down, const juce::Point<int> _now,
		const int _clicks = 1, const int _mods = 0)
	{
		const auto now = juce::Time::getCurrentTime();
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), _now.toFloat(),
			juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | _mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &_c, &_c, now,
			_down.toFloat(), now, _clicks, _now != _down);
	}

	// An image in memory, for the tests that compare the editor's paints pixel by pixel: on Windows JUCE 9 makes an
	// Image a Direct2D bitmap, whose paths' edges under a clip differ from the same paths drawn whole, and whose pixels
	// are read back one at a time. What these tests check is what the editor draws where, not Direct2D's edges
	juce::Image memoryImage(const int _w, const int _h)
	{
		return juce::Image(juce::Image::ARGB, _w, _h, true, juce::SoftwareImageType());
	}

	// _area of the editor painted whole into a memory image
	juce::Image memorySnapshot(juce::Component& _c, const juce::Rectangle<int> _area)
	{
		auto image = memoryImage(_area.getWidth(), _area.getHeight());
		juce::Graphics g(image);
		g.setOrigin(-_area.getPosition());
		g.reduceClipRegion(_area);
		_c.paintEntireComponent(g, true);
		return image;
	}

	// A decaying tone of _frames at _rate in _format's file
	void writeSound(juce::AudioFormat& _format, const juce::File& _file, const double _rate, const int _frames)
	{
		_file.deleteFile();
		juce::AudioBuffer<float> wave(1, _frames);
		for(int n = 0; n < _frames; ++n)
			wave.setSample(0, n, 0.7f * std::exp(-n / 3000.0f) * std::sin(0.05f * static_cast<float>(n)));
		std::unique_ptr<juce::AudioFormatWriter> writer(_format.createWriterFor(new juce::FileOutputStream(_file), _rate, 1,
			16, {}, 0));
		check(writer != nullptr && writer->writeFromAudioSampleBuffer(wave, 0, _frames), "wrote " + _file.getFileName());
	}

	void click(Editor& _e, const juce::Point<int> _at)
	{
		_e.mouseDown(mouse(_e, _at, _at));
		_e.mouseUp(mouse(_e, _at, _at));
	}

	void drag(Editor& _e, const juce::Point<int> _from, const juce::Point<int> _by, const int _mods = 0)
	{
		_e.mouseDown(mouse(_e, _from, _from, 1, _mods));
		for(int i = 1; i <= 10; ++i)
			_e.mouseDrag(mouse(_e, _from, _from + _by * i / 10, 1, _mods));
		_e.mouseUp(mouse(_e, _from, _from + _by, 1, _mods));
	}

	void doubleClick(Editor& _e, const juce::Point<int> _at)
	{
		click(_e, _at);
		_e.mouseDown(mouse(_e, _at, _at, 2));
		_e.mouseUp(mouse(_e, _at, _at, 2));
	}

	// Each expected ID bound by exactly one of the page's cells
	void coverage(const Editor& _editor, const juce::StringArray& _ids, const juce::String& _page)
	{
		std::map<juce::String, int> count;
		for(const auto& c : _editor.cells())
			if(c.parameter)
				++count[c.parameter->getParameterID()];
		int wrong = 0;
		for(const auto& id : _ids)
			if(count[id] != 1)
			{
				std::printf("  %s: %d controls\n", id.toRawUTF8(), count[id]);
				++wrong;
			}
		check(wrong == 0 && !_ids.isEmpty(), _page + ": each of " + juce::String(_ids.size())
			+ " parameters has exactly one control");
	}

	// Section _section's focus opened as a hand opens it: from a focus back to the tiles by its title, then the tile's
	void openSection(Editor& _e, const int _section)
	{
		if(_e.trackPage().section() >= 0)
			click(_e, _e.trackPage().titleArea(_e.trackPage().section()).getCentre());
		click(_e, _e.trackPage().titleArea(_section).getCentre());
	}

	// The Track page: each of the Track's parameters but Machine 1-24 has exactly one cell on its tiles (a hidden
	// cell counts, the value that hides it choosing it); each has a cell in one of its views (the tiles, each
	// section's focus at each of its pages), never two in one view; Machine 9-24 its machine does not use none
	void trackCoverage(Editor& _editor, Processor& _processor, const int _track, const juce::String& _page)
	{
		const auto isMachine = [](const juce::String& _id)
		{
			return _id.length() > 5 && _id.substring(3, 5) == "_m" && _id.substring(5).containsOnly("0123456789");
		};
		std::map<juce::String, int> views;
		int doubled = 0;
		const auto view = [&](const juce::String& _name)
		{
			_editor.tick();
			std::map<juce::String, int> count;
			for(const auto& c : _editor.cells())
				if(c.parameter)
					++count[c.parameter->getParameterID()];
			for(const auto& [id, n] : count)
			{
				++views[id];
				if(n > 1)
				{
					std::printf("  %s: %d controls on %s\n", id.toRawUTF8(), n, _name.toRawUTF8());
					++doubled;
				}
			}
		};
		_editor.showTiles();
		view("tiles");
		{
			juce::StringArray ids;
			for(const auto& id : _processor.trackIds(_track))
				if(!isMachine(id))
					ids.add(id);
			coverage(_editor, ids, _page + ", tiles (Machine 1-24 aside)");
		}
		for(int section = 0; section < TrackPage::Sections; ++section)
			for(int page = 0; page < _editor.trackPage().pages(section); ++page)
			{
				_editor.showFocus(section, page);
				view("section " + juce::String(section) + " page " + juce::String(page + 1));
			}
		_editor.showFocus(0);
		const auto* choice = dynamic_cast<juce::AudioParameterChoice*>(
			_processor.parameter(juce::String::formatted("t%02d_machine", _track + 1)));
		const int used = std::max(8, (machineParameters(_processor.machines()[static_cast<size_t>(choice->getIndex())]) + 7)
			/ 8 * 8);
		int wrong = 0, expected = 0;
		for(const auto& id : _processor.trackIds(_track))
		{
			const bool shown = !isMachine(id) || id.substring(5).getIntValue() <= used;
			expected += shown;
			if((views[id] > 0) != shown)
			{
				std::printf("  %s: in %d views\n", id.toRawUTF8(), views[id]);
				++wrong;
			}
		}
		check(wrong == 0 && doubled == 0, _page + ": each of " + juce::String(expected) + " parameters has a control, "
			"one at most in each view");
	}

	// The voice detail's pages: Machine 1-24's that the machine uses (OD DRUM's three, ROUND KICK's one), then the
	// voice's own; names in capitals, as the machine gives them
	void machinePages(Editor& _editor, Processor& _processor)
	{
		_editor.showFocus(0);
		auto* machine = _processor.parameter("t01_machine");
		const auto put = [&](const int _choice)
		{
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(_choice)));
			_editor.tick();
		};
		const auto nameOf = [&](const juce::String& _id)
		{
			for(const auto& c : _editor.cells())
				if(c.visible && c.parameter && c.parameter->getParameterID() == _id)
					return c.off ? juce::String("off") : c.name.toUpperCase();
			return juce::String();
		};
		const auto& list = _processor.machines();
		const auto choiceOf = [&](const Machine& _m)
		{
			return static_cast<int>(std::find(list.begin(), list.end(), _m) - list.begin());
		};
		put(choiceOf({Family::OpenDrum, 0}));
		check(_editor.trackPage().machinePages() == 3 && _editor.trackPage().machinePage() == 0
			&& nameOf("t01_m1") == "TUNE",
			"VA DRUM: three pages, page 1 shown, Machine 1 TUNE");
		click(_editor, _editor.trackPage().machinePageArea(1).getCentre());
		check(_editor.trackPage().machinePage() == 1 && nameOf("t01_m9") == "FINE TUNE" && nameOf("t01_m1").isEmpty(),
			"a click on 2: Machine 9-16, Machine 9 FINE TUNE, Machine 1 gone");
		click(_editor, _editor.trackPage().machinePageArea(2).getCentre());
		check(_editor.trackPage().machinePage() == 2 && nameOf("t01_m17") == "CUTOFF" && nameOf("t01_m23").isEmpty()
			&& nameOf("t01_m24").isEmpty(), "a click on 3: Machine 17 CUTOFF, 23 and 24 not shown");
		put(choiceOf({Family::Machinedrum, 16}));
		check(_editor.trackPage().machinePages() == 1 && _editor.trackPage().pages(0) == 2
			&& _editor.trackPage().machinePage() == 1
			&& nameOf("t01_note").isEmpty(), "ROUND KICK: its page and the voice's, the last shown, no NOTE");
		// Ticket 40: a Machinedrum voice plays no NOTE, shown as KEY where the filter's key track reads it
		auto* key = _processor.parameter("t01_flt_key");
		const float keyWas = key->getValue();
		key->setValueNotifyingHost(key->convertTo0to1(64.0f));
		_editor.tick();
		check(nameOf("t01_note") == "KEY", "ROUND KICK, FILTER KEY 64: NOTE shown as KEY");
		key->setValueNotifyingHost(keyWas);
		_editor.tick();
		click(_editor, _editor.trackPage().machinePageArea(0).getCentre());
		check(_editor.trackPage().machinePage() == 0 && nameOf("t01_m1").isNotEmpty() && nameOf("t01_m9").isEmpty(),
			"ROUND KICK: a click on 1, Machine 1-8 and no Machine 9");
		// Its TUNE as the note it settles on (tuneNote: 34.79 at 64, 61 Hz, B1); GND-NS's, a noise, as its number
		{
			auto* tune = _processor.parameter("t01_m1");
			const float tuneWas = tune->getValue();
			tune->setValueNotifyingHost(tune->convertTo0to1(64.0f));
			_editor.tick();
			juce::String shown;
			for(const auto& c : _editor.cells())
				if(c.visible && c.parameter == tune)
					shown = c.valueText(c.normalised());
			check(shown == "B1", "ROUND KICK, TUNE 64: B1 (" + shown.toStdString() + ")");
			put(choiceOf({Family::Machinedrum, 2}));
			const auto noise = tune->getCurrentValueAsText();
			check(noise == "64", "GND-NS, TUNE 64: 64 (" + noise.toStdString() + ")");
			tune->setValueNotifyingHost(tuneWas);
		}
		put(choiceOf({Family::Sophie, 0}));
		check(_editor.trackPage().machinePages() == 3 && nameOf("t01_m1") == "MODEL",
			"HYPER FM: three pages, Machine 1 MODEL");
		click(_editor, _editor.trackPage().machinePageArea(2).getCentre());
		check(nameOf("t01_m20") == "KICK BODY" && nameOf("t01_m21").isEmpty(),
			"HYPER FM: Machine 20 KICK BODY, 21 not shown");
		// The Sampler: two pages, its grain's on the second; GRAIN's segments in the head set Machine 9
		put(_processor.samplerChoice());
		click(_editor, _editor.trackPage().machinePageArea(1).getCentre());
		check(_editor.trackPage().machinePages() == 2 && nameOf("t01_m9") == "GRAIN"
			&& nameOf("t01_m12") == "OUTPUT LPF"
			&& nameOf("t01_m13").isEmpty(), "the Sampler: Machine 9 GRAIN, 12 OUTPUT LPF, 13 not shown");
		auto* grain = _processor.parameter("t01_m9");
		const auto grainIs = [&](const int _value) { return juce::roundToInt(grain->convertFrom0to1(grain->getValue())) == _value; };
		click(_editor, _editor.trackPage().grainArea(1).getCentre());
		check(grainIs(vintage::GrainValues[1]) && grain->getCurrentValueAsText() == "VINTAGE",
			"a click on VINTAGE sets Machine 9 to its third's middle");
		click(_editor, _editor.trackPage().grainArea(2).getCentre());
		check(grainIs(vintage::GrainValues[2]) && grain->getCurrentValueAsText() == "CLEAN",
			"a click on CLEAN sets Machine 9 to its third's middle");
		click(_editor, _editor.trackPage().machinePageArea(0).getCentre());	// Machine 1-8's page
		check(nameOf("t01_m7") == "PLAY", "on CLEAN, Machine 7 is PLAY (" + nameOf("t01_m7").toStdString() + ")");
		check(nameOf("t01_m2").isEmpty(), "on CLEAN, Machine 2 is not shown (" + nameOf("t01_m2").toStdString() + ")");
		click(_editor, _editor.trackPage().grainArea(0).getCentre());
		check(grainIs(vintage::GrainValues[0]) && grain->getCurrentValueAsText() == "12-BIT",
			"a click on 12-BIT sets it to its third's middle");
		put(choiceOf({Family::OpenDrum, 0}));
		click(_editor, _editor.trackPage().machinePageArea(1).getCentre());
	}
	// A host's transport playing at 120 BPM, at the quarter set
	struct Transport final : juce::AudioPlayHead
	{
		juce::Optional<PositionInfo> getPosition() const override
		{
			PositionInfo info;
			info.setBpm(120);
			info.setIsPlaying(true);
			info.setPpqPosition(quarters);
			return info;
		}
		double quarters = 0;
	};

	void snapshot(Editor& _editor, const juce::File& _file);

	// Seq's lanes drawn as the Processor plays them (Editor::laneSteps): a Processor of its own plays Track 1 for two laps
	// at 120 BPM, what its engine plays of Machine 1 (Engine::played, a Hit's lock too) read at each step's middle on the
	// second lap and compared with what the lane draws there. A step of a condition that fails draws as one that may.
	// Seq's Detail with that lane rendered to _folder
	void lanesAsPlayed(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		auto* m1 = processor.parameter("t01_m1");
		const auto lockOf = [](juce::RangedAudioParameter* _p) { return static_cast<uint16_t>(_p->getParameterIndex()); };
		m1->setValueNotifyingHost(m1->convertTo0to1(40));
		const auto lap = [&](const std::function<void(Pattern&)>& _set, const juce::String& _what)
			-> std::vector<SeqPage::LaneStep>
		{
			processor.editSequencer([&](Sequencer& _s)
			{
				auto& p = _s.editPattern(_s.currentPattern());
				p.clearTrack(0);
				_set(p);
			});
			editor.tick();
			const auto drawn = editor.seqPage().laneSteps(m1->getParameterIndex());
			Transport transport;
			processor.setPlayHead(&transport);
			constexpr int Block = 256;
			constexpr double Rate = 44100, Step = Rate / 2 / 4;	// a 16th at 120 BPM
			processor.prepareToPlay(Rate, Block);
			juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), Block);
			juce::MidiBuffer midi;
			std::array<int, 16> played{};
			for(int at = 0, next = 16; next < 32; at += Block)
			{
				transport.quarters = at / (Rate / 2);
				processor.processBlock(buffer, midi);
				while(next < 32 && (next + 0.5) * Step <= at + Block)
					played[static_cast<size_t>(next++ - 16)] = processor.engine()->played(0, 0);
			}
			processor.setPlayHead(nullptr);
			juce::StringArray wrong;
			for(int s = 0; s < 16; ++s)
			{
				const auto& d = drawn[static_cast<size_t>(s)];
				const float mid = m1->convertFrom0to1((d.from + d.to) / 2);
				if(std::abs(mid - static_cast<float>(played[static_cast<size_t>(s)])) > 1.5f)
					wrong.add(juce::String(s + 1) + ": drawn " + juce::String(mid, 1) + ", played "
						+ juce::String(played[static_cast<size_t>(s)]));
			}
			check(wrong.isEmpty(), "a lane drawn as played, " + _what + (wrong.isEmpty() ? juce::String()
				: ": " + wrong.joinIntoString(" | ")));
			return drawn;
		};
		// 1: a trig on 5, a trigless Lock on 9: from the second lap on, steps 1-5 play the Lock
		lap([&](Pattern& _p)
		{
			_p.setTrig(0, 4, true);
			_p.setLock(0, 8, lockOf(m1), 100);
		}, "a Lock held across the loop's end");
		// 2: a trigless Lock on 4, the next trig on 9: steps 4-8 play it, then the base
		lap([&](Pattern& _p)
		{
			_p.setLock(0, 3, lockOf(m1), 100);
			_p.setTrig(0, 8, true);
		}, "a Lock held to the next trig");
		// 3: a trig on 1 sliding Machine 1 from 100 to the base of the trig on 9; a trigless Lock of Machine 2 on 5 ends
		// the glide there
		lap([&](Pattern& _p)
		{
			_p.setTrig(0, 0, true);
			_p.step(0, 0).slide = true;
			_p.setLock(0, 0, lockOf(m1), 100);
			_p.setLock(0, 4, lockOf(processor.parameter("t01_m2")), 90);
			_p.setTrig(0, 8, true);
		}, "a slide ended by the next event");
		// 4: a trig on 1 locking Machine 1, the Hit's Lock; a trigless Lock of Machine 2 on 5 does not release it, the
		// next trig on 9 does
		lap([&](Pattern& _p)
		{
			_p.setTrig(0, 0, true);
			_p.setLock(0, 0, lockOf(m1), 100);
			_p.setLock(0, 4, lockOf(processor.parameter("t01_m2")), 90);
			_p.setTrig(0, 8, true);
		}, "a trig's Lock of Machine 1 held to the next trig");
		// 5: a trigless Lock on 4, a Lock of 20 on 7 that plays in a fill alone, the next trig on 9: steps 4-8 play the
		// first, the second drawn as one that may, of 20, holding nothing
		const auto may = lap([&](Pattern& _p)
		{
			_p.setLock(0, 3, lockOf(m1), 100);
			_p.setLock(0, 6, lockOf(m1), 20);
			_p.step(0, 6).condition = {ConditionKind::Fill, 0, 0};
			_p.setTrig(0, 8, true);
		}, "a Lock of a condition that fails");
		const auto& six = may[6];
		check(six.may && !six.locked && juce::roundToInt(m1->convertFrom0to1(six.would)) == 20
			&& std::count_if(may.begin(), may.end(), [](const SeqPage::LaneStep& _s) { return _s.may; }) == 1,
			"a Lock that plays in a fill alone: drawn as one that may, of 20, the others not");
		editor.showPage(Editor::Page::Seq);
		snapshot(editor, _folder.getChildFile("seq-lane-may.png"));
		editor.showPage(Editor::Page::Track);

		// A list holds its Lock the same way: the filter's TYPE locked on 4, the next trig on 9
		auto* type = processor.parameter("t01_flt_type");
		processor.editSequencer([&](Sequencer& _s)
		{
			auto& p = _s.editPattern(_s.currentPattern());
			p.clearTrack(0);
			p.setLock(0, 3, lockOf(type), 2);
			p.setTrig(0, 8, true);
		});
		const auto list = editor.seqPage().laneSteps(type->getParameterIndex());
		bool held = true;
		for(int s = 0; s < 16; ++s)
			held = held && juce::roundToInt(type->convertFrom0to1(list[static_cast<size_t>(s)].from)) == (s >= 3 && s < 8 ? 2
				: juce::roundToInt(type->convertFrom0to1(type->getValue())));
		check(held, "the filter's TYPE locked on 4: steps 4-8 play WINDOW, the others the base");

		// NOTE: on a trig the step's note plays over a Lock of Note (Processor::applyEvent), and holds to the next event
		auto* note = processor.parameter("t01_note");
		processor.editSequencer([&](Sequencer& _s)
		{
			auto& p = _s.editPattern(_s.currentPattern());
			p.clearTrack(0);
			p.setTrig(0, 2, true);
			p.step(0, 2).note = 72;
			p.setLock(0, 2, lockOf(note), 50);
			p.setTrig(0, 6, true);
		});
		const auto notes = editor.seqPage().laneSteps(note->getParameterIndex());
		const auto plain = [&](const int _s) { return juce::roundToInt(note->convertFrom0to1(notes[static_cast<size_t>(_s)].from)); };
		check(plain(2) == 72 && plain(5) == 72 && plain(6) == juce::roundToInt(note->convertFrom0to1(note->getValue())),
			"NOTE: the trig's note 72 over its Lock of 50, held to the next trig");
	}

	void snapshot(Editor& _editor, const juce::File& _file)
	{
		_editor.tick();
		const auto image = _editor.createComponentSnapshot(_editor.getLocalBounds(), true, 1.0f);
		_file.deleteFile();
		juce::FileOutputStream out(_file);
		const bool ok = out.openedOk() && juce::PNGImageFormat().writeImageToStream(image, out);
		check(ok, "rendered " + _file.getFullPathName());
	}

	// ---- ticket 27: the names ----

	// What a text shown names of a brand, a machine of origin, or an old machine's code or name: empty for none
	juce::String brandIn(const juce::String& _text)
	{
		static const char* const Words[]{"ELEKTRON", "MACHINEDRUM", "SYNTAKT", "RYTM", "DIGITAKT", "DIGITONE", "DP/4",
			"DP4", "EVENTIDE", "VIRUS", "ACCESS", "OBERHEIM", "LINN", "ROLAND", "TR-", "ERICA", "LXR", "SOPHIE",
			"OPEN DRUM", "DT2", "TRX-", "EFM-", "E12-", "P-I-", "GND-", "ROM-", "BD MODERN", "SD BASIC", "CY ALLOY",
			"PC CARBON", "SD VINTAGE", "CP VINTAGE", "SY TOY", "SY BITS", "SP TWINSHOT", "OD DRUM", "OD SNARE",
			"OD CYMBAL", "OD HIHAT", "GATE BOX", "MD EQ", "MD DIST", "MD SRR", "BASE-WIDTH"};
		const auto upper = _text.toUpperCase();
		for(const char* w : Words)
			if(upper.contains(w))
				return w;
		const auto words = juce::StringArray::fromTokens(upper, " ,.:;()/", "");
		for(const char* w : {"MD", "UW", "OD"})
			if(words.contains(w))
				return w;
		return {};
	}

	// Every machine of the list named in 10 characters, none twice, with its family; each control it uses named in 12 at
	// most where the machine of origin names one (its OS's table, OPEN DRUM's and SOPHIE's names), and none it does not use
	void machineNames(const Processor& _processor)
	{
		const auto& list = _processor.machines();
		juce::StringArray seen;
		int wrong = 0, controls = 0;
		const auto fail = [&](const juce::String& _what) { std::printf("  %s\n", _what.toRawUTF8()); ++wrong; };
		for(const auto& m : list)
		{
			const char* name = names::machine(m);
			const juce::String n = name ? juce::String(name) : juce::String("?");
			if(!name || n.length() > 10 || seen.contains(n) || brandIn(n).isNotEmpty()
				|| (m.family != Family::Off && !names::family(m)))
				fail("machine " + n);
			seen.add(n);
			for(int i = 0; i < MachineParameters; ++i)
			{
				const char* c = names::control(m, i);
				const bool used = i < machineParameters(m);
				bool origin = used;
				if(m.family == Family::OpenDrum || m.family == Family::Sophie)
					origin = machineParameterName(m, i) != nullptr;
				else if(m.family == Family::SyntaktAnalog)
					origin = used && analog::usesControl(static_cast<analog::Machine>(m.id), i);
				else if(m.family == Family::RytmAnalog)
					origin = used && rytm::Voice::usesControl(static_cast<rytm::Machine>(m.id), i);
				else if(m.family == Family::Machinedrum && !(m == Sampler))
					if(const auto* os = md::machines::parameterNames(md::MachineModel::Machinedrum, m.id))
						origin = used && !(*os)[static_cast<size_t>(i)].empty();
				const bool hold = m.family == Family::Syntakt && i == 8;	// HOLD, on no page
				if((used || !hold) && (c != nullptr) != origin)
					fail(n + " Machine " + juce::String(i + 1) + (c ? juce::String(" ") + c : juce::String(" unnamed")));
				if(c && (std::strlen(c) > 12 || brandIn(c).isNotEmpty()))
					fail(n + " " + c);
				controls += c && used;
			}
		}
		check(wrong == 0, juce::String(static_cast<int>(list.size())) + " machines named in 10 characters at most, none "
			"twice, each in its family; " + juce::String(controls) + " controls named in 12 at most where the machine uses them");
	}

	// Every name and choice the host sees and every value's text of a parameter of 256 values at most: no brand; a Track
	// parameter's first 10 characters after "T01 " (a shared one's first 10) its own
	void hostNames(Processor& _processor)
	{
		std::map<juce::String, juce::String> heads;
		juce::StringArray branded, clashes;
		int texts = 0;
		for(auto* p : _processor.getParameters())
		{
			const auto name = p->getName(64);
			juce::StringArray shown{name};
			if(const auto* c = dynamic_cast<juce::AudioParameterChoice*>(p))
				shown.addArray(c->choices);
			else if(const auto* r = dynamic_cast<juce::RangedAudioParameter*>(p);
				r && !dynamic_cast<juce::AudioParameterFloat*>(p) && r->getNormalisableRange().getRange().getLength() < 256)
				for(int v = juce::roundToInt(r->getNormalisableRange().start); v <= juce::roundToInt(r->getNormalisableRange().end); ++v)
					shown.add(r->getText(r->convertTo0to1(static_cast<float>(v)), 0));
			for(const auto& s : shown)
				if(brandIn(s).isNotEmpty())
					branded.addIfNotAlreadyThere(name + ": " + s);
			texts += shown.size();
			const bool track = name.length() > 4 && name[0] == 'T' && name.substring(1, 3).containsOnly("0123456789")
				&& name[3] == ' ';
			const auto head = track ? name.substring(0, 4) + name.substring(4, 14) : name.substring(0, 10);
			if(const auto found = heads.find(head); found != heads.end())
				clashes.add(found->second + " / " + name);
			heads[head] = name;
		}
		check(branded.isEmpty(), "the host: " + juce::String(_processor.getParameters().size()) + " parameters, "
			+ juce::String(texts) + " names, choices and values, none names a brand or an old machine"
			+ (branded.isEmpty() ? juce::String() : ": " + branded.joinIntoString(" | ")));
		check(clashes.isEmpty(), "the host: each name's first 10 characters after \"T01 \" its own"
			+ (clashes.isEmpty() ? juce::String() : ": " + clashes.joinIntoString(" | ")));
	}

	// On Track 1, every machine of the list: each page of its Machine block, its cells named as names::control says,
	// every name fitting its cell; LFO 1's TARGET on Machine 1 by the machine's name; its Browse card with its family.
	// Then Seq's lock lines on Machine 1-3, every FX source and mode, Master, Kits. Nothing drawn names a brand
	void editorNames(Editor& _editor, Processor& _processor)
	{
		juce::Image image(juce::Image::ARGB, 4, 4, true);
		juce::Graphics g(image);
		const ui::Painter painter(g, 1.0f);
		juce::StringArray drawn, unfit, misnamed;
		ui::Painter::drawnTexts = &drawn;
		const auto draw = [&]
		{
			_editor.tick();
			_editor.createComponentSnapshot(_editor.getLocalBounds(), true, 1.0f);
		};
		// Every visible cell's name inside its cell, a gutter of 2 mm left
		const auto fits = [&]
		{
			for(const auto& c : _editor.cells())
				if(c.visible && (c.look == ui::Cell::Look::Cell || c.look == ui::Cell::Look::Plain) && c.name.isNotEmpty()
					&& painter.textWidth(c.name, 3.2f) > c.w - 2)
					unfit.addIfNotAlreadyThere(c.name + " (" + juce::String(painter.textWidth(c.name, 3.2f), 1) + " of "
						+ juce::String(c.w - 2, 1) + " mm)");
			// A toggle on a name's line (REPEAT GAP's FREE / SYNC) clears that name
			for(const auto& s : _editor.cells())
			{
				if(!s.visible || s.look != ui::Cell::Look::Segments)
					continue;
				for(const auto& c : _editor.cells())
				{
					if(!c.visible || (c.look != ui::Cell::Look::Cell && c.look != ui::Cell::Look::Plain)
						|| c.name.isEmpty())
						continue;
					const float right = c.x + painter.textWidth(c.name, 3.2f);
					if(c.y < s.y + s.h && c.y + 3.3f > s.y && c.x < s.x + s.w && right + 1 > s.x)
						unfit.addIfNotAlreadyThere(c.name + " under " + s.name + " (name to "
							+ juce::String(right - c.x, 1) + ", toggle from " + juce::String(s.x - c.x, 1) + " mm)");
				}
			}
			// A value shrinks to 3 mm at the least to stay in its cell
			for(const auto& c : _editor.cells())
			{
				if(!c.visible || (c.look != ui::Cell::Look::Cell && c.look != ui::Cell::Look::Plain) || !c.parameter)
					continue;
				const auto v = c.valueText(c.normalised());
				if(painter.textWidth(v, 3.0f, 600) > c.w - 2)
					unfit.addIfNotAlreadyThere(c.name + " = " + v + " (" + juce::String(painter.textWidth(v, 3.0f, 600), 1)
						+ " of " + juce::String(c.w - 2, 1) + " mm)");
			}
		};
		auto* machine = _processor.parameter("t01_machine");
		auto* target = _processor.parameter("t01_lfo1_target");
		const float machineWas = machine->getValue(), targetWas = target->getValue();
		target->setValueNotifyingHost(target->convertTo0to1(static_cast<float>(LfoTarget::Machine1)));
		const auto& list = _processor.machines();
		int velocityLists = 0;		// VEL TARGET cells seen on a Cycles machine
		_editor.showPage(Editor::Page::Track);
		for(size_t k = 0; k < list.size(); ++k)
		{
			const auto& m = list[k];
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(k)));
			_editor.tick();
			// The voice detail's machine pages, then LFO 1's, which holds its TARGET
			for(int page = 0; page <= _editor.trackPage().machinePages(); ++page)
			{
				if(page < _editor.trackPage().machinePages())
					_editor.showMachinePage(page);
				else
					_editor.showFocus(6);
				for(const auto& c : _editor.cells())
				{
					const auto id = c.parameter ? c.parameter->getParameterID() : juce::String();
					if(id == "t01_lfo1_target")
					{
						const char* first = names::control(m, 0);
						if(c.valueText(c.normalised()) != (first ? juce::String(first) : juce::String("MACHINE 1")))
							misnamed.add(juce::String(names::machine(m)) + " TARGET " + c.valueText(c.normalised()));
					}
					// VEL TARGET: the chain's nine everywhere, a Cycles machine's Machine 1-6 after them by its names
					if(id == "t01_vel_target")
					{
						velocityLists += m.family == Family::FmDrums;
						const bool cycles = m.family == Family::FmDrums;
						// ENV DEPTH, the list's ninth, is value 8 of the fifteen the host has, on either list
						bool named = c.count() == (cycles ? 15 : 9) && c.labels[8] == "ENV DEPTH"
							&& juce::roundToInt(c.parameter->convertFrom0to1(c.normalisedOf(8))) == 8;
						for(int i = 0; cycles && i < 6; ++i)
							named = named && c.labels[9 + i] == juce::String(names::control(m, i));
						if(!named)
							misnamed.add(juce::String(names::machine(m)) + " VEL TARGET "
								+ c.labels.joinIntoString(","));
					}
					if(!id.startsWith("t01_m") || !id.substring(5).containsOnly("0123456789"))
						continue;
					const int i = id.substring(5).getIntValue() - 1;
					const char* expected = names::control(m, i);
					if(c.name.toUpperCase() != (expected ? juce::String(expected) : "M" + juce::String(i + 1)))
						misnamed.add(juce::String(names::machine(m)) + " " + id + " " + c.name);
				}
				fits();
				draw();
			}
			// The Track page's head names the machine's family after it
			_editor.showTiles();
			draw();
			if(const char* family = names::family(m); family && !drawn.contains(family)
				&& juce::String(names::machine(m)) != family)
				misnamed.add(juce::String(names::machine(m)) + ": no FAMILY " + family);
		}
		check(misnamed.isEmpty(), juce::String("Sound: every machine's cells, LFO TARGET and VEL TARGET named as the ")
			+ "machine names them" + (misnamed.isEmpty() ? juce::String() : ": " + misnamed.joinIntoString(" | ")));
		check(velocityLists > 0, "Sound: VEL TARGET seen on a Cycles machine");

		// Seq: lock lines on Machine 1-3 of ROUND KICK, named as it names them
		const Machine kick{Family::Machinedrum, 16};
		machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(
			std::find(list.begin(), list.end(), kick) - list.begin())));
		_processor.editSequencer([&](Sequencer& _s)
		{
			for(int i = 0; i < 3; ++i)
				_s.editPattern(_s.currentPattern()).setLock(0, 4 + i, static_cast<uint16_t>(
					_processor.parameter("t01_m" + juce::String(i + 1))->getParameterIndex()), 30.0f);
		});
		_editor.showPage(Editor::Page::Seq);
		_editor.showSeqTab(0);
		const int before = drawn.size();
		draw();
		juce::StringArray seq;
		for(int i = before; i < drawn.size(); ++i)
			seq.add(drawn[i]);
		check(seq.contains("tune") && seq.contains("decay") && seq.contains("sweep"),
			"Seq: ROUND KICK's lock lines read "
			"tune, decay, sweep");

		// FX: each delay and reverb, each chorus and phaser type, each rate synced and free, on the rows and each
		// effect's detail at each of its pages
		_editor.showPage(Editor::Page::Fx);
		for(const char* id : {"delay_source", "reverb_source", "chorus_type", "phaser_mode", "delay_sync", "chorus_sync",
			"phaser_sync"})
		{
			auto* p = _processor.parameter(id);
			const float was = p->getValue();
			for(const float v : {0.0f, 0.5f, 1.0f})
			{
				p->setValueNotifyingHost(v);
				for(int e = -1; e < 4; ++e)
					for(int page = 0; page < (e < 0 ? 1 : _editor.fxPage().pageCount(e)); ++page)
					{
						_editor.showFx(e, page);
						_editor.tick();
						fits();
						draw();
					}
			}
			p->setValueNotifyingHost(was);
		}
		_editor.showFx(-1);
		for(const auto page : {Editor::Page::Master, Editor::Page::Kits, Editor::Page::Track})
		{
			_editor.showPage(page);
			_editor.tick();
			fits();
			draw();
		}
		fits();
		draw();
		ui::Painter::drawnTexts = nullptr;
		machine->setValueNotifyingHost(machineWas);
		target->setValueNotifyingHost(targetWas);
		_editor.tick();

		juce::StringArray branded;
		for(const auto& t : drawn)
			if(brandIn(t).isNotEmpty())
				branded.addIfNotAlreadyThere(t);
		check(branded.isEmpty(), "Sound, Browse's cards, Seq, FX, Master, Kits: " + juce::String(drawn.size())
			+ " texts drawn, none names a brand or an old machine" + (branded.isEmpty() ? juce::String() : ": "
			+ branded.joinIntoString(" | ")));
		check(unfit.isEmpty(), "every cell's name fits its cell" + (unfit.isEmpty() ? juce::String() : ": "
			+ unfit.joinIntoString(" | ")));
	}

	// Ticket 23: every gesture of the step box (ticket 09's list as spec 10 and t-ui-spec's direct trig editing and lock
	// model have it: no modifier, the strips in place of Ctrl and Shift, a Lock on a step without a trig the Lock without
	// a note in place of Alt), played on Track 1 in Seq's Detail and on its strips, each read back from the pattern the
	// sequencer plays
	void stepGestures(Editor& _editor, Processor& _processor)
	{
		using SB = SeqPage::SeqButton;
		const auto pattern = [&]() -> const Pattern& { return _processor.sequencer().pattern(_processor.currentPattern()); };
		const auto st = [&](const int _s) -> const Step& { return pattern().step(0, _s); };
		const auto index = [&](const juce::String& _id) { return _processor.parameter(_id)->getParameterIndex(); };
		const auto lockOn = [&](const int _s, const juce::String& _id) -> const Lock*
		{
			const auto* locks = pattern().locks(0, _s);
			for(int i = 0; locks && i < st(_s).lockCount; ++i)
				if(locks[i].parameter == index(_id))
					return &locks[i];
			return nullptr;
		};
		const auto all = [](const int _from, const int _to, const std::function<bool(int)>& _ok)
		{
			for(int s = _from; s <= _to; ++s)
				if(!_ok(s))
					return false;
			return true;
		};
		_processor.editSequencer([](Sequencer& _s) { _s.editPattern(_s.currentPattern()).clearTrack(0); });
		_editor.showTrack(0);
		_editor.showPage(Editor::Page::Seq);
		_editor.showSeqTab(0);
		_editor.tick();
		const float mm = static_cast<float>(_editor.getWidth()) / ui::UnitWidth;
		const auto row = _editor.seqPage().trigRowArea();
		const float pitch = static_cast<float>(row.getWidth()) / 16;
		// Step _s's middle in a row of 16: the steps' row (in groups, near enough) or a lane
		const auto at = [&](const juce::Rectangle<int> _r, const int _s)
		{
			return juce::Point<int>(_r.getX() + juce::roundToInt((static_cast<float>(_s) + 0.5f)
				* static_cast<float>(_r.getWidth()) / 16), _r.getCentreY());
		};
		const auto steps = [&](const int _n) { return juce::Point<int>(juce::roundToInt(static_cast<float>(_n) * pitch), 0); };
		const auto down = [&](const float _mm) { return juce::Point<int>(0, juce::roundToInt(_mm * mm)); };

		// VEL: a click sets a trig at the highest velocity, a second takes it off
		click(_editor, _editor.seqPage().seqButtonArea(SB::Vel).getCentre());
		click(_editor, at(row, 2));
		check(st(2).trig && st(2).velocity == 127, "VEL: a click on step 3 sets a trig at 127");
		click(_editor, at(row, 2));
		check(!st(2).trig, "VEL: a second click takes it off");
		// A horizontal drag from an empty step paints trigs, one from a trig erases
		drag(_editor, at(row, 1), steps(4));
		check(all(1, 5, [&](int s) { return st(s).trig && st(s).velocity == 127; }) && !st(0).trig && !st(6).trig,
			"VEL: a drag from step 2 to 6 paints five trigs at 127");
		drag(_editor, at(row, 4), steps(-2));
		check(st(1).trig && all(2, 4, [&](int s) { return !st(s).trig; }) && st(5).trig,
			"VEL: a drag from the trig on 5 back to 3 erases 3-5");
		// A vertical drag on a trig sets its velocity, 1/32 of the range per mm, the trig kept; on an empty step nothing
		drag(_editor, at(row, 1), down(16));
		check(st(1).trig && std::abs(st(1).velocity - 64) <= 1, "VEL: 16 mm down on step 2's trig: velocity "
			+ juce::String(st(1).velocity));
		drag(_editor, at(row, 7), down(-10));
		check(!st(7).trig, "VEL: a vertical drag on an empty step sets no trig");

		// ACCENT and SLIDE: a click toggles the step's, a drag paints or erases, the trigs left as they are
		click(_editor, _editor.seqPage().seqButtonArea(SB::Accent).getCentre());
		click(_editor, at(row, 1));
		check(st(1).accent && st(1).trig, "ACCENT: a click accents step 2, its trig kept");
		click(_editor, at(row, 1));
		check(!st(1).accent && st(1).trig, "ACCENT: a second click takes the accent off");
		drag(_editor, at(row, 0), steps(5));
		check(all(0, 5, [&](int s) { return st(s).accent; }) && !st(0).trig && !st(6).accent,
			"ACCENT: a drag from step 1 to 6 paints accents, no trig set");
		drag(_editor, at(row, 3), steps(2));
		check(all(0, 2, [&](int s) { return st(s).accent; }) && all(3, 5, [&](int s) { return !st(s).accent; }),
			"ACCENT: a drag from the accent on 4 erases 4-6");
		click(_editor, _editor.seqPage().seqButtonArea(SB::Slide).getCentre());
		click(_editor, at(row, 5));
		check(st(5).slide && st(5).trig && !st(5).accent, "SLIDE: a click slides step 6");
		drag(_editor, at(row, 8), steps(2));
		check(all(8, 10, [&](int s) { return st(s).slide; }) && !st(11).slide, "SLIDE: a drag paints slides on 9-11");
		click(_editor, _editor.seqPage().seqButtonArea(SB::Vel).getCentre());
		click(_editor, at(row, 9));
		check(st(9).trig && st(9).slide, "VEL again: a click sets a trig, the step's slide kept");

		// A lane (RESO), drawn on (ticket 36): a press locks its step at the height pointed, trig or not; a drag locks
		// each step crossed at the pointer's height; Alt takes them off; Shift moves the pressed step's Lock finely; a
		// double-click takes a Lock off
		click(_editor, _editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
		click(_editor, _editor.seqPage().lockMenuArea(index("t01_flt_res")).getCentre());
		check(_editor.seqPage().lockLanes() == 1, "+ LOCK: RESO's lane");
		const auto lane = _editor.seqPage().laneArea(0);
		auto* reso = _processor.parameter("t01_flt_res");
		const float resoWas = reso->getValue();
		// Step _s's centre at height _f of the lane, as the lane draws a value (0.6 mm inside its top and bottom)
		const auto height = [&](const int _s, const float _f)
		{
			const float h = static_cast<float>(lane.getHeight()) / mm;
			return juce::Point<int>(at(lane, _s).x, lane.getY() + juce::roundToInt((0.6f + (1 - _f) * (h - 1.2f)) * mm));
		};
		const auto lockValue = [&](const int _s)
		{
			const auto* l = lockOn(_s, "t01_flt_res");
			return l ? reso->convertTo0to1(l->value) : -1.0f;
		};
		click(_editor, height(1, 0.75f));
		click(_editor, height(7, 0.2f));
		// A lane draws 12 mm, a pixel 1/32 of it: within 0.05
		check(std::abs(lockValue(1) - 0.75f) < 0.05f && std::abs(lockValue(7) - 0.2f) < 0.05f && !st(7).trig
			&& reso->getValue() == resoWas, "a lane: a click at three quarters of step 2 (a trig) locks it at "
			+ juce::String(lockValue(1), 3) + ", at a fifth of step 8 (no trig) at " + juce::String(lockValue(7), 3)
			+ ", RESO left as it was");
		drag(_editor, height(10, 0.25f), steps(4));
		check(all(10, 14, [&](int s) { return std::abs(lockValue(s) - 0.25f) < 0.03f; }),
			"a lane: a drag at a quarter from step 11 to 15 draws them at " + juce::String(lockValue(12), 3));
		drag(_editor, height(11, 0.5f), steps(2), juce::ModifierKeys::altModifier);
		check(lockValue(10) >= 0 && lockValue(14) >= 0 && all(11, 13, [&](int s) { return !lockOn(s, "t01_flt_res"); }),
			"a lane: Alt and a drag from step 12 to 14 takes their Locks off, 11 and 15 kept");
		const float before = lockValue(1);
		drag(_editor, height(1, 0.1f), down(-8), juce::ModifierKeys::shiftModifier);
		// The first 0.8 mm only make the press a drag (Editor::mouseDrag): 7.2 mm count, 1/320 of the range each
		check(std::abs(lockValue(1) - before - 0.0225f) < 0.003f, "a lane: Shift and 8 mm up raise step 2's Lock from "
			+ juce::String(before, 3) + " to " + juce::String(lockValue(1), 3) + ", wherever the press");
		doubleClick(_editor, height(7, 0.5f));
		check(!lockOn(7, "t01_flt_res"), "a lane: a double-click on a Lock takes it off");
		// A trig taken off takes its Locks with it (spec 7)
		click(_editor, at(row, 1));
		check(!st(1).trig && st(1).lockCount == 0, "VEL: the trig on step 2 taken off, its Lock goes too");

		// The strips: a press on step 3's and a drag to step 6's put 3-6 in edit and open Sound; a drag on FREQ locks
		// each of them, a Lock without a note where there is no trig, FREQ itself unchanged
		_processor.editSequencer([](Sequencer& _s)
		{
			auto& p = _s.editPattern(_s.currentPattern());
			p.clearTrack(0);
			p.setTrig(0, 2, true);
		});
		_editor.tick();
		const auto strip = [&](const int _k)
		{
			return _editor.stepKeyArea(_k).getCentre() + juce::Point<int>(0, juce::roundToInt(21 * mm));
		};
		drag(_editor, strip(2), strip(5) - strip(2));
		check(_editor.page() == Editor::Page::Track, "a strip's press opens Sound");
		_editor.showFocus(0);
		openSection(_editor, 2);
		auto* freq = _processor.parameter("t01_flt_freq");
		const float freqWas = freq->getValue();
		drag(_editor, _editor.cellArea("t01_flt_freq").getCentre(), {freqWas < 0.5f ? 50 : -50, 0});
		const auto* f2 = lockOn(2, "t01_flt_freq");
		check(f2 && all(3, 5, [&](int s) { return lockOn(s, "t01_flt_freq") && lockOn(s, "t01_flt_freq")->value == f2->value
			&& !st(s).trig; }) && st(2).trig && !lockOn(6, "t01_flt_freq") && freq->getValue() == freqWas,
			"strips 3-6 dragged, then FREQ: a Lock on each, without a note on 4-6, FREQ left as it was");
		// A double-click on a cell takes the Locks of the steps in edit off (a step taken out of the edit by a press of
		// its own comes back with the Track page's steps, ticket 03 of .scratch/lockstep-v25)
		drag(_editor, _editor.cellArea("t01_flt_res").getCentre(), {40, 0});
		check(all(2, 5, [&](int s) { return lockOn(s, "t01_flt_res") != nullptr; }), "RESO dragged: a Lock on 3 to 6");
		doubleClick(_editor, _editor.cellArea("t01_flt_res").getCentre());
		check(all(2, 5, [&](int s) { return !lockOn(s, "t01_flt_res"); }) && lockOn(3, "t01_flt_freq"),
			"a double-click on RESO takes its Locks off the steps in edit, FREQ's kept");
		// A click outside leaves the edit: a drag then moves the parameter
		click(_editor, {10, 10});
		const int locksBefore = st(2).lockCount;
		drag(_editor, _editor.cellArea("t01_flt_freq").getCentre(), {freqWas < 0.5f ? 50 : -50, 0});
		check(freq->getValue() != freqWas && st(2).lockCount == locksBefore, "out of the edit, a drag on FREQ moves FREQ");
		freq->setValueNotifyingHost(freqWas);
		_processor.editSequencer([](Sequencer& _s) { _s.editPattern(_s.currentPattern()).clearTrack(0); });
		_editor.tick();
	}

	// Ticket 02 of .scratch/lockstep-v25: the Track page as the v25 mockup draws it (v25-four-pages.html, 1600 px
	// wide): its tiles' value boxes and its pads at the mockup's places; the head's arrows and machine list change
	// the machine, a value the machine hides leaving its box empty and the others in place; a value and a list each
	// dragged (Shift finer), stepped by the wheel and given their default back by a double-click; a pad's light
	// following its Track's Hits, a click on a pad selecting its Track; Escape closing a focus
	void trackTiles(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Track);
		editor.showTiles();
		editor.tick();
		const auto& page = editor.trackPage();
		// The mockup's pixels in the window's: 1600 of them across it
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b) { return std::abs(static_cast<float>(_a) - _b * s) <= 2; };
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		// The grid: 16 px margins, columns of 116 every 132; rows of tiles at 96, 332 and 512, a head of 48, lines of
		// 56; a value's box 6 px out on either side of its column, 2 short of its line (valueCell's hit)
		const auto col = [](const int _i) { return 10.0f + 132.0f * static_cast<float>(_i); };
		const float step = (1568.0f - 120) / 16;
		bool pads = true;
		for(const int k : {0, 7, 15})
			pads = pads && at(page.padArea(k), 16 + static_cast<float>(k) * (step + 8), 760, step, 68);
		check(pads, "the pads at the mockup's places: Track 1's " + page.padArea(0).toString() + ", 16's "
			+ page.padArea(15).toString());
		check(at(page.valueSlotArea(0, 0), col(0), 144, 128, 54) && at(page.valueSlotArea(1, 0), col(7), 144, 128, 54)
			&& at(page.valueSlotArea(2, 5), col(0), 436, 128, 54) && at(page.valueSlotArea(3, 0), col(5), 380, 128, 54)
			&& at(page.valueSlotArea(4, 0), col(9), 380, 128, 54)
			&& at(page.valueSlotArea(5, 0, 1), col(2), 560, 128, 54)
			&& at(page.valueSlotArea(8, 0), col(4), 560, 128, 54) && at(page.valueSlotArea(7, 0), col(9), 560, 128, 54),
			"the tiles' value boxes at the mockup's places: voice, layer, filter's second line, amp, EQ, drive 2, "
			"sends, LFO 2: " + page.valueSlotArea(0, 0).toString() + " | " + page.valueSlotArea(1, 0).toString() + " | "
			+ page.valueSlotArea(2, 5).toString() + " | " + page.valueSlotArea(3, 0).toString() + " | "
			+ page.valueSlotArea(4, 0).toString() + " | " + page.valueSlotArea(5, 0, 1).toString() + " | "
			+ page.valueSlotArea(8, 0).toString() + " | " + page.valueSlotArea(7, 0).toString());
		check(editor.cellArea("t01_flt_freq") == page.valueSlotArea(2, 0) && editor.cellArea("t01_level")
			== page.valueSlotArea(3, 0), "CUTOFF in the filter's first box, LEVEL in the amp's");
		snapshot(editor, _folder.getChildFile("track-tiles.png"));

		// The machine: the arrows step through the list and back; the list chooses one and closes
		auto* machine = processor.parameter("t01_machine");
		const auto& list = processor.machines();
		const auto choice = [&] { return juce::roundToInt(machine->convertFrom0to1(machine->getValue())); };
		const auto indexOf = [&](const Machine& _m)
		{
			return static_cast<int>(std::find(list.begin(), list.end(), _m) - list.begin());
		};
		const int first = choice();
		click(editor, page.machineArrowArea(1).getCentre());
		const int next = choice();
		click(editor, page.machineArrowArea(-1).getCentre());
		check(next != first && choice() == first, "the head's arrows: the next machine (" + juce::String(next)
			+ "), then back (" + juce::String(choice()) + ")");
		click(editor, page.machineNameArea().getCentre());
		const bool listed = page.machinesShown();
		snapshot(editor, _folder.getChildFile("track-machines.png"));
		const int kick = indexOf({Family::Machinedrum, 16});
		click(editor, page.machineEntryArea(kick).getCentre());
		check(listed && choice() == kick && !page.machinesShown(), "the machine's name lists the machines; ROUND KICK "
			"chosen there, the list closed");
		// A value its machine hides leaves its box empty, the others where they were: the Sampler's REPEAT GAP (Machine
		// 8) synced, its time given as GAP NOTE
		machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(processor.samplerChoice())));
		editor.tick();
		const auto boxes = [&]
		{
			std::map<juce::String, juce::Rectangle<int>> b;
			for(const auto& c : editor.cells())
				if(c.visible && c.parameter)
					b[c.parameter->getParameterID()] = editor.cellArea(c.parameter->getParameterID());
			return b;
		};
		auto* sync = processor.parameter("t01_gap_sync");
		const auto full = boxes();
		sync->setValueNotifyingHost(1);
		editor.tick();
		const auto fewer = boxes();
		int moved = 0;
		for(const auto& [id, r] : fewer)
			moved += full.count(id) && full.at(id) != r ? 1 : 0;
		check(full.count("t01_m8") && !fewer.count("t01_m8") && fewer.count("t01_gap_note") && moved == 0,
			"the Sampler's REPEAT GAP synced: Machine 8's box empty, GAP NOTE shown, " + juce::String(moved)
			+ " other moved");
		sync->setValueNotifyingHost(0);
		machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(first)));
		editor.tick();

		// A value: dragged up, finer with Shift, the wheel a 127th, a double-click its default
		{
			Gestures gestures;
			processor.addListener(&gestures);
			auto* freq = processor.parameter("t01_flt_freq");
			freq->setValueNotifyingHost(0.5f);
			editor.tick();
			const auto box = editor.cellArea("t01_flt_freq").getCentre();
			drag(editor, box, {0, -60});
			const float up = freq->getValue() - 0.5f;
			freq->setValueNotifyingHost(0.5f);
			drag(editor, box, {0, -60}, juce::ModifierKeys::shiftModifier);
			const float fine = freq->getValue() - 0.5f;
			check(up > 0.1f && fine > 0 && fine < up / 5 && gestures.begun == 2
				&& gestures.ended == 2, "CUTOFF dragged 60 px up: " + juce::String(up, 3) + ", with Shift "
				+ juce::String(fine, 3) + ", each one gesture");
			// CUTOFF runs 0 to 127: a 127th of its range is one
			freq->setValueNotifyingHost(freq->convertTo0to1(64));
			juce::MouseWheelDetails wheel{};
			wheel.deltaY = 1.0f;
			editor.mouseWheelMove(mouse(editor, box, box), wheel);
			const float notch = freq->convertFrom0to1(freq->getValue());
			check(juce::roundToInt(notch) == 65 && gestures.begun == 3 && gestures.ended == 3,
				"CUTOFF: a wheel's notch from 64 to " + juce::String(notch, 2) + ", one gesture");
			doubleClick(editor, box);
			check(freq->getValue() == freq->getDefaultValue(), "a double-click gives CUTOFF its default back");
			processor.removeListener(&gestures);
		}
		// A list on its tile's line: dragged a step every 4 mm (Shift a quarter as far), the wheel a step, a
		// double-click its default
		{
			auto* mode = processor.parameter("t01_flt_mode");
			const auto index = [&] { return juce::roundToInt(mode->convertFrom0to1(mode->getValue())); };
			mode->setValueNotifyingHost(mode->convertTo0to1(0));
			editor.tick();
			const auto box = editor.cellArea("t01_flt_mode").getCentre();
			const float mm = static_cast<float>(editor.getWidth()) / ui::UnitWidth;
			drag(editor, box, {0, -juce::roundToInt(9 * mm)});
			const int dragged = index();
			mode->setValueNotifyingHost(mode->convertTo0to1(0));
			drag(editor, box, {0, -juce::roundToInt(9 * mm)}, juce::ModifierKeys::shiftModifier);
			const int fine = index();
			juce::MouseWheelDetails wheel{};
			wheel.deltaY = 1.0f;
			editor.mouseWheelMove(mouse(editor, box, box), wheel);
			const int stepped = index();
			check(!editor.cellArea("t01_flt_mode").isEmpty() && dragged == 2 && fine == 0 && stepped == 1,
				"MODE: 9 mm up two steps (" + juce::String(dragged) + "), with Shift none (" + juce::String(fine)
				+ "), a wheel's notch one (" + juce::String(stepped) + ")");
			mode->setValueNotifyingHost(mode->convertTo0to1(2));
			editor.tick();
			doubleClick(editor, box);
			check(mode->getValue() == mode->getDefaultValue(), "a double-click gives MODE its default back, "
				+ juce::String(index()));
			editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
		}

		// A title opens its section's focus, Escape closes it
		click(editor, page.titleArea(2).getCentre());
		const bool focus = page.section() == 2;
		snapshot(editor, _folder.getChildFile("track-focus.png"));
		const bool escaped = editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
		check(focus && escaped && page.section() == -1 && !editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),
			"FILTER's title opens its focus, Escape closes it; with nothing open Escape goes to the host");

		// A pad lights while its Track sounds and goes out after; a click selects its Track
		{
			processor.prepareToPlay(44100, 256);
			juce::MidiBuffer midi;
			juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
			editor.tick();
			midi.addEvent(juce::MidiMessage::noteOn(1, 38, static_cast<juce::uint8>(127)), 0);
			processor.processBlock(buffer, midi);
			midi.clear();
			for(int i = 0; i < 8; ++i)
				processor.processBlock(buffer, midi);
			editor.tick();
			const bool lit = editor.sounding(2) && editor.repaintedPixels().intersectsRectangle(page.padArea(2));
			for(int i = 0; i < 4000 && (processor.liveTracks() & 4); ++i)
				processor.processBlock(buffer, midi);
			editor.tick(0.2);
			check(lit && !editor.sounding(2) && editor.repaintedPixels().intersectsRectangle(page.padArea(2)),
				"Track 3's pad lit while it sounds, its light out after, the pad repainted");
		}
		click(editor, page.padArea(9).getCentre());
		check(editor.track() == 9 && editor.page() == Editor::Page::Track, "a click on pad 10 selects Track 10");
		editor.showPage(Editor::Page::Seq);
		check(editor.track() == 9, "Track 10 still selected on Seq");
	}

	// Ticket 03 of .scratch/lockstep-v25: the Track page's steps as the v25 mockup draws them (render()'s steps, 1600
	// px wide): at the mockup's places; a press sets a trig and a second clears it, a drag paints; the right button
	// chooses steps for Locks, a value turned then locks each, a double-click takes the Locks off, Escape empties the
	// choice; a page past the length lengthens the Track; DOUBLE plays the steps again with all they hold, never past
	// 64; the step playing seen on a step chosen
	void trackSteps(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Track);
		editor.showTiles();
		editor.tick();
		const auto& page = editor.trackPage();
		const auto pattern = [&]() -> const Pattern&
		{
			return processor.sequencer().pattern(processor.currentPattern());
		};
		const auto edit = [&](const std::function<void(Pattern&)>& _edit)
		{
			processor.editSequencer([&](Sequencer& _s) { _edit(_s.editPattern(_s.currentPattern())); });
		};
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b)
			{
				return std::abs(static_cast<float>(_a) - _b * s) <= 2;
			};
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		const float w = (1568.0f - 15 * 8) / 16;
		bool placed = true;
		for(const int i : {0, 5, 15})
			placed = placed && at(page.stepArea(i), 16 + static_cast<float>(i) * (w + 8), 700, w, 28);
		check(placed, "the steps at the mockup's places: step 1's " + page.stepArea(0).toString() + ", 16's "
			+ page.stepArea(15).toString());

		const auto trig = [&](const int _n) { return pattern().step(0, _n).trig; };
		edit([](Pattern& _p) { _p.clearTrack(0); });
		click(editor, page.stepArea(0).getCentre());
		const bool set = trig(0);
		click(editor, page.stepArea(0).getCentre());
		check(set && !trig(0), "a press on step 1 sets its trig, a second clears it");
		const auto from = page.stepArea(1).getCentre();
		drag(editor, from, page.stepArea(4).getCentre() - from);
		check(!trig(0) && trig(1) && trig(2) && trig(3) && trig(4) && !trig(5), "a drag from step 2 to 5 paints them");
		drag(editor, from, page.stepArea(3).getCentre() - from);
		check(!trig(1) && !trig(2) && !trig(3) && trig(4), "a drag from a trig set clears the steps it crosses");

		// The right button chooses steps 3 to 6; CUTOFF dragged locks each; a double-click takes the Locks off
		const auto right = page.stepArea(2).getCentre();
		drag(editor, right, page.stepArea(5).getCentre() - right, juce::ModifierKeys::rightButtonModifier);
		const auto chosen = editor.lockSteps();
		check(chosen == std::set<int>{2, 3, 4, 5}, "the right button dragged from step 3 to 6 chooses them ("
			+ juce::String(static_cast<int>(chosen.size())) + ")");
		editor.tick();
		snapshot(editor, _folder.getChildFile("track-steps.png"));
		auto* freq = processor.parameter("t01_flt_freq");
		const auto index = static_cast<uint16_t>(freq->getParameterIndex());
		const auto box = editor.cellArea("t01_flt_freq").getCentre();
		drag(editor, box, {0, -60});
		int locked = 0;
		for(int n = 0; n < 16; ++n)
			locked += lockAt(pattern(), 0, n, index) ? 1 << n : 0;
		check(locked == 0b111100 && editor.lockSteps().size() == 4, "CUTOFF dragged: a Lock on steps 3 to 6 alone ("
			+ juce::String::toHexString(locked) + "), the steps still chosen");
		doubleClick(editor, box);
		check(!lockAt(pattern(), 0, 3, index), "a double-click on CUTOFF takes its Locks off");
		drag(editor, box, {0, -60});
		editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
		check(editor.lockSteps().empty(), "Escape empties the steps chosen");

		// A page past the length lengthens the Track to it; DOUBLE plays the steps again with their Locks
		edit([](Pattern& _p) { _p.trackLength[0] = 16; });
		editor.tick();
		click(editor, page.stepPageArea(1).getCentre());
		const bool longer = pattern().trackLength[0] == 32 && editor.stepPage() == 1;
		edit([](Pattern& _p) { _p.trackLength[0] = 16; });
		editor.showStepPage(0);
		editor.tick();
		click(editor, page.doubleArea().getCentre());
		const auto& p = pattern();
		check(longer && p.trackLength[0] == 32 && p.step(0, 20).trig && !p.step(0, 21).trig && lockAt(p, 0, 18, index)
			&& lockAt(p, 0, 21, index) && !lockAt(p, 0, 22, index), "steps 17-32 shown lengthens the Track to 32; "
			"DOUBLE: 32 steps, 17 to 32 as 1 to 16 with their trigs and Locks");
		edit([](Pattern& _p) { _p.trackLength[0] = 48; });
		editor.tick();
		click(editor, page.doubleArea().getCentre());
		check(pattern().trackLength[0] == 48, "DOUBLE does nothing where the steps would pass 64");
		edit([](Pattern& _p) { _p.trackLength[0] = 16; });
		editor.tick();

		// The step playing: a green line under it, over the red frame of a step chosen
		const auto choose = page.stepArea(0).getCentre();
		editor.mouseDown(mouse(editor, choose, choose, 1, juce::ModifierKeys::rightButtonModifier));
		editor.mouseUp(mouse(editor, choose, choose, 1, juce::ModifierKeys::rightButtonModifier));
		Transport transport;
		processor.setPlayHead(&transport);
		constexpr int Block = 256;
		constexpr double Rate = 44100;
		processor.prepareToPlay(Rate, Block);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), Block);
		juce::MidiBuffer midi;
		for(int at2 = 0; at2 < 8 * Block && processor.playingStep(0) != 0; at2 += Block)
		{
			transport.quarters = at2 / (Rate / 2);
			processor.processBlock(buffer, midi);
		}
		processor.setPlayHead(nullptr);
		editor.tick();
		const auto cell = page.stepArea(0);
		const auto shot = memorySnapshot(editor, cell.withHeight(cell.getHeight() + juce::roundToInt(6 * s)));
		int green = 0;
		for(int y = 0; y < shot.getHeight(); ++y)
			for(int x = 0; x < shot.getWidth(); ++x)
				green += shot.getPixelAt(x, y).getGreen() > 150 && shot.getPixelAt(x, y).getRed() < 80 ? 1 : 0;
		check(processor.playingStep(0) == 0 && editor.lockSteps() == std::set<int>{0} && green > cell.getWidth(),
			"step 1 chosen and playing: its green line seen (" + juce::String(green) + " pixels)");
	}

	// Ticket 04 of .scratch/lockstep-v25: the Pattern page as the v25 mockup draws it (patternRows(), 1600 px wide):
	// its steps and STEP's values at the mockup's places; a row's steps set, painted and chosen as the Track page's; the
	// steps chosen on Pattern are those the Track page locks, and back; STEP writes every step chosen, their cells
	// repainted; a Track's length and scale its own, the pattern's length AUTO the longest; a row's number shows its
	// Track on the Track page, its name selects it
	void patternRows(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Pattern);
		editor.tick();
		const auto& page = editor.patternPage();
		const auto pattern = [&]() -> const Pattern&
		{
			return processor.sequencer().pattern(processor.currentPattern());
		};
		const auto edit = [&](const std::function<void(Pattern&)>& _edit)
		{
			processor.editSequencer([&](Sequencer& _s) { _edit(_s.editPattern(_s.currentPattern())); });
		};
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b)
			{
				return std::abs(static_cast<float>(_a) - _b * s) <= 2;
			};
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		// The rows: a step PW wide every PW + 6 from the second column (148), 26 high every 32 from 136; STEP's values
		// a column each from 712, their box 6 px out
		const float pw = (10 * 116.0f + 9 * 16 - 15 * 6) / 16;
		const auto col = [](const int _i) { return 16 + 132.0f * static_cast<float>(_i); };
		bool placed = true;
		for(const auto& [t, i] : std::vector<std::pair<int, int>>{{0, 0}, {7, 9}, {15, 15}})
			placed = placed && at(page.stepArea(t, i), 148 + static_cast<float>(i) * (pw + 6),
				136 + 32 * static_cast<float>(t), pw, 26);
		check(placed, "the rows' steps at the mockup's places: Track 1's first " + page.stepArea(0, 0).toString()
			+ ", Track 16's last " + page.stepArea(15, 15).toString());

		edit([](Pattern& _p) { _p.clear(); });
		const auto trig = [&](const int _t, const int _n) { return pattern().step(_t, _n).trig; };
		click(editor, page.stepArea(3, 0).getCentre());
		const auto from = page.stepArea(3, 2).getCentre();
		drag(editor, from, page.stepArea(3, 5).getCentre() - from);
		check(trig(3, 0) && !trig(3, 1) && trig(3, 2) && trig(3, 5) && !trig(3, 6) && !trig(2, 3),
			"Track 4's row: a press sets step 1, a drag paints 3 to 6, no other row touched");

		// Chosen on Pattern, the Track page locks them; chosen there, Pattern shows them
		const auto right = page.stepArea(1, 2).getCentre();
		drag(editor, right, page.stepArea(1, 4).getCentre() - right, juce::ModifierKeys::rightButtonModifier);
		const auto other = page.stepArea(3, 2).getCentre();
		editor.mouseDown(mouse(editor, other, other, 1, juce::ModifierKeys::rightButtonModifier));
		editor.mouseUp(mouse(editor, other, other, 1, juce::ModifierKeys::rightButtonModifier));
		const auto chosen = editor.chosenSteps();
		check(chosen == std::vector<std::pair<int, int>>{{1, 2}, {1, 3}, {1, 4}, {3, 2}}, "the right button chooses "
			"Track 2's steps 3 to 5 and Track 4's step 3 (" + juce::String(static_cast<int>(chosen.size())) + ")");
		editor.tick();
		snapshot(editor, _folder.getChildFile("pattern-rows.png"));
		click(editor, page.numberArea(1).getCentre());
		const bool opened = editor.page() == Editor::Page::Track && editor.track() == 1;
		check(opened && editor.lockSteps() == std::set<int>{2, 3, 4}, "Track 2's number opens it on the Track page, "
			"which locks its steps chosen on Pattern (" + juce::String(static_cast<int>(editor.lockSteps().size())) + ")");
		auto* freq = processor.parameter("t02_flt_freq");
		const auto index = static_cast<uint16_t>(freq->getParameterIndex());
		const auto box = editor.cellArea("t02_flt_freq").getCentre();
		drag(editor, box, {0, -60});
		check(lockAt(pattern(), 1, 2, index) && lockAt(pattern(), 1, 4, index) && !lockAt(pattern(), 3, 2, index),
			"CUTOFF dragged on Track 2: Locks on its steps chosen, none on Track 4's");
		const auto eight = editor.trackPage().stepArea(7).getCentre();
		editor.mouseDown(mouse(editor, eight, eight, 1, juce::ModifierKeys::rightButtonModifier));
		editor.mouseUp(mouse(editor, eight, eight, 1, juce::ModifierKeys::rightButtonModifier));
		editor.showPage(Editor::Page::Pattern);
		editor.tick();
		check(editor.stepChosen(1, 7) && editor.stepChosen(3, 2), "step 8 chosen on the Track page shows on Pattern, "
			"Track 4's still chosen");

		// STEP writes every step chosen, and their cells repaint
		edit([](Pattern& _p) { _p.setTrig(3, 2, true, 100); });
		editor.tick();
		drag(editor, page.stepValueArea(0).getCentre(), {0, -40});
		const int velocity = pattern().step(1, 2).velocity;
		bool same = velocity > 100;
		for(const auto& [t, n] : editor.chosenSteps())
			same = same && pattern().step(t, n).velocity == velocity;
		juce::MouseWheelDetails wheel{};
		wheel.deltaY = 1.0f;
		editor.mouseWheelMove(mouse(editor, page.stepValueArea(4).getCentre(), page.stepValueArea(4).getCentre()),
			wheel);
		click(editor, page.stepValueArea(8).getCentre());
		editor.tick();
		const bool marked = editor.repaintedPixels().intersectsRectangle(page.stepArea(3, 2));
		check(same && pattern().step(3, 2).ratchets == 2 && pattern().step(1, 7).ratchets == 2
			&& pattern().step(3, 2).accent && pattern().step(1, 3).accent && marked && editor.stepChosen(1, 7),
			"STEP: velocity dragged to " + juce::String(velocity) + " on every step chosen, the wheel's notch 2 "
			"ratchets, ACCENT on, Track 4's trig repainted with its marks, the steps still chosen");
		doubleClick(editor, page.stepValueArea(4).getCentre());
		check(pattern().step(1, 2).ratchets == 1, "a double-click gives RATCHETS a new step's value");
		editor.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
		check(editor.chosenSteps().empty(), "Escape empties the steps chosen");

		// Each Track's length and scale; the pattern's length AUTO the longest, a click fixes it
		const auto len = page.lengthArea(2).getCentre();
		drag(editor, len, {0, juce::roundToInt(4 * 8 * s)});	// down four units of 8 px
		click(editor, page.scaleArea(2).getCentre());
		edit([](Pattern& _p)
		{
			_p.trackLength[5] = 32;
			_p.masterLength = Pattern::AutoLength;
		});
		editor.tick();
		const bool polymetric = pattern().trackLength[2] == 12
			&& pattern().trackScale[2] == StepScale::OneAndHalf && pattern().length() == 32
			&& pattern().masterLength == Pattern::AutoLength;
		click(editor, page.patternLengthArea().getCentre());
		check(polymetric && pattern().masterLength == 32, "Track 3's length dragged to "
			+ juce::String(pattern().trackLength[2]) + ", its scale 1.5x; the pattern's AUTO length the longest, 32; "
			"a click fixes it at 32");

		// A row's name selects its Track, staying on Pattern
		click(editor, page.nameArea(6).getCentre());
		check(editor.track() == 6 && editor.page() == Editor::Page::Pattern, "Track 7's name selects it");
	}

	// Ticket 05 of .scratch/lockstep-v25: the Pattern page's list and chain as the v25 mockup draws them
	// (patternList(), renderPattern()'s chain): the list at the mockup's places; a pattern asked for in it plays at the
	// end of the one playing, on the sequencer; COPY, PASTE (a second click in the head) and DUPLICATE keep steps,
	// their settings and Locks; the chain's entries, their repeats and FILL written into ChainEntry and played
	void patternList(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Pattern);
		editor.tick();
		const auto& page = editor.patternPage();
		const auto& seq = processor.sequencer();
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b) { return std::abs(static_cast<float>(_a) - _b * s) <= 2; };
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		const float pw = (10 * 116.0f + 9 * 16 - 15 * 6) / 16;

		// A01: a trig with its settings and a Lock
		auto* freq = processor.parameter("t01_flt_freq");
		const auto index = static_cast<uint16_t>(freq->getParameterIndex());
		processor.editSequencer([&](Sequencer& _s)
		{
			auto& a = _s.editPattern(0);
			a.clear();
			a.setTrig(0, 0, true, 90);
			a.step(0, 0).ratchets = 3;
			a.setLock(0, 4, index, 0.25f);
		});
		const auto sameAsA01 = [&](const int _index)
		{
			const auto& p = seq.pattern(_index);
			return p.step(0, 0).trig && p.step(0, 0).velocity == 90 && p.step(0, 0).ratchets == 3
				&& lockAt(p, 0, 4, index);
		};

		click(editor, page.patternArea().getCentre());
		editor.tick();
		const bool open = page.list() == PatternPage::List::Open;
		snapshot(editor, _folder.getChildFile("pattern-list.png"));
		check(open && at(page.listArea(0), 148, 124, pw, 52) && at(page.listArea(16 + 2), 148 + 2 * (pw + 6), 188, pw,
			52) && at(page.chainEntryArea(0), 148, 792, 2 * pw + 6, 26), "the pattern's name opens the list; A01, B03 "
			"and the chain's first box at the mockup's places (" + page.listArea(18).toString() + ")");

		// Asked for in the list, A03 plays at the end of A01, which plays on until then
		Transport transport;
		processor.setPlayHead(&transport);
		constexpr int Block = 256;
		constexpr double Rate = 44100;
		processor.prepareToPlay(Rate, Block);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), Block);
		juce::MidiBuffer midi;
		int64_t played = 0;
		const auto playTo = [&](const double _quarters)
		{
			while(played / (Rate / 2) < _quarters)
			{
				transport.quarters = static_cast<double>(played) / (Rate / 2);
				processor.processBlock(buffer, midi);
				played += Block;
			}
			editor.tick();
		};
		playTo(1);
		click(editor, page.listArea(2).getCentre());
		playTo(1.1);
		const bool shut = page.list() == PatternPage::List::Shut;
		snapshot(editor, _folder.getChildFile("pattern-next.png"));
		playTo(3.9);
		const bool waits = processor.currentPattern() == 0 && processor.askedPattern() == 2;
		playTo(4.2);
		check(shut && waits && processor.currentPattern() == 2 && processor.askedPattern() < 0, "A03 asked for in the "
			"list shuts it, waits for A01's end, then plays (" + juce::String(processor.currentPattern()) + ")");

		// COPY A01 from its menu, PASTE over A05 from A05's, DUPLICATE A01 into the next empty slot (A02)
		const auto menu = [&](const int _index, const int _item)
		{
			const auto c = page.listArea(_index).getCentre();
			editor.mouseDown(mouse(editor, c, c, 1, juce::ModifierKeys::rightButtonModifier));
			editor.mouseUp(mouse(editor, c, c, 1, juce::ModifierKeys::rightButtonModifier));
			editor.tick();
			click(editor, editor.selectorItemArea(_item).getCentre());
			editor.tick();
		};
		click(editor, page.patternArea().getCentre());
		menu(0, 1);
		menu(4, 2);
		menu(0, 3);
		const bool listed = sameAsA01(4) && sameAsA01(1) && processor.askedPattern() < 0;
		playTo(4.4);
		check(listed && sameAsA01(4) && sameAsA01(1) && processor.askedPattern() == 1, "copy A01, paste over A05, "
			"duplicate A01 into A02: steps, settings and Locks kept; A02 asked for");

		// PASTE over the pattern playing (A03) asks first, a second click pastes
		click(editor, page.patternArea().getCentre());
		click(editor, page.actionArea(1).getCentre());
		const bool asksFirst = !sameAsA01(2);
		click(editor, page.actionArea(1).getCentre());
		check(asksFirst && sameAsA01(2), "PASTE over A03: the first click asks, the second pastes");
		click(editor, page.actionArea(0).getCentre());

		// The chain: + opens the list to add A01 and A05, + again shuts it; A01 twice, A05 in fill
		click(editor, page.chainPlusArea().getCentre());
		const bool adding = page.list() == PatternPage::List::Chain;
		click(editor, page.listArea(0).getCentre());
		click(editor, page.listArea(4).getCentre());
		click(editor, page.chainPlusArea().getCentre());
		click(editor, page.chainRepeatsArea(0).getCentre());
		juce::MouseWheelDetails wheel{};
		wheel.deltaY = 1.0f;
		const auto r1 = page.chainRepeatsArea(1).getCentre();
		editor.mouseWheelMove(mouse(editor, r1, r1), wheel);
		click(editor, page.chainFillArea(1).getCentre());
		const bool written = seq.chainLength() == 2 && seq.chainEntry(0).pattern == 0 && seq.chainEntry(0).repeats == 2
			&& !seq.chainEntry(0).fill && seq.chainEntry(1).pattern == 4 && seq.chainEntry(1).repeats == 2
			&& seq.chainEntry(1).fill;
		check(adding && written && page.list() == PatternPage::List::Shut, "+ adds A01 and A05 to the chain from the "
			"list, a click and the wheel give each two repeats, FILL on A05's");

		// CHAIN on: it takes over at the end of the pattern playing (A02, asked for, at quarter 12), where the host's
		// position falls in it, its passes laid end to end from 0 (Sequencer::setChain): A01 twice (0-8), A05 twice in
		// fill (8-16), and round again
		playTo(8.2);
		click(editor, page.chainSwitchArea().getCentre());
		playTo(12.2);
		const bool fill = processor.chainSlot() == 1 && processor.currentPattern() == 4 && processor.chainPass() == 1
			&& processor.fillPlaying();
		snapshot(editor, _folder.getChildFile("pattern-chain.png"));
		playTo(16.2);
		const bool first = processor.chainSlot() == 0 && processor.currentPattern() == 0 && processor.chainPass() == 0
			&& !processor.fillPlaying();
		playTo(20.2);
		check(fill && first && processor.chainSlot() == 0 && processor.currentPattern() == 0
			&& processor.chainPass() == 1, "CHAIN on: A05's second pass in fill, then A01 twice (slot "
			+ juce::String(processor.chainSlot()) + ", pass " + juce::String(processor.chainPass()) + ")");
		click(editor, page.chainRemoveArea(0).getCentre());
		check(seq.chainLength() == 1 && seq.chainEntry(0).pattern == 4, "x removes A01's entry");

		// A02 asked again from the list while the chain plays, though parameter "pattern" still names it
		playTo(20.4);
		click(editor, page.patternArea().getCentre());
		click(editor, page.listArea(1).getCentre());
		playTo(20.6);
		const bool reasked = processor.askedPattern() == 1;
		click(editor, page.patternArea().getCentre());
		click(editor, page.listArea(0).getCentre());
		playTo(20.8);
		check(reasked && processor.askedPattern() == 0, "A02, then A01, asked again from the list while the chain "
			"plays");

		// The pattern playing asked again (A01 no longer); CHAIN off: that pattern plays on past its pass, the chain no
		// longer
		click(editor, page.patternArea().getCentre());
		click(editor, page.listArea(processor.currentPattern()).getCentre());
		click(editor, page.chainSwitchArea().getCentre());
		playTo(21);
		const bool ending = processor.chainSlot() >= 0 && processor.askedPattern() == processor.currentPattern();
		const int playing = processor.currentPattern();
		playTo(24.2);
		check(ending && processor.chainSlot() < 0 && processor.currentPattern() == playing, "CHAIN off: it ends at "
			"the end of the pattern playing, which plays on (" + juce::String(processor.currentPattern()) + ")");
		processor.setPlayHead(nullptr);
	}

	// Ticket 23, LIVE: a click on Seq's LIVE turns it on; with the host's transport playing, a cell dragged on Sound is a
	// Lock of the step playing, the parameter moving too; a second click turns it off
	void liveGestures()
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Seq);
		editor.tick();
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Live).getCentre());
		check(processor.live(), "LIVE: a click turns it on");
		Transport transport;
		processor.setPlayHead(&transport);
		constexpr int Block = 256;
		constexpr double Rate = 44100;
		processor.prepareToPlay(Rate, Block);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), Block);
		juce::MidiBuffer midi;
		for(int at = 0; at < 40 * Block; at += Block)
		{
			transport.quarters = at / (Rate / 2);
			processor.processBlock(buffer, midi);
		}
		const int step = processor.playingStep(0);
		editor.showPage(Editor::Page::Track);
		editor.tick();
		auto* freq = processor.parameter("t01_flt_freq");
		const float was = freq->getValue();
		drag(editor, editor.cellArea("t01_flt_freq").getCentre(), {was < 0.5f ? 50 : -50, 0});
		processor.takeLive();
		processor.setPlayHead(nullptr);
		const auto& p = processor.sequencer().pattern(processor.currentPattern());
		const auto* locks = step >= 0 ? p.locks(0, step) : nullptr;
		const bool locked = locks && p.step(0, step).lockCount == 1
			&& locks[0].parameter == freq->getParameterIndex()
			&& std::abs(locks[0].value - freq->convertFrom0to1(freq->getValue())) < 1e-3f;
		check(locked && freq->getValue() != was && !p.step(0, step).trig, "LIVE: FREQ dragged while step "
			+ juce::String(step + 1) + " plays is its Lock, FREQ moved too");
		editor.showPage(Editor::Page::Seq);
		editor.tick();
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Live).getCentre());
		check(!processor.live(), "LIVE: a second click turns it off");
	}

	// Ticket 40: Detail's step chosen (step 1 at first) shows the step playing, its green line over the frame's bottom
	// edge, which hid it
	void chosenStepPlays()
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Seq);
		editor.showSeqTab(0);
		editor.tick();
		Transport transport;
		processor.setPlayHead(&transport);
		constexpr int Block = 256;
		constexpr double Rate = 44100;
		processor.prepareToPlay(Rate, Block);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), Block);
		juce::MidiBuffer midi;
		for(int at = 0; at < 8 * Block && processor.playingStep(0) != 0; at += Block)
		{
			transport.quarters = at / (Rate / 2);
			processor.processBlock(buffer, midi);
		}
		processor.setPlayHead(nullptr);
		check(processor.playingStep(0) == 0, "step 1 plays");
		editor.tick();
		const auto shot = memorySnapshot(editor, editor.getLocalBounds());
		const auto row = editor.seqPage().trigRowArea();
		const int unit = juce::roundToInt(static_cast<float>(editor.getWidth()) / ui::UnitWidth);
		int green = 0;
		for(int y = row.getBottom(); y < row.getBottom() + 3 * unit; ++y)
		{
			for(int x = row.getX(); x < row.getX() + row.getWidth() / 16; ++x)
			{
				const auto c = shot.getPixelAt(x, y);
				green += c.getGreen() > 150 && c.getRed() < 100;
			}
		}
		check(green > row.getWidth() / 32, "step 1 chosen and playing shows its green line: "
			+ juce::String(green) + " green pixels under it");
	}

	// Ticket 40, a pattern grown by a page: Detail's COPY takes the page of 16 steps shown, a page's light past the
	// Track's length lengthens it to that page, PASTE puts the steps and their Locks there
	void pageCopy()
	{
		Processor processor;
		Editor editor(processor);
		const int pattern = processor.currentPattern();
		auto* freq = processor.parameter("t01_flt_freq");
		const auto index = static_cast<uint16_t>(freq->getParameterIndex());
		processor.editSequencer([&](Sequencer& _s)
		{
			auto& p = _s.editPattern(pattern);
			p.clearTrack(0);
			p.trackLength[0] = 16;
			p.step(0, 2).trig = true;
			p.step(0, 9).trig = true;
			p.setLock(0, 9, index, 40.0f);
			p.step(0, 20).trig = true;		// past the length, kept as it was
		});
		editor.showTrack(0);
		editor.showPage(Editor::Page::Seq);
		editor.showSeqTab(0);
		editor.tick();
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Copy).getCentre());
		click(editor, editor.stepPageArea(1).getCentre());
		editor.tick();
		const auto& p = processor.sequencer().pattern(pattern);
		check(p.trackLength[0] == 32, "the light of 17-32 lengthens Track 1 to 32: " + juce::String(p.trackLength[0]));
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Paste).getCentre());
		editor.tick();
		const auto& q = processor.sequencer().pattern(pattern);
		bool same = true;
		for(int s = 0; s < 16; ++s)
			same = same && q.step(0, 16 + s).trig == q.step(0, s).trig && q.step(0, 16 + s).lockCount
				== q.step(0, s).lockCount;
		const auto* locks = q.locks(0, 25);
		check(same && locks && locks[0].parameter == index && locks[0].value == 40.0f && !q.step(0, 20).trig,
			"PASTE puts steps 1-16 and their Locks on 17-32");
		check(q.step(0, 2).trig && q.step(0, 9).lockCount == 1, "the page copied unchanged");
	}

	// PAT LEN back to zero: the automatic length, whose value a drag starts from
	void patternLengthAuto()
	{
		Processor processor;
		Editor editor(processor);
		const int pattern = processor.currentPattern();
		processor.editSequencer([&](Sequencer& _s)
		{
			_s.editPattern(pattern).masterLength = 48;
			_s.editPattern(pattern).trackLength[3] = 20;
		});
		editor.showPage(Editor::Page::Seq);
		editor.tick();
		const auto at = editor.seqPage().seqButtonArea(SeqPage::SeqButton::PatLength).getCentre();
		doubleClick(editor, at);
		editor.tick();
		const auto& p = processor.sequencer().pattern(pattern);
		check(p.masterLength == Pattern::AutoLength && p.length() == 32, "PAT LEN double-clicked: automatic, 32 for a Track"
			" of 20, got " + juce::String(p.masterLength) + " / " + juce::String(p.length()));
		drag(editor, at, {40, 0});
		editor.tick();
		check(p.masterLength > 32, "PAT LEN dragged from automatic starts at 32: " + juce::String(p.masterLength));
	}

	// Ticket 24, each read back from the Processor: Browse's MACHINES (a double-click, PUT ON TRACK, a drag onto Track 7
	// put the machine on), Master's M and S (the sequencer's mute and solo) and THR on the curve (the threshold, in one
	// gesture), FX's cells (a drag in one gesture, SYNC showing TIME or RATE), the Menu's TEMPO
	void machinesMasterFx(Editor& _editor, Processor& _processor)
	{
		const auto px = [&](const float _x, const float _y)
		{
			const float s = static_cast<float>(_editor.getWidth()) / ui::UnitWidth;
			return juce::Point<int>(juce::roundToInt((_x + ui::PageDX) * s), juce::roundToInt((_y + ui::PageDY) * s));
		};
		const auto plain = [&](const char* _id)
		{
			const auto* p = _processor.parameter(_id);
			return juce::roundToInt(p->convertFrom0to1(p->getValue()));
		};
		{
			auto* m1 = _processor.parameter("t01_machine");
			auto* m7 = _processor.parameter("t07_machine");
			const float was1 = m1->getValue(), was7 = m7->getValue();
			_editor.showTrack(0);
			_editor.showPage(Editor::Page::Browse);
			click(_editor, _editor.browsePage().treeArea(3).getCentre());
			_editor.tick();
			doubleClick(_editor, _editor.browsePage().rowArea(3).getCentre());
			check(plain("t01_machine") == 3, "MACHINES: a double-click on row 4 puts machine 3 on Track 1");
			click(_editor, _editor.browsePage().rowArea(4).getCentre());
			click(_editor, _editor.browsePage().padArea(0).getCentre());
			check(plain("t01_machine") == 4, "MACHINES: row 5 chosen, then Track 1's pad");
			_editor.tick();
			drag(_editor, _editor.browsePage().rowArea(5).getCentre(), _editor.browsePage().padArea(6).getCentre()
				- _editor.browsePage().rowArea(5).getCentre());
			check(plain("t07_machine") == 5 && _editor.track() == 6, "MACHINES: row 6 dragged onto Track 7's pad puts "
				"machine 5 there and selects it, " + juce::String(plain("t07_machine")));
			_editor.showTrack(0);
			m1->setValueNotifyingHost(was1);
			m7->setValueNotifyingHost(was7);
			_editor.tick();
		}
		{
			_editor.showPage(Editor::Page::Master);
			_editor.tick();
			const auto& seq = _processor.sequencer();
			// Track 3's row in the v17 grammar (ticket 12, mockup v17-master.html in its pixels): 27 px a row from 46,
			// M at 568 and S at 588 after the meter, 6 mm boxes 4 px under the row's top
			const float ms = ui::sy(46 + 2 * 27 + 4) + 3, mX = ui::sx(568) + 3, sX = ui::sx(588) + 3;
			click(_editor, px(mX, ms));
			_editor.tick();
			check(seq.mute(2) && _editor.repainted() > 0, "Master: a click on Track 3's M mutes it, drawn");
			click(_editor, px(mX, ms));
			check(!seq.mute(2), "Master: a second click unmutes it");
			click(_editor, px(sX, ms));
			check(seq.solo(2), "Master: a click on Track 3's S solos it");
			click(_editor, px(sX, ms));
			check(!seq.solo(2), "Master: a second click takes the solo off");
			_editor.tick();

			Gestures gestures;
			auto* on = _processor.parameter("master_on");
			const float onWas = on->getValue();
			on->setValueNotifyingHost(0);
			_processor.addListener(&gestures);
			auto* thr = _processor.parameter("master_threshold");
			const float was = thr->getValue();
			thr->setValueNotifyingHost(0.5f);
			const float before = thr->getValue();
			// The curve: the compressor panel's 80 x 80 mm, 20 px in and 50 px under its top
			drag(_editor, px(ui::sx(710) + 40, ui::sy(96) + 40), px(25, 0) - px(0, 0));
			// Ticket 29: Master off, the drag turns it on, a gesture of its own
			check(thr->getValue() - before > 0.15f && on->getValue() > 0.5f && gestures.begun == 2 && gestures.ended == 2,
				"Master: THR dragged 25 mm right on the curve raises the threshold from "
					+ juce::String(before, 3) + " to "
				+ juce::String(thr->getValue(), 3) + " in one gesture, and turns Master on in another");
			_processor.removeListener(&gestures);
			// The redesign's words: off then on in the compressor's title, a click on a word chooses it
			{
				on->setValueNotifyingHost(0);
				const auto area = (_editor.cellArea("master_on").toFloat() / 3.0f).translated(-ui::PageDX, -ui::PageDY);
				const float onX = area.getX() + ui::Painter::textWidth("off", ui::Px{16}, 600) + ui::WordGap + 1;
				click(_editor, px(onX, area.getCentreY()));
				const bool chosen = on->getValue() > 0.5f;
				click(_editor, px(area.getX() + 1, area.getCentreY()));
				check(chosen && on->getValue() < 0.5f,
					"Master: a click on the word On turns the compressor on, on Off off");
			}
			// A compressor's cell dragged turns it on too; Main's volume does not
			on->setValueNotifyingHost(0);
			drag(_editor, _editor.cellArea("master_ratio").getCentre(), {30, 0});
			const bool byRatio = on->getValue() > 0.5f;
			on->setValueNotifyingHost(0);
			auto* volume = _processor.parameter("master_volume");
			const float volumeWas = volume->getValue();
			drag(_editor, _editor.cellArea("master_volume").getCentre(), {-30, 0});
			check(byRatio && on->getValue() < 0.5f && volume->getValue() != volumeWas,
				"Master: RATIO dragged turns Master on, MAIN's fader does not");
			volume->setValueNotifyingHost(volumeWas);
			on->setValueNotifyingHost(onWas);
			thr->setValueNotifyingHost(was);
		}
		{
			// Ticket 31: a knob dragged up raises it as far as dragged right, down lowers it; Shift a tenth as far; a
			// drag up that strays sideways moves it as far as a straight one
			_editor.showPage(Editor::Page::Fx);
			_editor.showFx(2);
			_editor.tick();
			auto* depth = _processor.parameter("chorus_depth");
			const float was = depth->getValue();
			const auto at = _editor.cellArea("chorus_depth").getCentre();
			const auto moved = [&](const juce::Point<int> _by, const int _mods)
			{
				depth->setValueNotifyingHost(0.5f);
				const float from = depth->getValue();
				drag(_editor, at, _by, _mods);
				return depth->getValue() - from;
			};
			const float right = moved({20, 0}, 0), up = moved({0, -20}, 0), down = moved({0, 20}, 0);
			const float upFine = moved({0, -20}, juce::ModifierKeys::shiftModifier);
			const float stray = moved({6, -20}, 0);
			check(right > 0.05f && std::abs(up - right) < 0.01f && std::abs(down + right) < 0.01f
				&& std::abs(upFine - right / 10) < 0.005f && std::abs(stray - up) < 0.01f,
				"a knob: right " + juce::String(right, 3) + ", up " + juce::String(up, 3) + ", down " + juce::String(down, 3)
				+ ", up with Shift " + juce::String(upFine, 3) + ", up straying right " + juce::String(stray, 3));
			depth->setValueNotifyingHost(was);
		}
		{
			_editor.showPage(Editor::Page::Fx);
			_editor.tick();
			// The rows: a click on the chorus's row opens its detail, its thumbnails another's, "all effects" the rows
			click(_editor, _editor.fxPage().rowArea(2).getTopLeft() + juce::Point<int>(20, 20));
			const bool opened = _editor.fxPage().shown() == 2;
			click(_editor, _editor.fxPage().thumbArea(1).getCentre());
			const bool other = _editor.fxPage().shown() == 1;
			click(_editor, _editor.fxPage().backArea().getCentre());
			check(opened && other && _editor.fxPage().shown() == -1, "FX: a row opens its effect, a thumbnail another, "
				"all effects the rows");
			_editor.showFx(2);
			_editor.tick();
			Gestures gestures;
			_processor.addListener(&gestures);
			auto* depth = _processor.parameter("chorus_depth");
			const float before = depth->getValue();
			const int sign = before < 0.5f ? 1 : -1;
			drag(_editor, _editor.cellArea("chorus_depth").getCentre(), {sign * 60, 0});
			check((depth->getValue() - before) * static_cast<float>(sign) > 0.2f && gestures.begun == 1
				&& gestures.ended == 1, "FX: a drag on the chorus's DEPTH moves it in one gesture");
			_processor.removeListener(&gestures);
			depth->setValueNotifyingHost(before);
			// The chorus's types in words: a click on BUCKET BRIGADE chooses it and shows its X-OVER
			auto* chorusType = _processor.parameter("chorus_type");
			const float typeWas = chorusType->getValue();
			click(_editor, _editor.fxPage().typeArea(3).getCentre());
			_editor.tick();
			check(plain("chorus_type") == 3 && !_editor.cellArea("chorus_xover").isEmpty(),
				"FX: BUCKET BRIGADE clicked in the chorus's types shows X-OVER");
			chorusType->setValueNotifyingHost(typeWas);
			// The delay's SYNC, after its eight: TIME a note length or the source's own, RATE after the eight, as it
			// says
			_editor.showFx(0, 1);
			_editor.tick();
			const int sync = plain("delay_sync");
			click(_editor, _editor.cellArea("delay_sync").getCentre());
			_editor.tick();
			const bool synced = plain("delay_sync") != 0;
			const bool echo = plain("delay_source") == 0;
			const bool rate = !_editor.cellArea("delay_free").isEmpty();
			_editor.showFx(0, 0);
			_editor.tick();
			check(plain("delay_sync") != sync && _editor.cellArea("delay_note").isEmpty() != synced && rate != synced
				&& _editor.cellArea(echo ? "echo_time" : "delay_time").isEmpty() == synced
				&& _editor.cellArea(echo ? "delay_time" : "echo_time").isEmpty(),
				"FX: SYNC toggles, DURATION or RATE and the source's own TIME shown as it says");
			// With SYNC off, the source's TIME dragged in one gesture, in note lengths as the engine plays it
			const auto timeId = echo ? "echo_time" : "delay_time";
			if(synced)
			{
				_editor.showFx(0, 1);
				_editor.tick();
				click(_editor, _editor.cellArea("delay_sync").getCentre());
				_editor.showFx(0, 0);
				_editor.tick();
			}
			auto* time = _processor.parameter(timeId);
			const float timeWas = time->getValue();
			Gestures timeGestures;
			_processor.addListener(&timeGestures);
			const int timeSign = timeWas < 0.5f ? 1 : -1;
			drag(_editor, _editor.cellArea(timeId).getCentre(), {timeSign * 60, 0});
			check(plain("delay_sync") == 0 && (time->getValue() - timeWas) * static_cast<float>(timeSign) > 0.2f
				&& timeGestures.begun == 1 && timeGestures.ended == 1, juce::String("FX: ") + timeId
				+ " dragged in one gesture, reads " + time->getCurrentValueAsText());
			_processor.removeListener(&timeGestures);
			time->setValueNotifyingHost(timeWas);
			if(plain("delay_sync") != sync)
			{
				_editor.showFx(0, 1);
				_editor.tick();
				click(_editor, _editor.cellArea("delay_sync").getCentre());
				_editor.tick();
			}
			_editor.showFx(-1);
		}
		{
			// The bar's TEMPO, HOST off (ticket 01 of .scratch/lockstep-v25)
			auto* tempo = _processor.parameter("tempo");
			auto* host = _processor.parameter("tempo_host");
			const float before = tempo->getValue();
			host->setValueNotifyingHost(0);
			_editor.tick();
			drag(_editor, _editor.barArea(Editor::Bar::Tempo).getCentre(), {0, -60});
			check(tempo->getValue() > before, "the bar's TEMPO dragged: " + tempo->getCurrentValueAsText());
			tempo->setValueNotifyingHost(before);
			host->setValueNotifyingHost(1);
			_editor.showPage(Editor::Page::Track);
			_editor.tick();
		}
	}

	// Ticket 24: every host parameter has a control the mouse reaches, on an editor of its own. Sound shows each
	// Track's, the Track put on the machine that uses the most of Machine 1-24, each section's pages (a cell an LFO, a
	// SYNC or a MODE hides counts: those choose it); FX's in each of the 32 states of its SOURCE and SYNC choices, a
	// cell counting where it shows; Master's, the Menu's, Seq Detail's PATTERN. None for the relays for Push, which aim
	// at the Track shown
	void reachable()
	{
		Processor processor;
		Editor editor(processor);
		// The top bar's, which are no cells: its tempo and HOST (topBar plays their gestures)
		std::set<juce::String> bound{"tempo", "tempo_host"};
		const auto collect = [&](const bool _shownOnly)
		{
			editor.tick();
			for(const auto& c : editor.cells())
				if(c.parameter && (c.visible || !_shownOnly))
					bound.insert(c.parameter->getParameterID());
		};
		const auto& machines = processor.machines();
		size_t widest = 0;
		for(size_t m = 0; m < machines.size(); ++m)
			if(machineParameters(machines[m]) > machineParameters(machines[widest]))
				widest = m;
		editor.showPage(Editor::Page::Track);
		for(int t = 0; t < 16; ++t)
		{
			auto* machine = processor.parameter(juce::String::formatted("t%02d_machine", t + 1));
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(widest)));
			editor.showTrack(t);
			editor.tick();
			for(int section = 0; section < TrackPage::Sections; ++section)
				for(int page = 0; page < editor.trackPage().pages(section); ++page)
				{
					editor.showFocus(section, page);
					collect(false);
				}
			editor.showFocus(0);
		}
		editor.showPage(Editor::Page::Fx);
		// Each effect's detail at each of its pages
		const auto fxViews = [&]
		{
			for(int e = 0; e < 4; ++e)
				for(int page = 0; page < editor.fxPage().pageCount(e); ++page)
				{
					editor.showFx(e, page);
					collect(true);
				}
			editor.showFx(-1);
		};
		const char* toggles[]{"delay_source", "reverb_source", "delay_sync", "chorus_sync", "phaser_sync"};
		for(int s = 0; s < 32; ++s)
		{
			for(int b = 0; b < 5; ++b)
			{
				auto* p = processor.parameter(toggles[b]);
				p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>((s >> b) & 1)));
			}
			fxViews();
		}
		// Dense Verb's seven on it alone
		auto* reverbSource = processor.parameter("reverb_source");
		reverbSource->setValueNotifyingHost(reverbSource->convertTo0to1(2.0f));
		fxViews();
		reverbSource->setValueNotifyingHost(0.0f);
		// X-Over shows on Bucket Brigade alone, Wide Chorus's seven on it alone, the 90s rack's five on it alone
		auto* chorusType = processor.parameter("chorus_type");
		chorusType->setValueNotifyingHost(chorusType->convertTo0to1(3.0f));
		fxViews();
		chorusType->setValueNotifyingHost(chorusType->convertTo0to1(5.0f));
		fxViews();
		chorusType->setValueNotifyingHost(0.0f);
		auto* phaserMode = processor.parameter("phaser_mode");
		phaserMode->setValueNotifyingHost(phaserMode->convertTo0to1(2.0f));
		fxViews();
		phaserMode->setValueNotifyingHost(0.0f);
		editor.showPage(Editor::Page::Master);
		collect(true);
		editor.showPage(Editor::Page::Seq);
		editor.showSeqTab(0);
		collect(true);
		editor.showMenu(true);
		collect(true);
		editor.showMenu(false);

		const auto& relays = processor.ids(Processor::Section::Relays);
		juce::StringArray missing;
		int counted = 0;
		for(auto* parameter : processor.getParameters())
		{
			const auto* p = dynamic_cast<const juce::RangedAudioParameter*>(parameter);
			if(!p || relays.contains(p->getParameterID()))
				continue;
			++counted;
			if(bound.count(p->getParameterID()) == 0)
				missing.add(p->getParameterID());
		}
		check(missing.isEmpty() && counted > 0, "every host parameter has a control: " + juce::String(counted) + " of "
			+ juce::String(processor.getParameters().size()) + " (less " + juce::String(relays.size())
			+ " relays)" + (missing.isEmpty() ? juce::String() : ", none for " + missing.joinIntoString(" ")));
	}

	// Ticket 06 of .scratch/lockstep-v25: the Mix page. The Tracks' rows where the mockup has them; M and S written to
	// the sequencer, the head clearing them; out, pan and a send written to their parameters; each send effect's and
	// the master's values on the page through their tiles' focus, each exactly once; the meters and the gain reduction
	// repainted while the engine plays, a frame with nothing new repainting nothing
	void mixPage(const juce::File& _folder)
	{
		Processor processor;
		Editor editor(processor);
		click(editor, editor.barArea(Editor::Bar::Mix).getCentre());
		editor.tick();
		check(editor.page() == Editor::Page::Mix, "mix opens the Mix page");
		const auto& page = editor.mixPage();
		const auto& seq = processor.sequencer();
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b) { return std::abs(static_cast<float>(_a) - _b * s) <= 2; };
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		// mixRows(): Track 3's number box from 22, its meter from colX(1) - 6, M at colX(11) - 5, S 40 after it
		const float y3 = 136 + 2 * 32;
		check(at(page.numberArea(2), 22, y3, 24, 26) && at(page.meterArea(2), 142, y3, 4 * 116 + 3 * 16 - 56 + 72, 26)
			&& at(page.muteSoloArea(2, 0), 1463, y3, 32, 26) && at(page.muteSoloArea(2, 1), 1503, y3, 32, 26),
			"Mix: Track 3's number, meter, M and S where the mockup has them");
		check(at(editor.cellArea("t03_pan"), 670, y3, 128, 26) && at(editor.cellArea("t03_send_phaser"), 1198, y3, 128,
			26), "Mix: Track 3's pan and phaser send on their columns");

		// M and S
		click(editor, page.muteSoloArea(2, 0).getCentre());
		editor.tick();
		const bool muted = seq.mute(2);
		click(editor, page.muteSoloArea(4, 1).getCentre());
		editor.tick();
		const bool soloed = seq.solo(4) && !seq.solo(2);
		snapshot(editor, _folder.getChildFile("mix-rows.png"));
		click(editor, page.clearArea(0).getCentre());
		editor.tick();
		const bool unmuted = !seq.mute(2);
		click(editor, page.clearArea(1).getCentre());
		editor.tick();
		check(muted && soloed && unmuted && !seq.solo(4), "Mix: M mutes Track 3, S solos Track 5, the head clears "
			"each");

		// Out by the wheel, pan by a drag, a send by the wheel
		auto* out = processor.parameter("t03_output");
		auto* pan = processor.parameter("t03_pan");
		auto* send = processor.parameter("t03_send_reverb");
		const float panWas = pan->getValue(), sendWas = send->getValue();
		juce::MouseWheelDetails up{};
		up.deltaY = 1.0f;
		const auto wheelAt = [&](const juce::Rectangle<int> _r)
		{
			editor.mouseWheelMove(mouse(editor, _r.getCentre(), _r.getCentre()), up);
		};
		wheelAt(editor.cellArea("t03_output"));
		wheelAt(editor.cellArea("t03_send_reverb"));
		drag(editor, editor.cellArea("t03_pan").getCentre(), {0, panWas < 0.5f ? -40 : 40});
		check(juce::roundToInt(out->convertFrom0to1(out->getValue())) == 1 && send->getValue() > sendWas
			&& std::abs(pan->getValue() - panWas) > 0.05f, "Mix: out steps to OUT 1, the reverb send rises, pan "
			"moves");
		out->setValueNotifyingHost(0);
		editor.tick();

		// Each send effect's values and the master's in their tile's focus, each exactly once
		using S = Processor::Section;
		juce::StringArray owned[4];
		for(const auto& id : processor.ids(S::Effects))
			owned[id.startsWith("delay_") || id.startsWith("echo_") ? 0 : id.startsWith("reverb_")
				|| id.startsWith("gate_") ? 1 : id.startsWith("chorus_") ? 2 : 3].add(id);
		for(int e = 0; e < 4; ++e)
		{
			click(editor, page.titleArea(e).getCentre());
			editor.tick();
			check(page.focus() == e, "Mix: " + juce::String(e + 1) + "'s tile opens its focus");
			coverage(editor, owned[e], "Mix, send effect " + juce::String(e + 1));
			if(e == 1)
				snapshot(editor, _folder.getChildFile("mix-focus.png"));
			// Its first source but one chosen by a click
			auto* type = processor.parameter(e == 0 ? "delay_source" : e == 1 ? "reverb_source" : e == 2
				? "chorus_type" : "phaser_mode");
			const float typeWas = type->getValue();
			click(editor, page.sourceArea(1).getCentre());
			check(type->getValue() != typeWas, "Mix: a click on the focus' second source chooses it");
			type->setValueNotifyingHost(typeWas);
			click(editor, page.titleArea(e).getCentre());
			editor.tick();
		}
		click(editor, page.titleArea(4).getCentre());
		editor.tick();
		juce::StringArray master = processor.ids(S::Master);
		master.add("oversampling");
		coverage(editor, master, "Mix, master");
		click(editor, page.titleArea(4).getCentre());
		editor.tick();
		check(page.focus() == -1, "Mix: the focus' name shuts it");

		// Nothing new, nothing repainted
		editor.tick();
		editor.tick();
		check(editor.repainted() == 0, "Mix: a frame with nothing new repaints nothing (" + juce::String(
			editor.repainted()) + ")");

		// Loud Hits through the master: the meters and the gain reduction repainted
		const auto set = [&](const char* _id, const float _plain)
		{
			auto* p = processor.parameter(_id);
			p->setValueNotifyingHost(p->convertTo0to1(_plain));
		};
		set("master_on", 1);
		set("master_threshold", 0);
		set("master_ratio", 127);
		editor.tick();
		processor.setRateAndBufferSizeDetails(44100, 256);
		processor.prepareToPlay(44100, 256);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
		for(int i = 0; i < 40; ++i)
		{
			juce::MidiBuffer midi;
			if(i % 20 == 0)
				for(int t = 0; t < 4; ++t)
					midi.addEvent(juce::MidiMessage::noteOn(1, 36 + t, static_cast<juce::uint8>(127)), 0);
			processor.processBlock(buffer, midi);
		}
		juce::Thread::sleep(20);
		editor.tick();
		const auto meter = page.meterArea(0);
		const auto reduction = juce::Rectangle<int>(juce::roundToInt(1072 * s), juce::roundToInt(796 * s),
			juce::roundToInt(200 * s), juce::roundToInt(12 * s));
		check(editor.repaintedPixels().intersects(meter) && editor.repaintedPixels().intersects(reduction)
			&& processor.masterReduction() < -0.5f, "Mix: Track 1's meter and the gain reduction repainted while "
			"the master reduces (" + juce::String(processor.masterReduction(), 1) + " dB)");
		snapshot(editor, _folder.getChildFile("mix-meters.png"));
	}

	// Ticket 07 of .scratch/lockstep-v25: the Library page. Its libraries, rows and pads where the mockup has them; the
	// Kits' words (SAVE NEW, RENAME, EXPORT, IMPORT, SAVE HERE, the pattern's Kit, DELETE) and a Kit loaded by a pad's
	// second click; the Pattern list's IMPORT and EXPORT; SEARCH, a filter and a sort on the machines; a file dropped
	// on a pad; a frame with nothing new repainting nothing
	void libraryPage(const juce::File& _folder)
	{
		using B = BrowsePage::Button;
		Processor processor;
		Editor editor(processor);
		click(editor, editor.barArea(Editor::Bar::Library).getCentre());
		editor.tick();
		check(editor.page() == Editor::Page::Browse, "library opens the Library page");
		const auto& page = editor.browsePage();
		const float s = static_cast<float>(editor.getWidth()) / 1600;
		const auto at = [&](const juce::Rectangle<int> _r, const float _x, const float _y, const float _w,
			const float _h)
		{
			const auto near = [&](const int _a, const float _b)
			{
				return std::abs(static_cast<float>(_a) - _b * s) <= 2;
			};
			return near(_r.getX(), _x) && near(_r.getY(), _y) && near(_r.getWidth(), _w) && near(_r.getHeight(), _h);
		};
		// Row 3 from colX(1) - 8, 3 above its line, to the grid's end; Track 5's pad on the steps' columns at 760, 68
		// high
		const float padW = (1568.0f - 15 * 8) / 16;
		check(at(page.rowArea(2), 140, 197, 1444, 32) && at(page.padArea(4), 16 + 4 * (padW + 8), 760, padW, 68),
			"Library: row 3 and Track 5's pad where the mockup has them");

		// Kits: SAVE NEW fills the first empty Slot; RENAME in place; EXPORT, then IMPORT into the next empty Slot;
		// SAVE HERE over another Slot's Kit asks again; the pattern's Kit; DELETE asks again
		for(int i = 0; i < Processor::KitSlots; ++i)
			processor.clearKit(i);
		click(editor, page.treeArea(0).getCentre());
		editor.tick();
		check(page.count() == 0, "KITS lists no Kit in an empty Bank");
		click(editor, page.buttonArea(B::SaveNew).getCentre());
		editor.tick();
		check(!processor.kitSlot(0).empty() && page.count() == 1 && page.item() == 0, "SAVE NEW fills slot 01, chosen");
		click(editor, page.buttonArea(B::Rename).getCentre());
		editor.renameField().setText("Dusty", false);
		editor.renameField().onReturnKey();
		editor.tick();
		check(processor.kitSlot(0).name == "Dusty", "RENAME names it " + processor.kitSlot(0).name);
		const auto kitFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
			.getChildFile("edDrumsLibraryKit.edkit");
		kitFile.deleteFile();
		Editor::chooseFileForTests = [kitFile](const juce::String&) { return kitFile; };
		click(editor, page.buttonArea(B::Export).getCentre());
		click(editor, page.buttonArea(B::ImportKit).getCentre());
		editor.tick();
		check(kitFile.existsAsFile() && processor.kitSlot(1).name == "Dusty" && page.item() == 1,
			"EXPORT writes it, IMPORT reads it into slot 02");
		click(editor, page.buttonArea(B::SaveHere).getCentre());
		editor.tick();
		const bool asks = processor.currentKit() != 1;
		click(editor, page.buttonArea(B::SaveHere).getCentre());
		editor.tick();
		check(asks && processor.currentKit() == 1, "SAVE HERE over slot 02 asks again, then saves");
		click(editor, page.buttonArea(B::PatternKit).getCentre());
		editor.tick();
		const bool bound = processor.patternKit(processor.currentPattern()) == 1;
		click(editor, page.buttonArea(B::PatternKit).getCentre());
		editor.tick();
		check(bound && processor.patternKit(processor.currentPattern()) == -1,
			"the pattern loads slot 02 at its start, a second click keeps the Kit");
		// A Kit loaded by a pad: the first click frames all 16, the second loads
		auto* freq = processor.parameter("t02_flt_freq");
		const float saved = freq->getValue();
		click(editor, page.rowArea(0).getCentre());
		freq->setValueNotifyingHost(saved < 0.5f ? 0.9f : 0.1f);
		editor.tick();
		click(editor, page.padArea(4).getCentre());
		editor.tick();
		const bool framed = freq->getValue() != saved;
		snapshot(editor, _folder.getChildFile("library-kit-confirm.png"));
		click(editor, page.padArea(4).getCentre());
		editor.tick();
		check(framed && freq->getValue() == saved && processor.currentKit() == 0,
			"a pad frames the 16 Tracks, a second click loads slot 01");
		click(editor, page.rowArea(1).getCentre());
		click(editor, page.buttonArea(B::Delete).getCentre());
		editor.tick();
		const bool kept = !processor.kitSlot(1).empty();
		click(editor, page.buttonArea(B::Delete).getCentre());
		editor.tick();
		check(kept && processor.kitSlot(1).empty() && page.count() == 1, "DELETE asks again, then empties slot 02");

		// The Pattern list's EXPORT and IMPORT
		const auto patternFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
			.getChildFile("edDrumsLibraryPattern.edpattern");
		patternFile.deleteFile();
		Editor::chooseFileForTests = [patternFile](const juce::String&) { return patternFile; };
		check(processor.exportPattern(0, patternFile) && processor.importPattern(3, patternFile),
			"a pattern exported, imported in A04");
		Editor::chooseFileForTests = nullptr;
		kitFile.deleteFile();
		patternFile.deleteFile();

		// SEARCH, a type filter and a sort on the machines
		click(editor, page.treeArea(3).getCentre());
		editor.tick();
		const int all = page.count();
		editor.searchField().setText("kick", false);
		editor.searchField().onTextChange();
		const int kicks = page.count();
		click(editor, page.machineSourceArea(2).getCentre());
		const int sampled = page.count();
		click(editor, page.machineSourceArea(0).getCentre());
		editor.searchField().setText({}, false);
		editor.searchField().onTextChange();
		click(editor, page.segmentArea(1 + static_cast<int>(names::Type::Snare)).getCentre());
		const int snares = page.count();
		click(editor, page.sortArea(0).getCentre());
		click(editor, page.sortArea(0).getCentre());
		const auto order = page.order();
		const auto* choice = dynamic_cast<const juce::AudioParameterChoice*>(processor.parameter("t01_machine"));
		const bool down = order.size() >= 2 && choice
			&& choice->choices[order.front()].compareNatural(choice->choices[order.back()]) >= 0;
		check(kicks > 0 && kicks < all && sampled > 0 && sampled < kicks && snares > 0 && snares < all && down,
			"SEARCH \"kick\" leaves " + juce::String(kicks) + " of " + juce::String(all) + ", samples "
			+ juce::String(sampled) + "; SNARE " + juce::String(snares) + ", NAME sorted the other way");
		click(editor, page.segmentArea(0).getCentre());
		click(editor, page.sortArea(0).getCentre());
		snapshot(editor, _folder.getChildFile("library-machines.png"));

		// A file dropped on Track 9's pad: its sample there, Track 9 selected
		const auto wav = juce::File::getSpecialLocation(juce::File::tempDirectory)
			.getChildFile("edDrumsLibraryDrop.wav");
		juce::WavAudioFormat format;
		writeSound(format, wav, 44100, 4410);
		const auto pad = page.padArea(8).getCentre();
		editor.filesDropped({wav.getFullPathName()}, pad.x, pad.y);
		editor.tick();
		check(processor.sampleName(8) == wav.getFileName(), "a file dropped on Track 9's pad loads "
			+ processor.sampleName(8));
		wav.deleteFile();

		// Nothing new, nothing repainted
		editor.tick();
		editor.tick();
		check(editor.repainted() == 0, "Library: a frame with nothing new repaints nothing ("
			+ juce::String(editor.repainted()) + ")");
	}

	// Ticket 24: Master's GR, on an editor of its own: loud Hits through the master on, its reduction below 0 dB and
	// its bar repainted while it reduces (the redesign has no trace: the ticks come 5 blocks after the last Hit)
	void masterReduction()
	{
		Processor processor;
		Editor editor(processor);
		editor.showPage(Editor::Page::Master);
		const auto set = [&](const char* _id, const float _plain)
		{
			auto* p = processor.parameter(_id);
			p->setValueNotifyingHost(p->convertTo0to1(_plain));
		};
		set("master_on", 1);
		set("master_threshold", 0);
		set("master_ratio", 127);
		editor.tick();
		processor.setRateAndBufferSizeDetails(44100, 256);
		processor.prepareToPlay(44100, 256);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
		float least = 0;
		for(int i = 0; i < 186; ++i)
		{
			juce::MidiBuffer midi;
			if(i % 20 == 0)
				for(int t = 0; t < 4; ++t)
					midi.addEvent(juce::MidiMessage::noteOn(1, 36 + t, static_cast<juce::uint8>(127)), 0);
			processor.processBlock(buffer, midi);
			least = std::min(least, processor.masterReduction());
		}
		// The GR bar's own area, the right pane's last 38 mm beside the curve
		const float now = processor.masterReduction();
		editor.tick();
		check(least < -0.5f && now < -0.5f && editor.repaintedAt({ui::sx(980) + 3, ui::sy(96) + 10}),
			"Master: GR reads "
			+ juce::String(least, 1) + " dB at its deepest, "
				+ juce::String(now, 1) + " at the tick, the bar repainted");
	}

	// Ticket 01 of .scratch/lockstep-v25: the window without plates, the v25 mockup's top bar. Black where the plates
	// had the deck; the bar's words where the mockup has them; the four pages open the old pages, the column the others
	// under mix and library, the menu its panel; HOST on plays and shows the host's tempo, fixed; off, the sequencer's
	// own, dragged a beat a minute every 8 of the mockup's pixels or by the wheel; Main's level dragged in one gesture,
	// a double-click back to its default; Up and Down choose the Track above and below; a frame with nothing new
	// repaints nothing
	void topBar()
	{
		struct HostAt90 : juce::AudioPlayHead
		{
			juce::Optional<PositionInfo> getPosition() const override
			{
				PositionInfo p;
				p.setBpm(90);
				return p;
			}
		} playHead;
		Processor processor;
		Editor editor(processor);
		editor.tick();
		// A point of the mockup (1600 x 840) in the window's pixels: 0.4 mm a pixel, 3 pixels a mm
		const auto at = [](const float _x, const float _y)
		{
			return juce::Point<int>(juce::roundToInt(ui::v25(_x) * 3), juce::roundToInt(ui::v25(_y) * 3));
		};
		{
			const auto shot = memorySnapshot(editor, editor.getLocalBounds());
			const auto black = [&](const float _x, const float _y)
			{
				return shot.getPixelAt(juce::roundToInt(_x * 3), juce::roundToInt(_y * 3)).getARGB() == 0xff000000;
			};
			check(black(620, 150) && black(600, 330) && black(560, 60), "no plate: black where the deck was");
		}
		{
			using B = Editor::Bar;
			const auto area = [&](const B _b) { return editor.barArea(_b); };
			bool inOrder = true;
			for(int w = 0; w < 4; ++w)
				inOrder = inOrder && area(static_cast<B>(w)).getRight() < area(static_cast<B>(w + 1)).getX();
			check(area(B::Track).contains(at(190, 25)) && inOrder && area(B::Menu).getRight() < at(1072, 0).x
				&& area(B::Tempo).contains(at(1250, 25)) && area(B::Host).contains(at(1286, 25))
				&& area(B::Main).contains(at(1504, 25)),
				"the bar's words where the v25 mockup has them: track from 186, the pages in order before the pattern,"
				" the tempo at 1248, host at 1284, Main's level at 1502");
		}
		{
			const auto press = [&](const Editor::Bar _b)
			{
				click(editor, editor.barArea(_b).getCentre());
				editor.tick();
			};
			press(Editor::Bar::Mix);
			const bool mixes = editor.page() == Editor::Page::Mix;
			click(editor, editor.sidePageArea(1).getCentre());
			editor.tick();
			const bool master = mixes && editor.page() == Editor::Page::Master;
			click(editor, editor.sidePageArea(2).getCentre());
			editor.tick();
			const bool fx = editor.page() == Editor::Page::Fx;
			press(Editor::Bar::Mix);
			const bool staysFx = editor.page() == Editor::Page::Fx;
			press(Editor::Bar::Library);
			const bool browse = editor.page() == Editor::Page::Browse;
			click(editor, editor.sidePageArea(1).getCentre());
			editor.tick();
			const bool kits = editor.page() == Editor::Page::Kits;
			press(Editor::Bar::Pattern);
			const bool rows = editor.page() == Editor::Page::Pattern;
			click(editor, editor.sidePageArea(1).getCentre());
			editor.tick();
			const bool seq = rows && editor.page() == Editor::Page::Seq;
			press(Editor::Bar::Track);
			const bool sound = editor.page() == Editor::Page::Track;
			press(Editor::Bar::Menu);
			const bool menu = !editor.cellArea("oversampling").isEmpty();
			press(Editor::Bar::Menu);
			check(master && fx && staysFx && browse && kits && seq && sound && menu && editor.cellArea("oversampling")
				.isEmpty(), "mix opens Mix, Master and FX beside it; library Browse, Kits beside it; pattern Pattern, Seq beside "
				"it; track Track;"
				" the menu its panel, again shut (" + juce::String(int(master)) + juce::String(int(fx))
				+ juce::String(int(staysFx)) + juce::String(int(browse)) + juce::String(int(kits))
				+ juce::String(int(seq)) + juce::String(int(sound)) + juce::String(int(menu)) + ")");
		}
		{
			auto* tempo = processor.parameter("tempo");
			auto* host = processor.parameter("tempo_host");
			processor.setPlayHead(&playHead);
			processor.setRateAndBufferSizeDetails(44100, 256);
			processor.prepareToPlay(44100, 256);
			juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
			juce::MidiBuffer midi;
			const auto shown = [&]
			{
				juce::StringArray texts;
				ui::Painter::drawnTexts = &texts;
				memorySnapshot(editor, editor.getLocalBounds());
				ui::Painter::drawnTexts = nullptr;
				return texts;
			};
			const auto bpm = [&] { return juce::roundToInt(tempo->convertFrom0to1(tempo->getValue())); };
			processor.processBlock(buffer, midi);
			editor.tick();
			const int before = bpm();
			drag(editor, editor.barArea(Editor::Bar::Tempo).getCentre(), {0, -96});
			const bool hostWins = juce::roundToInt(processor.playedTempo()) == 90 && shown().contains("90")
				&& bpm() == before;
			click(editor, editor.barArea(Editor::Bar::Host).getCentre());
			editor.tick();
			processor.processBlock(buffer, midi);
			const bool own = host->getValue() < 0.5f && juce::roundToInt(processor.playedTempo()) == before;
			Gestures gestures;
			processor.addListener(&gestures);
			drag(editor, editor.barArea(Editor::Bar::Tempo).getCentre(), {0, -96});
			processor.removeListener(&gestures);
			const int dragged = bpm();
			juce::MouseWheelDetails wheel{};
			wheel.deltaY = 0.1f;
			const auto centre = editor.barArea(Editor::Bar::Tempo).getCentre();
			editor.mouseWheelMove(mouse(editor, centre, centre), wheel);
			processor.processBlock(buffer, midi);
			editor.tick();
			check(hostWins && own && dragged == before + 10 && gestures.begun == 1 && gestures.ended == 1
				&& bpm() == before + 11 && juce::roundToInt(processor.playedTempo()) == before + 11
				&& shown().contains(juce::String(before + 11)),
				"HOST on: the host's 90 played and shown, the tempo fixed; off: " + juce::String(before)
					+ " played, dragged 32 mm up to " + juce::String(dragged) + " in one gesture, a wheel's notch to "
					+ juce::String(bpm()));
			host->setValueNotifyingHost(1);
			processor.setPlayHead(nullptr);
		}
		// HOST off while the host plays at 120: the steps go at the sequencer's own 60, from where the host started
		{
			struct Playing : juce::AudioPlayHead
			{
				double quarters = 0;
				juce::Optional<PositionInfo> getPosition() const override
				{
					PositionInfo p;
					p.setBpm(120);
					p.setIsPlaying(true);
					p.setPpqPosition(quarters);
					return p;
				}
			} playing;
			auto* tempo = processor.parameter("tempo");
			auto* host = processor.parameter("tempo_host");
			host->setValueNotifyingHost(0);
			tempo->setValueNotifyingHost(tempo->convertTo0to1(60));
			processor.setPlayHead(&playing);
			juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
			juce::MidiBuffer midi;
			// Two of the host's quarters, one of the sequencer's: its fourth sixteenth
			for(int b = 0; b < 2 * 44100 / 2 / 256; ++b)
			{
				processor.processBlock(buffer, midi);
				playing.quarters += 256 * 120.0 / (60.0 * 44100);
			}
			const int step = processor.playingRowStep(0);
			check(step == 3 || step == 4, "HOST off at 60 while the host plays at 120: step " + juce::String(step)
				+ " after a second, the sequencer's own (3 or 4), not the host's (7 or 8)");
			host->setValueNotifyingHost(1);
			tempo->setValueNotifyingHost(tempo->getDefaultValue());
			processor.setPlayHead(nullptr);
		}
		{
			auto* volume = processor.parameter("master_volume");
			volume->setValueNotifyingHost(0.5f);
			editor.tick();
			Gestures gestures;
			processor.addListener(&gestures);
			const auto main = editor.barArea(Editor::Bar::Main).getCentre();
			drag(editor, main, {0, -30});
			const float raised = volume->getValue();
			processor.removeListener(&gestures);
			doubleClick(editor, main);
			check(raised > 0.55f && gestures.begun == 1 && gestures.ended == 1
				&& std::abs(volume->getValue() - volume->getDefaultValue()) < 0.001f,
				"Main's level dragged up 10 mm raises master_volume from 0.5 to " + juce::String(raised, 3)
					+ " in one gesture, a double-click resets it");
		}
		{
			editor.showTrack(0);
			editor.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
			const int above = editor.track();
			editor.keyPressed(juce::KeyPress(juce::KeyPress::downKey));
			editor.keyPressed(juce::KeyPress(juce::KeyPress::downKey));
			check(above == 15 && editor.track() == 1 && processor.shownTrack() == 1,
				"Up from Track 1 shows Track 16, Down twice Track 2: " + juce::String(above + 1) + ", "
					+ juce::String(editor.track() + 1));
		}
		editor.tick();
		editor.tick();
		check(editor.repainted() == 0, "the bar: a frame with nothing new repaints nothing ("
			+ juce::String(editor.repainted()) + ")");
	}
	// Ticket 40, the frames at the display's rate. A paint clipped to some areas of the window, as a frame's repaints
	// give it, draws in them the pixels the whole window draws there: what it skips outside them (a cell, a text, a
	// path) is never one it draws in them. Each page while four Tracks play, cut in tiles of odd sizes that cross what
	// it draws, each painted alone; a pixel may differ by 4 at most, as the plates' resampling gives at a clip's edge. A
	// Track's PLAY light falls by the time between frames, not by their count
	void paintsByFrame()
	{
		Processor processor;
		Editor editor(processor);
		processor.setRateAndBufferSizeDetails(44100, 256);
		processor.prepareToPlay(44100, 256);
		processor.editSequencer([](Sequencer& _s)
		{
			auto& p = _s.editPattern(_s.currentPattern());
			for(int t = 0; t < 4; ++t)
				for(int s = t; s < 16; s += 4)
					p.setTrig(t, s, true);
		});
		Transport transport;
		processor.setPlayHead(&transport);
		juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
		juce::MidiBuffer midi;
		double at = 0;
		const auto paint = [&editor](juce::Image& _image, const juce::Rectangle<int> _clip)
		{
			juce::Graphics g(_image);
			g.reduceClipRegion(_clip);
			editor.paintEntireComponent(g, true);
		};
		const auto near = [](const juce::Colour _a, const juce::Colour _b)
		{
			return std::abs(_a.getRed() - _b.getRed()) <= 4 && std::abs(_a.getGreen() - _b.getGreen()) <= 4
				&& std::abs(_a.getBlue() - _b.getBlue()) <= 4;
		};
		using P = Editor::Page;
		// Seq twice: its tracks (the tab it opens on) and a Track's steps
		struct View { P page; int seqTab; const char* name; };
		for(const auto& [page, seqTab, name] : {View{P::Track, 1, "Track"}, View{P::Seq, 1, "Seq tracks"},
			View{P::Seq, 0, "Seq steps"}, View{P::Master, 1, "Master"}, View{P::Fx, 1, "FX"}, View{P::Kits, 1, "Kits"},
			View{P::Browse, 1, "Browse"}})
		{
			editor.showPage(page);
			editor.showSeqTab(seqTab);
			const int w = editor.getWidth(), h = editor.getHeight();
			// The window as the frames keep it: drawn whole once, then only what each frame repainted
			editor.tick(1.0 / 60);
			auto kept = memoryImage(w, h);
			paint(kept, juce::Rectangle<int>(w, h));
			for(int f = 0; f < 20; ++f)
			{
				for(int b = 0; b < 3; ++b, at += 256)
				{
					transport.quarters = at / 22050;
					processor.processBlock(buffer, midi);
				}
				// Browse opens on the machines, whose sounds a thread renders one at a time: a few arrive between
				// frames
				if(page == P::Browse)
					juce::Thread::sleep(100);
				editor.tick(1.0 / 60);
				juce::Graphics g(kept);
				if(g.reduceClipRegion(editor.repaintedPixels()))
					editor.paintEntireComponent(g, true);
			}
			auto whole = memoryImage(w, h);
			paint(whole, juce::Rectangle<int>(w, h));
			int stale = 0;
			juce::Rectangle<int> where;
			for(int py = 0; py < h; ++py)
				for(int px = 0; px < w; ++px)
					if(!near(kept.getPixelAt(px, py), whole.getPixelAt(px, py)))
					{
						++stale;
						where = where.isEmpty() ? juce::Rectangle<int>(px, py, 1, 1)
							: where.getUnion({px, py, 1, 1});
					}
			check(stale == 0, juce::String(name) + " playing: 20 frames, each painting only "
				"what it repainted, leave the window as drawn whole (" + juce::String(stale) + " pixels differ"
				+ (stale > 0 ? ", within " + where.toString() : juce::String()) + ")");
			int tiles = 0, differs = 0;
			auto cut = memoryImage(w, h);
			for(int y = 0; y < h; y += 61)
				for(int x = 0; x < w; x += 97)
				{
					const auto tile = juce::Rectangle<int>(x, y, 97, 61).getIntersection({w, h});
					cut.clear(tile, juce::Colours::magenta);
					paint(cut, tile);
					++tiles;
					for(int py = tile.getY(); py < tile.getBottom(); ++py)
						for(int px = tile.getX(); px < tile.getRight(); ++px)
							differs += near(cut.getPixelAt(px, py), whole.getPixelAt(px, py)) ? 0 : 1;
				}
			check(differs == 0, juce::String(name) + " playing: " + juce::String(tiles)
				+ " tiles, each painted alone, drawn as the whole window draws them (" + juce::String(differs)
				+ " pixels differ)");
		}
		processor.setPlayHead(nullptr);

		// Track 1 sounds, then stops: its light holds 0.1 s (0.8 to the third, over a half), then goes out 0.05 s later
		editor.showPage(P::Seq);
		midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(127)), 0);
		processor.processBlock(buffer, midi);
		midi.clear();
		for(int i = 0; i < 8; ++i)
			processor.processBlock(buffer, midi);
		editor.tick();
		for(int i = 0; i < 4000 && (processor.liveTracks() & 1); ++i)
			processor.processBlock(buffer, midi);
		const juce::Point<float> play(ui::TrackX + ui::TrackPitch / 2, ui::TrackTop + 4);
		editor.tick(0.1);
		const bool held = !editor.repaintedAt(play);
		editor.tick(0.05);
		check(!(processor.liveTracks() & 1) && held && editor.repaintedAt(play),
			"Track 1's PLAY light, its voice stopped, still lit 0.1 s after and out 0.05 s later");
	}

	// Ticket 40: the window sized freely in the unit's proportions, the size kept in the set's state and taken by the
	// next editor opened
	void resizing()
	{
		juce::MemoryBlock state;
		{
			Processor processor;
			Editor editor(processor);
			check(editor.getWidth() == Editor::Width && editor.getHeight() == Editor::Height && editor.isResizable(),
				"a new set's editor opens at 1920 x 1008, resizable");
			editor.setBoundsConstrained({0, 0, 1500, 500});
			const float ratio = static_cast<float>(editor.getWidth()) / static_cast<float>(editor.getHeight());
			check(std::abs(ratio - ui::UnitWidth / ui::UnitHeight) < 0.01f
					&& processor.editorWidth() == editor.getWidth(),
				"dragged to 1500 x 500, the editor keeps the unit's proportions (" + juce::String(editor.getWidth())
					+ " x " + juce::String(editor.getHeight()) + ") and the Processor its width");
			editor.setBoundsConstrained({0, 0, 100, 50});
			check(editor.getWidth() == Editor::SmallWidth * 3 / 4, "the editor is no narrower than 960 ("
				+ juce::String(editor.getWidth()) + ")");
			// A host that sizes the window out of the unit's proportions (Live, its frame dragged): the plate and what
			// is drawn over it keep one scale, the unit whole in the window, black beside it. The window's resizing
			// corner, drawn in its bottom right corner, is left out of both
			editor.setSize(1829, 960);
			const auto fitted = memorySnapshot(editor, editor.getLocalBounds());
			editor.setSize(1920, 960);
			const auto wide = memorySnapshot(editor, editor.getLocalBounds());
			int differ = 0, lit = 0;
			for(int y = 0; y < 960; ++y)
			{
				for(int x = 0; x < 1920; ++x)
				{
					const auto c = wide.getPixelAt(x, y);
					if(y >= 930 && (x >= 1890 || (x >= 1799 && x < 1829)))
						continue;
					if(x < 1829)
						differ += c != fitted.getPixelAt(x, y);
					else
						lit += c != juce::Colours::black;
				}
			}
			check(differ == 0 && lit == 0, "sized 1920 x 960 by its host, the editor draws as at 1829 x 960 and black "
				"beside it (" + juce::String(differ) + " pixels differ, " + juce::String(lit) + " not black beside)");
			editor.setBoundsConstrained({0, 0, 1600, 840});
			processor.getStateInformation(state);
		}
		Processor processor;
		processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
		Editor editor(processor);
		check(editor.getWidth() == 1600 && editor.getHeight() == 840,
			"the set's state keeps the editor's size: the next editor opens at 1600 x 840 ("
				+ juce::String(editor.getWidth()) + " x " + juce::String(editor.getHeight()) + ")");
	}

	void run(const juce::File& _folder)
	{
		_folder.createDirectory();
		Processor processor;
		Editor editor(processor);
		std::printf("face: %s\n", ui::Painter::faceName().toRawUTF8());
		check(editor.getWidth() == Editor::Width && editor.getHeight() == Editor::Height, "the editor at 1920 x 1008");
		lanesAsPlayed(_folder);
		liveGestures();
		chosenStepPlays();
		pageCopy();
		patternLengthAuto();
		trackTiles(_folder);
		trackSteps(_folder);
		patternRows(_folder);
		patternList(_folder);
		mixPage(_folder);
		libraryPage(_folder);

		using S = Processor::Section;
		trackCoverage(editor, processor, 0, "Track page, Track 1");
		editor.showTrack(9);
		trackCoverage(editor, processor, 9, "Track page, Track 10");
		editor.showTrack(0);
		machinePages(editor, processor);
		trackCoverage(editor, processor, 0, "Track page, Track 1 on OD DRUM");
		editor.showPage(Editor::Page::Fx);
		{
			// Each effect's detail: its own parameters, hidden ones too, each exactly once; every effect parameter
			// is one effect's
			juce::StringArray owned[4];
			juce::StringArray orphans;
			for(const auto& id : processor.ids(S::Effects))
			{
				const int e = id.startsWith("delay_") || id.startsWith("echo_") ? 0
					: id.startsWith("reverb_") || id.startsWith("gate_") ? 1 : id.startsWith("chorus_") ? 2
					: id.startsWith("phaser_") ? 3 : -1;
				if(e < 0)
					orphans.add(id);
				else
					owned[e].add(id);
			}
			check(orphans.isEmpty(), "FX: every effect parameter is an effect's" + (orphans.isEmpty() ? juce::String()
				: ": " + orphans.joinIntoString(" ")));
			for(int e = 0; e < 4; ++e)
			{
				editor.showFx(e);
				editor.tick();
				coverage(editor, owned[e], "FX, effect " + juce::String(e + 1));
			}
			editor.showFx(-1);
		}
		editor.showPage(Editor::Page::Master);
		coverage(editor, processor.ids(S::Master), "Master");
		editor.showPage(Editor::Page::Track);

		// A drag to the right on FREQ: its value rises, inside one gesture
		{
			Gestures gestures;
			processor.addListener(&gestures);
			auto* p = processor.parameter("t01_flt_freq");
			openSection(editor, 2);
			const auto area = editor.cellArea("t01_flt_freq");
			check(editor.trackPage().section() == 2 && !area.isEmpty(),
				"the chain's FILTER opens its detail, FREQ there");
			// Right from below half, left from above
			const float before = p->getValue();
			const int sign = before < 0.5f ? 1 : -1;
			drag(editor, area.getCentre(), {sign * 60, 0});
			const float after = p->getValue();
			check((after - before) * static_cast<float>(sign) > 0.2f, "a drag of 60 px moves FREQ from " + juce::String(before, 3) + " to "
				+ juce::String(after, 3));
			check(gestures.begun == 1 && gestures.ended == 1 && gestures.changes > 0, "in one gesture: "
				+ juce::String(gestures.begun) + " begun, " + juce::String(gestures.ended) + " ended, "
				+ juce::String(gestures.changes) + " changes");

			// A list of two: a click toggles it, one more gesture
			auto* place = processor.parameter("t01_drv1_post");
			openSection(editor, 5);
			const float was = place->getValue();
			click(editor, editor.cellArea("t01_drv1_post").getCentre());
			check(place->getValue() != was && gestures.begun == 2 && gestures.ended == 2,
				"a click on PLACE toggles it in one gesture");
			processor.removeListener(&gestures);
		}

		// Sound after the v9 mockup of ticket 33: both LFOs shown, a click on a shape sets WAVE; a drive's TYPE stays live
		// while the drive is off, its list opening on a click
		{
			openSection(editor, 6);
			const bool first = !editor.cellArea("t01_lfo1_depth").isEmpty()
				&& editor.cellArea("t01_lfo2_depth").isEmpty();
			openSection(editor, 7);
			check(first && !editor.cellArea("t01_lfo2_depth").isEmpty() && editor.cellArea("t01_lfo1_depth").isEmpty(),
				"each LFO's detail shows its own cells");
			// LFO 2 aimed at LEVEL, its cells live: its WAVE's word lists the shapes, SAW chosen
			auto* shape = processor.parameter("t01_lfo2_shape");
			auto* aim2 = processor.parameter("t01_lfo2_target");
			const float shapeWas = shape->getValue(), aim2Was = aim2->getValue();
			aim2->setValueNotifyingHost(aim2->convertTo0to1(static_cast<float>(elektron::drums::LfoTarget::Level)));
			editor.tick();
			click(editor, editor.cellArea("t01_lfo2_shape").getCentre());
			click(editor, editor.selectorItemArea(3).getCentre());
			check(juce::roundToInt(shape->convertFrom0to1(shape->getValue())) == 3, "LFO 2's WAVE, SAW chosen from its "
				"list");
			shape->setValueNotifyingHost(shapeWas);
			aim2->setValueNotifyingHost(aim2Was);
			editor.tick();

			// ASSIGN: armed, a cell no LFO reaches leaves it armed and the target as it was, LEVEL sets TARGET and
			// disarms; a second click on ASSIGN disarms, as does a click anywhere else
			auto* target = processor.parameter("t01_lfo1_target");
			const float aimed = target->getValue();
			const auto targetIs = [&] { return juce::roundToInt(target->convertFrom0to1(target->getValue())); };
			const auto open = [&](const int _section)
			{
				openSection(editor, _section);
			};
			open(6);
			click(editor, editor.trackPage().assignArea(0).getCentre());
			check(editor.assigning() == 0, "ASSIGN arms LFO 1");
			click(editor, editor.cellArea("t01_lfo1_depth").getCentre());
			check(editor.assigning() == 0 && target->getValue() == aimed, "a click on DEPTH, no target, leaves ASSIGN "
				"armed and TARGET as it was");
			open(3);
			check(editor.assigning() == 0 && editor.trackPage().section() == 3, "the chain's AMP keeps ASSIGN armed");
			click(editor, editor.cellArea("t01_level").getCentre());
			check(editor.assigning() == -1 && targetIs() == static_cast<int>(elektron::drums::LfoTarget::Level),
				"a click on LEVEL aims LFO 1 at Level and disarms ASSIGN, TARGET " + juce::String(targetIs()));
			open(6);
			click(editor, editor.trackPage().assignArea(0).getCentre());
			click(editor, editor.trackPage().assignArea(0).getCentre());
			check(editor.assigning() == -1, "a second click on ASSIGN disarms it");
			click(editor, editor.trackPage().assignArea(0).getCentre());
			open(7);
			click(editor, editor.trackPage().assignArea(1).getCentre());
			check(editor.assigning() == 1 && targetIs() == static_cast<int>(elektron::drums::LfoTarget::Level),
				"LFO 2's ASSIGN arms LFO 2 in LFO 1's place, LFO 1's TARGET unchanged");
			click(editor, editor.trackPage().assignArea(1).getCentre());
			check(editor.assigning() == -1, "a second click on LFO 2's ASSIGN disarms it");
			// The band's A and B follow its type: 3 BAND's gains, not its frequencies
			auto* band = processor.parameter("t01_band_type");
			const float bandWas = band->getValue();
			band->setValueNotifyingHost(band->convertTo0to1(3));
			open(6);
			click(editor, editor.trackPage().assignArea(0).getCentre());
			open(4);
			click(editor, editor.cellArea("t01_band_4").getCentre());
			check(targetIs() == static_cast<int>(elektron::drums::LfoTarget::BandB), "on 3 BAND, the middle band's gain "
				"is EQ B, TARGET " + juce::String(targetIs()));
			band->setValueNotifyingHost(bandWas);
			target->setValueNotifyingHost(aimed);
			editor.tick();

			// Ticket 40: the filter's TYPE on its first page; a type chosen, OFF and another type still chosen from it,
			// the EQ's alike
			{
				const auto plainOf = [](const juce::RangedAudioParameter* _p)
				{
					return juce::roundToInt(_p->convertFrom0to1(_p->getValue()));
				};
				const auto choose = [&](const char* _id, const int _entry)
				{
					click(editor, editor.cellArea(_id).getCentre());
					click(editor, editor.selectorItemArea(_entry).getCentre());
					editor.tick();
				};
				auto* filter = processor.parameter("t01_flt_type");
				const float filterWas = filter->getValue();
				filter->setValueNotifyingHost(filter->convertTo0to1(1));
				open(2);
				editor.tick();
				const bool first = !editor.cellArea("t01_flt_type").isEmpty();
				// The list open as the redesign draws it: words on the screen's black, the current one underlined
				click(editor, editor.cellArea("t01_flt_type").getCentre());
				snapshot(editor, _folder.getChildFile("sound-selector.png"));
				click(editor, editor.selectorItemArea(0).getCentre());
				editor.tick();
				// The Track's colours from the head line, chosen again as they were
				click(editor, editor.trackPage().colourArea().getCentre());
				snapshot(editor, _folder.getChildFile("sound-colour-selector.png"));
				click(editor, editor.selectorItemArea(processor.trackColour(0)).getCentre());
				editor.tick();
				const int off = plainOf(filter);
				choose("t01_flt_type", 3);
				check(first && off == 0 && plainOf(filter) == 3, "FILTER's TYPE on its first page (" + juce::String(
					first ? "yes" : "no") + "): MULTIMODE, then OFF (" + juce::String(off) + "), then STATE VAR ("
					+ juce::String(plainOf(filter)) + ")");
				band->setValueNotifyingHost(band->convertTo0to1(1));
				open(4);
				editor.tick();
				choose("t01_band_type", 0);
				const int bandOff = plainOf(band);
				choose("t01_band_type", 3);
				check(bandOff == 0 && plainOf(band) == 3, "EQ's TYPE: CUTS, then OFF (" + juce::String(bandOff)
					+ "), then 3 BAND (" + juce::String(plainOf(band)) + ")");
				// The same from the rows, a row's values set where they are shown: a list from its own menu, a value
				// dragged, the section left closed
				editor.showTiles();
				editor.tick();
				click(editor, editor.cellArea("t01_flt_type").getCentre());
				snapshot(editor, _folder.getChildFile("sound-rows-selector.png"));
				click(editor, editor.selectorItemArea(0).getCentre());
				editor.tick();
				const int rowFilter = plainOf(filter);
				choose("t01_band_type", 1);
				auto* reso = processor.parameter("t01_flt_res");
				const float resoWas = reso->getValue();
				drag(editor, editor.cellArea("t01_flt_res").getCentre(), {40, 0});
				editor.tick();
				const bool rows = !editor.cellArea("t01_flt_freq").isEmpty()
					&& !editor.cellArea("t01_amp_on").isEmpty();
				check(rowFilter == 0 && plainOf(band) == 1 && reso->getValue() > resoWas && rows, "the rows: FILTER's "
					"TYPE OFF (" + juce::String(rowFilter) + "), EQ's CUTS (" + juce::String(plainOf(band)) + "), RESO "
					"dragged up, the rows still shown");
				reso->setValueNotifyingHost(resoWas);
				editor.showFocus(4, 0);
				filter->setValueNotifyingHost(filterWas);
				band->setValueNotifyingHost(bandWas);
				editor.tick();
			}

			// Ticket 34: LFO 1's TARGET lists LFO 2 DEPTH last, which hides ON TRACK; LFO 2's list stops before it
			{
				constexpr int depth = static_cast<int>(elektron::drums::LfoTarget::Lfo2Depth);
				open(6);
				check(!editor.cellArea("t01_lfo1_track").isEmpty(), "LFO 1 on its own target shows ON TRACK");
				click(editor, editor.cellArea("t01_lfo1_target").getCentre());
				click(editor, editor.selectorItemArea(depth).getCentre());
				editor.tick();
				check(targetIs() == depth && editor.cellArea("t01_lfo1_track").isEmpty(),
					"LFO 1's last entry: LFO 2 DEPTH, ON TRACK hidden, TARGET " + juce::String(targetIs()));
				target->setValueNotifyingHost(aimed);
				editor.tick();
				// LFO 2's list, read in its cell: it stops before LFO 2 SPEED
				open(7);
				int secondCount = -1;
				for(const auto& c : editor.cells())
					if(c.parameter && c.parameter->getParameterID() == "t01_lfo2_target")
						secondCount = c.count();
				check(secondCount == static_cast<int>(elektron::drums::LfoTarget::Lfo2Speed),
					"LFO 2's list holds no LFO 2 DEPTH: " + juce::String(secondCount) + " entries");
				check(!editor.cellArea("t01_lfo2_track").isEmpty(), "LFO 2 shows ON TRACK");
			}
			auto* type = processor.parameter("t01_drv2_type");
			const float was = type->getValue();
			type->setValueNotifyingHost(0.0f);
			open(5);
			click(editor, editor.cellArea("t01_drv2_type").getCentre());
			click(editor, editor.selectorItemArea(1).getCentre());
			check(juce::roundToInt(type->convertFrom0to1(type->getValue())) == 1, "Drive 2 off: a click on its TYPE and one on "
				"the list's second entry turn it on");
			type->setValueNotifyingHost(was);
			editor.tick();
		}

		// A click on step key 3 toggles Track 1's step 3, a second takes it off (the keys under the old pages)
		{
			editor.showPage(Editor::Page::Seq);
			const auto trig = [&] { return processor.sequencer().pattern(processor.currentPattern()).step(0, 2).trig; };
			const bool before = trig();
			click(editor, editor.stepKeyArea(2).getCentre());
			check(trig() != before, "a click on step key 3 toggles the trig");
			click(editor, editor.stepKeyArea(2).getCentre());
			check(trig() == before, "a second click takes it back");
			for(const int k : {0, 4, 8, 12, 14})
				click(editor, editor.stepKeyArea(k).getCentre());
		}

		// A strip's step: a drag on RESO writes a Lock on step 1, not the parameter
		{
			auto* reso = processor.parameter("t01_flt_res");
			const float base = reso->getValue();
			const auto strip = editor.stepKeyArea(0).getCentre() + juce::Point<int>(0, 21 * 3);	// 21 mm lower
			editor.showFocus(2);
			click(editor, strip);
			check(editor.page() == Editor::Page::Track && editor.trackPage().section() == 2, "a strip opens the Track "
				"page, as it was left");
			drag(editor, editor.cellArea("t01_flt_res").getCentre(), {50, 0});
			const auto& step = processor.sequencer().pattern(processor.currentPattern()).step(0, 0);
			check(step.lockCount == 1 && reso->getValue() == base, "a strip, then a drag on RESO: a Lock on step 1 ("
				+ juce::String(step.lockCount) + "), RESO left as it was");
			snapshot(editor, _folder.getChildFile("sound-lock.png"));
			click(editor, {10, 10});	// outside: leaves the lock edit
		}

		// Kits (ticket 06 of .scratch/lockstep-redesign): a Kit saved in Slot 3, the sound changed; Slot 3's row opens
		// it, LOAD asks again over the edits, a second click gives the Kit back; "all Kits", then empty Slot 6's SAVE
		// HERE fills it
		{
			using K = KitsPage;
			const auto word = [&](const int _action) { return editor.kitsPage().actionArea(_action).getCentre(); };
			auto* freq = processor.parameter("t02_flt_freq");
			freq->setValueNotifyingHost(0.25f);
			const float saved = freq->getValue();
			check(processor.saveKit(2), "a Kit saved in Slot 3");
			freq->setValueNotifyingHost(0.75f);
			editor.showPage(Editor::Page::Kits);
			editor.tick();
			click(editor, editor.kitsPage().slotArea(2).getCentre());
			check(editor.kitsPage().selected() == 2 && editor.kitsPage().shown() == 2,
				"a click on Slot 3's row opens it");
			click(editor, word(K::KitLoad));
			check(freq->getValue() != saved && processor.kitDiffers(), "LOAD over a Kit edited asks again");
			editor.tick();
			click(editor, word(K::KitLoad));
			check(freq->getValue() == saved && processor.currentKit() == 2 && !processor.kitDiffers(),
				"LOAD's second click gives Slot 3's Kit back");
			click(editor, editor.kitsPage().backArea().getCentre());
			check(editor.kitsPage().shown() == -1, "all Kits: the rows");
			processor.clearKit(5);
			editor.tick();
			click(editor, editor.kitsPage().slotArea(5).getCentre());
			check(editor.kitsPage().shown() == 5 && editor.kitsPage().actionArea(K::KitLoad).isEmpty()
				&& editor.kitsPage().actionArea(K::KitDelete).isEmpty()
				&& !editor.kitsPage().actionArea(K::KitImport).isEmpty(),
				"an empty Slot offers SAVE HERE and IMPORT, no LOAD, no DELETE");
			snapshot(editor, _folder.getChildFile("kits-empty.png"));
			click(editor, word(K::KitSave));
			check(!processor.kitSlot(5).empty() && processor.currentKit() == 5, "SAVE HERE fills Slot 6");
			processor.renameKit(5, "Dusty");
			editor.tick();
			click(editor, word(K::KitDelete));
			check(!processor.kitSlot(5).empty(), "a first click on DELETE keeps the Kit");

			// RENAME in place over the Kit's name; EXPORT, then IMPORT into empty Slot 10 (the chooser given by the
			// test); SAVE over another Slot's Kit asks again; a second click on DELETE empties the Slot
			editor.tick();
			click(editor, word(K::KitRename));
			check(editor.renameField().isVisible() && editor.renameField().getText() == "Dusty",
				"RENAME opens its field on the Kit's name");
			editor.renameField().setText("Dusty Room", false);
			editor.renameField().onReturnKey();
			check(!editor.renameField().isVisible() && processor.kitSlot(5).name == "Dusty Room",
				"RENAME names Slot 6 " + processor.kitSlot(5).name);
			const auto kitFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
				.getChildFile("edDrumsEditorKit.edkit");
			kitFile.deleteFile();
			Editor::chooseFileForTests = [kitFile](const juce::String&) { return kitFile; };
			editor.tick();
			click(editor, word(K::KitExport));
			check(kitFile.existsAsFile(), "EXPORT writes Slot 6 to " + kitFile.getFileName());
			click(editor, editor.kitsPage().backArea().getCentre());
			processor.clearKit(9);
			editor.tick();
			click(editor, editor.kitsPage().slotArea(9).getCentre());
			click(editor, word(K::KitImport));
			check(processor.kitSlot(9).name == "Dusty Room", "IMPORT reads it into Slot 10: " + processor.kitSlot(9).name);
			Editor::chooseFileForTests = nullptr;
			editor.tick();
			click(editor, word(K::KitSave));
			check(processor.currentKit() == 5, "SAVE over Slot 10's Kit asks again");
			editor.tick();
			click(editor, word(K::KitDelete));
			check(!processor.kitSlot(9).empty(), "DELETE on Slot 10 asks again");
			editor.tick();
			snapshot(editor, _folder.getChildFile("kits-delete.png"));
			click(editor, word(K::KitDelete));
			check(processor.kitSlot(9).empty(), "the second click empties Slot 10");
			kitFile.deleteFile();
			editor.showKits(2);
			freq->setValueNotifyingHost(0.5f);
		}

		// Browse, the LOCKER (ticket 20, stockage-proposition.md): a folder of three sounds and a text file dropped on
		// Browse joins it linked; SEARCH filters; a double-click loads a sample on the Track shown, a drag onto Track 6
		// there; a source chosen by its segment shows its card, RENAME names it, REMOVE SOURCE takes it out, a second
		// click where it erases a copy; IN THIS SET's sample kept in the Locker
		{
			using B = BrowsePage::Button;
			const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
			const auto samples = temp.getChildFile("edDrumsEditorSamples"), pack = temp.getChildFile("edDrumsEditorPack");
			for(const auto& f : {samples, pack})
			{
				f.deleteRecursively();
				f.createDirectory();
			}
			juce::WavAudioFormat wav;
			juce::AiffAudioFormat aiff;
			writeSound(wav, samples.getChildFile("kick_01.wav"), 44100, 13230);
			writeSound(aiff, samples.getChildFile("SD-snare.aif"), 48000, 9600);
			writeSound(wav, samples.getChildFile("hh closed.wav"), 44100, 4410);
			samples.getChildFile("notes.txt").replaceWithText("no audio");
			writeSound(wav, pack.getChildFile("clap 909.wav"), 44100, 6000);
			writeSound(wav, temp.getChildFile("edDrumsEditorElsewhere.wav"), 44100, 8000);
			auto& library = processor.sampleLibrary();
			const auto settle = [&]
			{
				const auto until = juce::Time::getMillisecondCounter() + 20000;
				while(!processor.takeLockerImport() && juce::Time::getMillisecondCounter() < until)
					juce::Thread::sleep(5);
				while((!library.update() || library.scanning()) && juce::Time::getMillisecondCounter() < until)
					juce::Thread::sleep(5);
				editor.tick();
				editor.tick();
			};
			// A source's segment: ALL first, then the sources in their order
			const auto segmentOf = [&](const juce::String& _name)
			{
				juce::StringArray names;
				for(const auto& s : library.sources())
					names.add(s.name.toUpperCase());
				return names.indexOf(_name.toUpperCase()) + 1;
			};

			editor.showPage(Editor::Page::Browse);
			click(editor, editor.browsePage().treeArea(2).getCentre());
			editor.tick();
			editor.filesDropped({samples.getFullPathName()}, editor.browsePage().rowArea(3).getCentre().x,
				editor.browsePage().rowArea(3).getCentre().y);
			settle();
			check(library.sources().size() == 1 && library.sources()[0].kind == SampleLibrary::Kind::Linked
				&& library.entries().size() == 3, "a folder dropped on Browse joins the LOCKER linked, "
				+ juce::String(library.entries().size()) + " samples");
			const int factoryCount = static_cast<int>(processor.factorySamples().size());
			check(editor.browsePage().count() == 3 + factoryCount && editor.searchField().isVisible(),
				"LOCKER's ALL lists " + juce::String(editor.browsePage().count()) + " samples, SEARCH shown");
			auto& search = editor.searchField();
			search.setText("snare", false);
			search.onTextChange();	// what the message loop calls
			check(editor.browsePage().count() == 1, "SEARCH \"snare\" leaves "
				+ juce::String(editor.browsePage().count()));
			doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
			const auto* snare = library.find(processor.sampleFingerprint(0));
			check(processor.sampleName(0) == "SD-snare.aif" && snare && snare->name == "SD-snare.aif"
				&& juce::roundToInt(processor.parameter("t01_machine")->convertFrom0to1(
					processor.parameter("t01_machine")->getValue())) == processor.samplerChoice(),
				"a double-click loads SD-snare.aif on Track 1, on the Sampler");
			search.setText({}, false);
			search.onTextChange();
			click(editor, editor.browsePage().treeArea(4).getCentre());
			check(editor.browsePage().count() == 3 + factoryCount,
				"SAMPLES, BY TYPE lists them all, FACTORY's included");
			drag(editor, editor.browsePage().rowArea(0).getCentre(), editor.browsePage().padArea(5).getCentre()
				- editor.browsePage().rowArea(0).getCentre());
			check(processor.sampleName(5).isNotEmpty(), "a drag onto Track 6's pad loads " + processor.sampleName(5));
			editor.showTrack(0);
			click(editor, editor.browsePage().treeArea(2).getCentre());
			editor.tick();
			click(editor, editor.browsePage().rowArea(0).getCentre());	// opened, auditioned: its sound drawn
			check(processor.auditioned() != nullptr && editor.browsePage().chosen(),
				"a click opens the sample and plays it, LISTEN WHILE CHOOSING on");
			{
				const auto nameOf = [&](const int _row)
				{
					return editor.browsePage().order().size() > static_cast<size_t>(_row)
						? editor.browsePage().order()[static_cast<size_t>(
						_row)] : -1;
				};
				const auto heard = [&] { return processor.auditioned() ? juce::String::fromUTF8(
					processor.auditioned()->name.c_str()) : juce::String(); };
				editor.tick();
				const auto opened = heard();
				click(editor, editor.browsePage().playArea(1).getCentre());
				const auto played = heard();
				check(nameOf(1) >= 0 && played.isNotEmpty() && played != opened,
					"the play triangle plays row 2 (" + played + "), the list stays");
				click(editor, editor.browsePage().listenArea().getCentre());
				editor.tick();
				click(editor, editor.browsePage().rowArea(0).getCentre());
				check(!editor.browsePage().listenWhileChoosing() && editor.browsePage().chosen() && heard() == played,
					"LISTEN WHILE CHOOSING off: a row opened plays nothing");
				editor.tick();
				click(editor, editor.browsePage().listenArea().getCentre());
				editor.tick();
				click(editor, editor.browsePage().rowArea(0).getCentre());
			}

			// TYPE: a click opens the types, CLAP chosen is the user's
			click(editor, editor.browsePage().buttonArea(B::Type).getCentre());
			editor.tick();
			click(editor, editor.selectorItemArea(static_cast<int>(SampleLibrary::Type::Clap)).getCentre());
			editor.tick();
			const auto clap = std::count_if(library.entries().begin(), library.entries().end(), [](const auto& _e)
			{
				return _e.type == SampleLibrary::Type::Clap && _e.typeFrom == SampleLibrary::TypeFrom::User;
			});
			check(clap == 1, "TYPE set to CLAP on " + juce::String(static_cast<int>(clap)) + " samples");
			// RENAME the sample: its field over the card's title, Return keeps the name
			click(editor, editor.browsePage().buttonArea(B::Rename).getCentre());
			check(editor.renameField().isVisible(), "RENAME opens its field");
			editor.renameField().setText("Closed hat", false);
			editor.renameField().onReturnKey();
			editor.tick();
			const auto renamed = std::find_if(library.entries().begin(), library.entries().end(),
				[](const auto& _e) { return _e.name == "Closed hat"; });
			check(!editor.renameField().isVisible() && renamed != library.entries().end()
				&& renamed->file.getFileName() == "hh closed.wav" && renamed->file.existsAsFile(),
				"RENAME names the first row's sample, no file renamed");
			// LOAD ON TRACK, at the card's foot; then ON TRACK 1, a state
			snapshot(editor, _folder.getChildFile("browse-sample-load.png"));
			click(editor, editor.browsePage().padArea(0).getCentre());
			check(processor.sampleName(0) == "hh closed.wav", "Track 1's pad loads " + processor.sampleName(0));
			snapshot(editor, _folder.getChildFile("browse-samples.png"));
			click(editor, editor.browsePage().buttonArea(B::Type).getCentre());
			snapshot(editor, _folder.getChildFile("browse-type-selector.png"));

			// A Rytm sound (ticket 21 of the v2 map) dropped on the SAMPLE LAYER block: its SAMPLE page as the
			// layer's values, its end the Rytm's, Browse chosen for its sample, which a double-click loads on the layer
			// and shows Sound again; a sample dropped there after ends as the DT2's; a file not a Rytm sound changes
			// nothing
			{
				rytm::Sound sound;
				sound.name = "RYTM KICK";
				sound.tune = 71;
				sound.fine = 84;
				sound.sample = 6;
				sound.start = 30 << 8;
				sound.end = 90 << 8;
				sound.level = 100;
				sound.bitReduction = 12;
				const auto bytes = rytm::writeSound(sound);
				const auto syx = temp.getChildFile("edDrumsRytmKick.syx");
				syx.replaceWithData(bytes.data(), bytes.size());
				editor.showTrack(0);
				editor.showPage(Editor::Page::Track);
				editor.showTiles();
				editor.tick();
				const auto at = editor.trackPage().layerBlockArea().getCentre();
				check(editor.isInterestedInFileDrag({syx.getFullPathName()}), "a .syx not taken on Sound");
				editor.filesDropped({syx.getFullPathName()}, at.x, at.y);
				const auto value = [&](const char* _id)
				{
					auto* parameter = processor.parameter(juce::String("t01_") + _id);
					return juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
				};
				check(value("layer_on") == 1 && value("layer_tune") == 71 && value("layer_fine") == 104
					&& value("layer_start") == 32 && value("layer_length") == 63 && value("layer_level") == 100
					&& value("layer_br") == 12 && value("layer_play") == 0,
					"the Rytm sound's SAMPLE page not the layer's");
				check(processor.rytmEnd(0) && editor.page() == Editor::Page::Browse,
					"the Rytm sound imported: its end not the Rytm's, or Browse not shown for its sample");
				snapshot(editor, _folder.getChildFile("browse-rytm-sound.png"));
				doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
				const int layer = Processor::layerSlot(0);
				check(processor.sampleName(layer).isNotEmpty() && processor.rytmEnd(0)
					&& editor.page() == Editor::Page::Track, "the double-click does not load the layer's sample, "
					+ processor.sampleName(layer));
				editor.tick();
				editor.filesDropped({samples.getChildFile("kick_01.wav").getFullPathName()}, at.x, at.y);
				check(processor.sampleName(layer) == "kick_01.wav" && !processor.rytmEnd(0),
					"a sample dropped on the layer after keeps the Rytm's end");
				const auto other = temp.getChildFile("edDrumsNotRytm.syx");
				other.replaceWithData("\xF0\x43\x00\xF7", 4);
				editor.filesDropped({other.getFullPathName()}, at.x, at.y);
				// What failed, red, in the foot line
				snapshot(editor, _folder.getChildFile("sound-toast-error.png"));
				check(processor.sampleName(layer) == "kick_01.wav" && value("layer_tune") == 71
					&& editor.page() == Editor::Page::Track, "a .syx not a Rytm sound changes the layer");
				syx.deleteFile();
				other.deleteFile();
			}

			// A step's sample (ticket 07 of the v2 map): + LOCK's SAMPLE, on the Sampler's Track, adds its lane; a
			// click on a step shows Browse choosing its sample, the pointer over a row auditions it, LOCK ON STEP or a
			// double-click locks it there and shows Seq again; a double-click on the lane is a click and no Lock; a
			// drag across the lane's Locks takes them off, its X the lane; another page gives the choice up
			{
				using SB = SeqPage::SeqButton;
				const auto sampleLock = [&](const int _step)
				{
					return lockAt(processor.sequencer().pattern(processor.currentPattern()), 0, _step, SampleLock);
				};
				editor.showPage(Editor::Page::Seq);
				editor.showSeqTab(0);
				editor.tick();
				click(editor, editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
				editor.tick();
				const auto entry = editor.seqPage().lockMenuArea(SampleLock);
				check(!entry.isEmpty(), "+ LOCK lists SAMPLE on the Sampler's Track");
				click(editor, entry.getCentre());
				editor.tick();
				const auto laneStep = [&](const int _step)
				{
					const auto& seq = editor.seqPage();
					const auto lane = seq.laneArea(seq.lockLanes() - 1 - seq.lockScroll());
					return juce::Point<int>(lane.getX() + lane.getWidth() * (2 * _step + 1) / 32, lane.getCentreY());
				};
				check(editor.seqPage().lockLanes() >= 1 && !editor.seqPage().lockMenuOpen(), "SAMPLE adds its lane");
				doubleClick(editor, laneStep(2));
				editor.tick();
				check(editor.page() == Editor::Page::Browse && editor.pickStep() == 2 && !sampleLock(2),
					"a double-click on step 3 shows Browse choosing its sample, no Lock written");
				const auto rowName = [&](const int _row)
				{
					editor.mouseMove(mouse(editor, editor.browsePage().rowArea(_row).getCentre(),
						editor.browsePage().rowArea(_row).getCentre()));
					editor.tick();
					const auto* a = processor.auditioned();
					return a ? juce::String::fromUTF8(a->name.c_str()) : juce::String();
				};
				const auto first = rowName(1), second = rowName(0);
				check(first.isNotEmpty() && second.isNotEmpty() && first != second,
					"the pointer over a row auditions it: " + first + ", then " + second);
				click(editor, editor.browsePage().rowArea(0).getCentre());
				click(editor, editor.browsePage().padArea(0).getCentre());
				editor.tick();
				const auto* locked = sampleLock(2);
				const auto* chosen = locked ? library.find(SampleLibrary::fingerprintText(locked->sample)) : nullptr;
				check(editor.page() == Editor::Page::Seq && editor.pickStep() < 0 && chosen
					&& processor.lockSampleName(locked->sample) == chosen->name
					&& editor.seqPage().laneSteps(SampleLock)[2].locked,
						"LOCK ON STEP locks the sample pointed at on step 3 ("
					+ (chosen ? chosen->name : juce::String("none")) + ") and shows Seq, its lane holding it");
				click(editor, laneStep(4));
				editor.tick();
				doubleClick(editor, editor.browsePage().rowArea(1).getCentre());
				editor.tick();
				int count = 0;
				editor.seqPage().laneSteps(SampleLock, &count);
				check(editor.page() == Editor::Page::Seq && sampleLock(4) && count == 2,
					"a double-click on a row locks it on step 5: " + juce::String(count) + " sample Locks");
				snapshot(editor, _folder.getChildFile("seq-sample-lane.png"));
				drag(editor, laneStep(2), laneStep(5) - laneStep(2));
				editor.tick();
				check(!sampleLock(2) && !sampleLock(4) && editor.page() == Editor::Page::Seq,
					"a drag across the lane's Locks takes them off");
				click(editor, laneStep(0));
				editor.showPage(Editor::Page::Track);
				check(editor.pickStep() < 0, "another page gives the choice up");
				editor.showPage(Editor::Page::Seq);
				editor.tick();
				const int lanes = editor.seqPage().lockLanes();
				click(editor, editor.seqPage().laneDeleteArea(lanes - 1 - editor.seqPage().lockScroll()).getCentre());
				editor.tick();
				check(editor.seqPage().lockLanes() == lanes - 1, "the lane's X takes SAMPLE's lane off");
				// Ticket 08: LAYER SAMPLE, the sample layer's, on the same step as the Sampler's
				click(editor, editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
				editor.tick();
				click(editor, editor.seqPage().lockMenuArea(SampleLock).getCentre());
				click(editor, editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
				editor.tick();
				check(!editor.seqPage().lockMenuArea(SampleLayerLock).isEmpty(), "+ LOCK lists LAYER SAMPLE");
				click(editor, editor.seqPage().lockMenuArea(SampleLayerLock).getCentre());
				editor.tick();
				// Lane _row's step _step, LANES turned to the lane's page (three a page)
				const auto laneOf = [&](const int _row, const int _step)
				{
					for(int g = 0; g < 8
						&& (_row < editor.seqPage().lockScroll() || _row >= editor.seqPage().lockScroll() + 3); ++g)
					{
						click(editor, editor.seqPage().seqButtonArea(SB::Lanes).getCentre());
						editor.tick();
					}
					const auto lane = editor.seqPage().laneArea(_row - editor.seqPage().lockScroll());
					return juce::Point<int>(lane.getX() + lane.getWidth() * (2 * _step + 1) / 32, lane.getCentreY());
				};
				const int layerRow = editor.seqPage().lockLanes() - 1;
				click(editor, laneOf(layerRow - 1, 6));
				editor.tick();
				doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
				editor.tick();
				click(editor, laneOf(layerRow, 6));
				editor.tick();
				doubleClick(editor, editor.browsePage().rowArea(1).getCentre());
				editor.tick();
				const auto& pattern = processor.sequencer().pattern(processor.currentPattern());
				const auto* machineLock = lockAt(pattern, 0, 6, SampleLock);
				const auto* layerLock = lockAt(pattern, 0, 6, SampleLayerLock);
				check(machineLock && layerLock && machineLock->sample != layerLock->sample
					&& editor.seqPage().laneSteps(SampleLayerLock)[6].locked,
						"step 7 locks the Sampler's sample and its "
					"layer's, each from its own lane");
				snapshot(editor, _folder.getChildFile("seq-sample-layer-lane.png"));
				processor.editSequencer([](Sequencer& _s)
				{
					auto& p = _s.editPattern(_s.currentPattern());
					p.removeLock(0, 6, SampleLock);
					p.removeLock(0, 6, SampleLayerLock);
				});
				editor.tick();
				for(int k = 0; k < 2; ++k)
				{
					const auto& seq = editor.seqPage();
					click(editor, seq.laneDeleteArea(seq.lockLanes() - 1 - seq.lockScroll()).getCentre());
					editor.tick();
				}
				check(editor.seqPage().lockLanes() == lanes - 1, "their X take both lanes off");

				editor.showTrack(0);
				editor.showPage(Editor::Page::Browse);
				editor.tick();
			}

			// The source, by its segment: its card; RENAME
			click(editor, editor.browsePage().segmentArea(segmentOf(samples.getFileName())).getCentre());
			editor.tick();
			check(editor.browsePage().count() == 3, "the source's segment lists its 3 samples");
			click(editor, editor.browsePage().segmentArea(segmentOf(samples.getFileName())).getCentre());
			check(editor.renameField().isVisible(), "the source chosen again renames it in place");
			editor.renameField().setText("Drums 2024", false);
			editor.renameField().onReturnKey();
			editor.tick();
			check(library.sources()[0].name == "Drums 2024", "RENAME names the source " + library.sources()[0].name);
			snapshot(editor, _folder.getChildFile("browse-locker-source.png"));

			// FACTORY, a source after the folders: the factory bank's samples; a double-click loads one, the Track's
			// sample a reference to its slot
			const auto& factory = processor.factorySamples();
			if(!factory.empty())
			{
				editor.tick();
				click(editor, editor.browsePage().segmentArea(2).getCentre());
				editor.tick();
				check(editor.browsePage().count() == static_cast<int>(factory.size()), "FACTORY lists "
					+ juce::String(editor.browsePage().count()) + " samples, not "
					+ juce::String(static_cast<int>(factory.size())));
				snapshot(editor, _folder.getChildFile("browse-factory-source.png"));
				click(editor, editor.browsePage().rowArea(0).getCentre());
				check(processor.auditioned() && processor.auditioned()->factory > 0, "a click auditions the factory sample");
				editor.tick();
				doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
				editor.tick();
				check(processor.sampleFingerprint(0) == factory[0].fingerprint && processor.sampleName(0) == factory[0].name
					&& juce::roundToInt(processor.parameter("t01_machine")->convertFrom0to1(
						processor.parameter("t01_machine")->getValue())) == processor.samplerChoice(),
					"a double-click loads " + factory[0].name + " on Track 1, on the Sampler");
				snapshot(editor, _folder.getChildFile("browse-factory.png"));
			}
			else
				std::printf("  (no flash image: FACTORY not shown)\n");

			// IN THIS SET: a sample no source holds, on Track 8; KEEP IN LOCKER makes it FROM SETS'
			juce::String error;
			check(processor.loadSample(7, temp.getChildFile("edDrumsEditorElsewhere.wav"), error), "a sample on Track 8");
			editor.tick();
			editor.tick();
			const int setSegment = editor.browsePage().segments() - 1;
			click(editor, editor.browsePage().segmentArea(setSegment).getCentre());
			editor.tick();
			check(editor.browsePage().count() == 1, "IN THIS SET lists " + juce::String(editor.browsePage().count()));
			click(editor, editor.browsePage().rowArea(0).getCentre());
			snapshot(editor, _folder.getChildFile("browse-set.png"));
			click(editor, editor.browsePage().buttonArea(B::Remove).getCentre());	// KEEP IN LOCKER
			settle();
			const auto* kept = library.find(processor.sampleFingerprint(7));
			check(kept && library.sources()[static_cast<size_t>(kept->folder)].name == "FROM SETS"
				&& library.sources()[static_cast<size_t>(kept->folder)].kind == SampleLibrary::Kind::Imported
				&& processor.setSamples().empty(), "KEEP IN LOCKER: the sample in FROM SETS, IN THIS SET empty");

			// IMPORT PACK: copied into the Locker; REMOVE SOURCE asks again, then erases the copy alone
			check(processor.addToLocker(pack, true), "IMPORT PACK started");
			settle();
			const int packSource = segmentOf(pack.getFileName()) - 1;
			check(packSource >= 0 && library.sources()[static_cast<size_t>(packSource)].kind
				== SampleLibrary::Kind::Imported, "the pack is an IMPORTED source");
			const auto copy = packSource >= 0 ? library.sources()[static_cast<size_t>(packSource)].folder : juce::File();
			click(editor, editor.browsePage().segmentArea(packSource + 1).getCentre());
			editor.tick();
			click(editor, editor.browsePage().rowArea(0).getCentre());
			editor.tick();
			click(editor, editor.browsePage().buttonArea(B::Remove).getCentre());
			editor.tick();
			check(library.sources().size() == 3 && copy.isDirectory(), "a first click on REMOVE SOURCE keeps the pack");
			snapshot(editor, _folder.getChildFile("browse-remove-again.png"));
			click(editor, editor.browsePage().buttonArea(B::Remove).getCentre());
			editor.tick();
			check(library.sources().size() == 2 && !copy.exists() && pack.getChildFile("clap 909.wav").existsAsFile(),
				"the second click erases the pack's copy, the pack stays");
			// The linked folder: one click, its files stay
			click(editor, editor.browsePage().segmentArea(segmentOf("Drums 2024")).getCentre());
			editor.tick();
			click(editor, editor.browsePage().rowArea(0).getCentre());
			editor.tick();
			click(editor, editor.browsePage().buttonArea(B::Remove).getCentre());
			settle();
			check(library.sources().size() == 1 && samples.getChildFile("kick_01.wav").existsAsFile(),
				"REMOVE SOURCE on the linked folder: it leaves, its files on the disk");
			snapshot(editor, _folder.getChildFile("browse-locker.png"));
			// A pad, nothing chosen: its Track selected
			click(editor, editor.browsePage().padArea(2).getCentre());
			check(!editor.browsePage().chosen() && editor.track() == 2, "a pad, nothing chosen, selects Track 3: "
				+ juce::String(editor.track() + 1));
			editor.showTrack(0);
		}

		// Ticket 19: Kits' LOAD AT ITS START gives the pattern playing the Slot selected; Browse's KITS lists the Bank, a
		// double-click loads; TRACK SOUNDS lists the Library, a double-click loads on the Track shown, a drag onto Track 4
		{
			editor.showPage(Editor::Page::Kits);
			editor.tick();
			click(editor, editor.kitsPage().slotArea(2).getCentre());
			click(editor, editor.kitsPage().actionArea(KitsPage::KitPatternLoad).getCentre());
			check(processor.patternKit(processor.currentPattern()) == 2, "LOAD AT ITS START: pattern's Kit Slot 3");
			snapshot(editor, _folder.getChildFile("kits-pattern.png"));
			click(editor, editor.kitsPage().actionArea(KitsPage::KitPatternKeep).getCentre());
			check(processor.patternKit(processor.currentPattern()) == -1, "KEEP THE KIT");

			auto* level = processor.parameter("t01_level");
			level->setValueNotifyingHost(level->convertTo0to1(33));
			check(processor.saveTrackSound(0, "Low kick").existsAsFile(), "a Track sound saved");
			level->setValueNotifyingHost(level->convertTo0to1(100));
			editor.tick();
			click(editor, editor.kitsPage().actionArea(KitsPage::KitSoundLoad).getCentre());
			snapshot(editor, _folder.getChildFile("kits-sound-selector.png"));
			click(editor, editor.kitsPage().backArea().getCentre());	// beside the list: it closes, nothing else
			editor.showPage(Editor::Page::Browse);
			click(editor, editor.browsePage().treeArea(0).getCentre());
			editor.tick();
			check(editor.browsePage().count() >= 2, "KITS lists " + juce::String(editor.browsePage().count())
				+ " Kits");
			const int first = editor.browsePage().order()[0];
			doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
			check(processor.currentKit() == first, "a double-click on KITS' first row loads its Slot, "
				+ juce::String(processor.currentKit() + 1));
			click(editor, editor.browsePage().treeArea(1).getCentre());
			editor.tick();
			check(editor.browsePage().count() == 1 && editor.searchField().isVisible(),
				"TRACK SOUNDS lists the sound saved");
			click(editor, editor.browsePage().rowArea(0).getCentre());
			check(processor.auditioned() != nullptr && editor.browsePage().chosen(),
				"a click opens the Track sound and plays it");
			snapshot(editor, _folder.getChildFile("browse-sounds.png"));
			editor.tick();
			doubleClick(editor, editor.browsePage().rowArea(0).getCentre());
			check(juce::roundToInt(level->convertFrom0to1(level->getValue())) == 33, "a double-click loads it on Track 1");
			drag(editor, editor.browsePage().rowArea(0).getCentre(), editor.browsePage().padArea(3).getCentre()
				- editor.browsePage().rowArea(0).getCentre());
			auto* level4 = processor.parameter("t04_level");
			check(juce::roundToInt(level4->convertFrom0to1(level4->getValue())) == 33, "a drag loads it on Track 4");
			editor.showTrack(0);
		}

		// Ticket 24: MACHINES' gestures, Master's M, S and THR, FX's cells and SYNC, the Menu's TEMPO
		machinesMasterFx(editor, processor);

		editor.showPage(Editor::Page::Track);
		// Ticket 37: VOICE draws the Hit of the Track shown, rendered apart; a value changed asks it again, the old one
		// greyed meanwhile; a click plays it
		{
			const auto waitPicture = [&](const char* _what)
			{
				for(int i = 0; i < 2000 && (processor.previewPending() || !processor.trackPreview()); ++i)
				{
					editor.tick();
					juce::Thread::sleep(5);
				}
				check(processor.trackPreview() && !processor.previewPending(), juce::String("the Hit rendered: ") + _what);
			};
			editor.showFocus(0);
			editor.tick();
			waitPicture("Track 1");
			const auto first = processor.trackPreview();
			check(!first->mid.empty(), "the Hit has samples");
			auto* level = processor.parameter("t01_level");
			const float levelWas = level->getValue();
			level->setValueNotifyingHost(0.2f);
			juce::Thread::sleep(static_cast<int>(Processor::PreviewGap) + 10);
			editor.tick();
			check(processor.previewPending() || processor.trackPreview()->serial != first->serial,
				"LEVEL changed: a later Hit asked");
			waitPicture("LEVEL changed");
			check(processor.trackPreview()->serial != first->serial, "LEVEL changed: another Hit");
			level->setValueNotifyingHost(levelWas);
			waitPicture("LEVEL back");
			snapshot(editor, _folder.getChildFile("sound.png"));
			click(editor, editor.trackPage().voiceArea().getCentre());
			check(processor.auditioned() != nullptr && processor.auditioned()->name == "Hit", "a click plays the Hit drawn");
			// Track 10's ROUND KICK, which the tests before leave as the Kit has it
			editor.showTrack(9);
			editor.tick();
			waitPicture("Track 10");
			snapshot(editor, _folder.getChildFile("sound-hit.png"));
			editor.showTrack(0);
			editor.tick();
		}
		{
			// SOPHIE: its factory sound in the Machine block; page 3 with AMP off, the amp's envelope greyed
			auto* machine = processor.parameter("t01_machine");
			auto* ampOn = processor.parameter("t01_amp_on");
			const float ampWas = ampOn->getValue();
			const float was = machine->getValue();
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(processor.sophieChoice())));
			processor.setSophieSound(0, 13);
			editor.showMachinePage(0);
			snapshot(editor, _folder.getChildFile("sound-sophie.png"));
			// Its sounds in the drawing's place, the one playing chosen again; CHOKES in its cell's place
			click(editor, editor.trackPage().voiceArea().getCentre());
			snapshot(editor, _folder.getChildFile("sound-sophie-selector.png"));
			click(editor, editor.selectorItemArea(13).getCentre());
			// The voice's own values (PITCH, CHOKES) on the page after the machine's
			for(int page = 0; page < editor.trackPage().pages(0); ++page)
			{
				editor.showFocus(0, page);
				editor.tick();
				if(editor.cellArea("t01_chokes").isEmpty())
					continue;
				click(editor, editor.cellArea("t01_chokes").getCentre());
				snapshot(editor, _folder.getChildFile("sound-chokes-selector.png"));
				click(editor, editor.trackPage().colourArea().getCentre());	// beside the list: it closes
				break;
			}
			editor.showMachinePage(0);
			editor.showMachinePage(2);
			ampOn->setValueNotifyingHost(0.0f);
			snapshot(editor, _folder.getChildFile("sound-sophie-p3.png"));
			ampOn->setValueNotifyingHost(ampWas);
			editor.showMachinePage(0);
			machine->setValueNotifyingHost(was);
			editor.tick();
		}
		{
			// The Sampler on VINTAGE, its grain's page; Drive 1 a DAC at 64
			auto* machine = processor.parameter("t01_machine");
			auto* grain = processor.parameter("t01_m9");
			auto* drive = processor.parameter("t01_drv1_type");
			auto* amount = processor.parameter("t01_drv1_amount");
			const float was = machine->getValue(), grainWas = grain->getValue(), driveWas = drive->getValue(),
				amountWas = amount->getValue();
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(processor.samplerChoice())));
			editor.tick();
			grain->setValueNotifyingHost(grain->convertTo0to1(static_cast<float>(vintage::GrainValues[1])));
			drive->setValueNotifyingHost(drive->convertTo0to1(static_cast<float>(DriveType::Dac)));
			amount->setValueNotifyingHost(amount->convertTo0to1(64.0f));
			editor.showMachinePage(1);
			snapshot(editor, _folder.getChildFile("sound-vintage.png"));
			// Ticket 02: Drive 2 ANALOG ≈, its name and its gain (Drive 1's title lies under the last toast)
			{
				auto* drive2 = processor.parameter("t01_drv2_type");
				auto* amount2 = processor.parameter("t01_drv2_amount");
				const float drive2Was = drive2->getValue(), amount2Was = amount2->getValue();
				drive2->setValueNotifyingHost(drive2->convertTo0to1(static_cast<float>(DriveType::SyntaktAnalog)));
				amount2->setValueNotifyingHost(amount2->convertTo0to1(127.0f));
				editor.tick();
				snapshot(editor, _folder.getChildFile("sound-analog-drive.png"));
				const auto text = amount2->getText(amount2->getValue(), 32);
				check(text == "+30.0 dB", "Drive 2 ANALOG: its type named \"" + drive2->getCurrentValueAsText()
					+ "\", its AMOUNT 127 \"" + text + "\"");
				drive2->setValueNotifyingHost(drive2Was);
				amount2->setValueNotifyingHost(amount2Was);
			}
			editor.showMachinePage(0);
			// Ticket 37: the sample under the Hit, what it plays between two marks: VINTAGE's STRT 32 and END 96 at
			// 32/128 and 96/127 of the picture; CLEAN's ONESHOT, STRT 32 and LEN 32, at 32/127 and 64/127
			{
				auto* mode = processor.parameter("t01_m3");
				auto* start = processor.parameter("t01_m5");
				auto* end = processor.parameter("t01_m6");
				const float modeWas = mode->getValue(), startWas = start->getValue(), endWas = end->getValue();
				start->setValueNotifyingHost(start->convertTo0to1(32.0f));
				end->setValueNotifyingHost(end->convertTo0to1(96.0f));
				editor.tick();
				snapshot(editor, _folder.getChildFile("sound-sample-vintage.png"));
				grain->setValueNotifyingHost(grain->convertTo0to1(static_cast<float>(vintage::GrainValues[2])));
				mode->setValueNotifyingHost(0.0f);
				end->setValueNotifyingHost(end->convertTo0to1(32.0f));
				editor.tick();
				snapshot(editor, _folder.getChildFile("sound-sample-clean.png"));
				// Ticket 12: in MODE SLICE the picture edits the Track's slices. A click puts a mark where it falls, a
				// drag moves it, a double click takes it away; the state keeps them
				{
					const auto slice = static_cast<float>(Dt2Player::SliceMode * 128 / 6 + 10);
					mode->setValueNotifyingHost(mode->convertTo0to1(slice));
					processor.setSlices(0, {});
					editor.tick();
					const auto area = editor.trackPage().voiceArea();
					const auto frames = static_cast<double>(processor.trackSample(0)->pcm.size());
					const auto at = [&](const double _u)
					{
						return juce::Point<int>(area.getX() + juce::roundToInt(_u * area.getWidth()),
							area.getCentreY());
					};
					const auto near = [&](const int _i, const double _u)
					{
						const auto& s = processor.slices(0);
						return _i < s.count && std::abs(s.marks[static_cast<size_t>(_i)] / frames - _u) < 0.02;
					};
					click(editor, at(0.25));
					click(editor, at(0.5));
					check(processor.slices(0).count == 2 && near(0, 0.25) && near(1, 0.5),
						"SLICE: two clicks, two marks");
					drag(editor, at(0.5), {juce::roundToInt(0.1 * area.getWidth()), 0});
					check(processor.slices(0).count == 2 && near(1, 0.6), "SLICE: a mark dragged does not follow");
					editor.tick();
					snapshot(editor, _folder.getChildFile("sound-slice.png"));
				click(editor, editor.trackPage().sliceGridArea().getCentre());
				snapshot(editor, _folder.getChildFile("sound-grid-selector.png"));
				click(editor, editor.trackPage().colourArea().getCentre());	// beside the list: it closes
					doubleClick(editor, at(0.25));
					check(processor.slices(0).count == 1 && near(0, 0.6),
						"SLICE: a double click does not take its mark");
					juce::MemoryBlock state;
					processor.getStateInformation(state);
					Processor other;
					other.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
					check(other.slices(0) == processor.slices(0), "SLICE: the state does not keep the marks");
					// GRID 8: seven marks at the eighths, in place of the others
					click(editor, editor.trackPage().sliceGridArea().getCentre());
					click(editor, editor.selectorItemArea(2).getCentre());
					check(processor.slices(0).count == 7 && near(0, 0.125) && near(6, 0.875),
						"SLICE: GRID 8 not eight slices");
					processor.setSlices(0, {});
				}
				grain->setValueNotifyingHost(grain->convertTo0to1(static_cast<float>(vintage::GrainValues[1])));
				mode->setValueNotifyingHost(modeWas);
				start->setValueNotifyingHost(startWas);
				end->setValueNotifyingHost(endWas);
				editor.tick();
			}
			amount->setValueNotifyingHost(amountWas);
			drive->setValueNotifyingHost(driveWas);
			grain->setValueNotifyingHost(grainWas);
			machine->setValueNotifyingHost(was);
			editor.tick();
		}
		{
			// Drive 2 the Digitakt II's Overdrive at 96: its AMOUNT the master's DRIVE in dB
			auto* drive = processor.parameter("t01_drv2_type");
			auto* amount = processor.parameter("t01_drv2_amount");
			const float driveWas = drive->getValue(), amountWas = amount->getValue();
			drive->setValueNotifyingHost(drive->convertTo0to1(static_cast<float>(DriveType::Overdrive)));
			amount->setValueNotifyingHost(amount->convertTo0to1(96.0f));
			const auto text = amount->getText(amount->getValue(), 32);
			check(drive->getText(drive->getValue(), 32) == "Overdrive" && text.endsWith("dB"),
				"Drive 2 Overdrive, AMOUNT 96 reads " + text);
			editor.showFocus(5);
			snapshot(editor, _folder.getChildFile("sound-overdrive.png"));
			editor.showFocus(0);
			amount->setValueNotifyingHost(amountWas);
			drive->setValueNotifyingHost(driveWas);
			editor.tick();
		}
		editor.showFocus(6);
		click(editor, editor.trackPage().assignArea(0).getCentre());
		snapshot(editor, _folder.getChildFile("sound-assign.png"));
		click(editor, editor.trackPage().assignArea(0).getCentre());
		editor.showTiles();
		snapshot(editor, _folder.getChildFile("sound-rows.png"));
		editor.showTiles();
		snapshot(editor, _folder.getChildFile("sound-rows-2.png"));

		// REPEAT GAP in note values: Track 1's Sampler shows SYNC on REPEAT GAP's name line; on, the note takes its place
		{
			auto* sync = processor.parameter("t01_gap_sync");
			// _id shown on the voice's own page, or on Machine 1-8's
			const auto shown = [&](const char* _id, const bool _own)
			{
				editor.showFocus(0, _own ? editor.trackPage().machinePages() : 0);
				editor.tick();
				return !editor.cellArea(_id).isEmpty();
			};
			check(!shown("t01_gap_note", true) && shown("t01_m8", false) && shown("t01_gap_sync", true),
				"the Sampler: SYNC shown, REPEAT GAP in its own values");
			click(editor, editor.cellArea("t01_gap_sync").getCentre());
			check(sync->getValue() > 0.5f && shown("t01_gap_note", true) && !shown("t01_m8", false),
				"a click on SYNC: REPEAT GAP in note values");
			shown("t01_gap_sync", true);
			snapshot(editor, _folder.getChildFile("sound-repeat-sync.png"));
			click(editor, editor.cellArea("t01_gap_sync").getCentre());
			check(sync->getValue() < 0.5f && shown("t01_m8", false), "a second click: its own values again");
			// LOFI KICK, a CRUNCH 12 machine: SYNC on its Machine 7
			auto* machine = processor.parameter("t01_machine");
			const float was = machine->getValue();
			const auto& list = processor.machines();
			int lofi = -1;
			for(size_t i = 0; i < list.size(); ++i)
				if(list[i] == elektron::drums::Machine{elektron::drums::Family::Machinedrum, 48})
					lofi = static_cast<int>(i);
			machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(lofi)));
			shown("t01_gap_sync", true);
			click(editor, editor.cellArea("t01_gap_sync").getCentre());
			check(lofi >= 0 && sync->getValue() > 0.5f && shown("t01_gap_note", true) && !shown("t01_m7", false)
				&& shown("t01_m8", false), "LOFI KICK: SYNC puts the note in REPEAT GAP's place, Machine 7");
			sync->setValueNotifyingHost(0.0f);
			machine->setValueNotifyingHost(was);
			editor.tick();
		}

		// Ticket 39: PITCH. On BD MODERN, which plays its NOTE at TUNE 88, TUNE is hidden and PITCH shows NOTE plus TUNE's
		// distance from 88; a click on PITCH puts TUNE back at 88 and NOTE at the pitch shown. On ROUND KICK, a
		// Machinedrum machine, TUNE stays and NOTE, which plays nothing of it, is not shown (ticket 40)
		{
			auto* machine = processor.parameter("t01_machine");
			auto* tune = processor.parameter("t01_m1");
			auto* note = processor.parameter("t01_note");
			const float machineWas = machine->getValue(), tuneWas = tune->getValue(), noteWas = note->getValue();
			const auto& list = processor.machines();
			const auto indexOf = [&](const Machine& _m)
			{
				return static_cast<float>(std::find(list.begin(), list.end(), _m) - list.begin());
			};
			const auto pitchText = [&]
			{
				for(const auto& c : editor.cells())
					if(c.parameter == note && c.visible)
						return c.valueText(c.normalised());
				return juce::String();
			};
			const auto plain = [](const juce::RangedAudioParameter* _p)
			{
				return juce::roundToInt(_p->convertFrom0to1(_p->getValue()));
			};
			machine->setValueNotifyingHost(machine->convertTo0to1(indexOf({Family::Syntakt, 0})));
			tune->setValueNotifyingHost(tune->convertTo0to1(76.0f));
			note->setValueNotifyingHost(note->convertTo0to1(60.0f));
			editor.showMachinePage(0);
			editor.tick();
			const bool tuneHidden = editor.cellArea("t01_m1").isEmpty();
			editor.showFocus(0, editor.trackPage().machinePages());
			editor.tick();
			check(tuneHidden && pitchText() == "C3",
				"BD MODERN, TUNE 76, NOTE C4: TUNE hidden, PITCH C3 (" + pitchText() + ")");
			click(editor, editor.cellArea("t01_note").getCentre());
			editor.tick();
			check(plain(tune) == 88 && plain(note) == 48 && pitchText() == "C3",
				"a click on PITCH: TUNE 88, NOTE C3, PITCH still C3 (TUNE " + juce::String(plain(tune)) + ", NOTE "
				+ juce::String(plain(note)) + ")");
			machine->setValueNotifyingHost(machine->convertTo0to1(indexOf({Family::Machinedrum, 16})));
			editor.tick();
			const auto pitchShown = pitchText();
			editor.showMachinePage(0);
			editor.tick();
			check(!editor.cellArea("t01_m1").isEmpty() && pitchShown.isEmpty(), "ROUND KICK: TUNE shown, NOTE not");
			// Ticket 40: SOPHIE's TUNE, its Machine 2, half a semitone a value, and a Syntakt analog kick's are hidden
			// too. SOPHIE at TUNE 71 (3.5 semitones) shows E4 over C4; a click leaves the half semitone in TUNE, 63,
			// and NOTE E4
			auto* tune2 = processor.parameter("t01_m2");
			const float tune2Was = tune2->getValue();
			const auto pitchOn = [&](const Machine& _m, juce::RangedAudioParameter* _tune, const float _value,
				const juce::String& _cell)
			{
				machine->setValueNotifyingHost(machine->convertTo0to1(indexOf(_m)));
				_tune->setValueNotifyingHost(_tune->convertTo0to1(_value));
				note->setValueNotifyingHost(note->convertTo0to1(60.0f));
				editor.showMachinePage(0);
				editor.tick();
				const bool hidden = editor.cellArea(_cell).isEmpty();
				editor.showFocus(0, editor.trackPage().machinePages());
				editor.tick();
				const auto before = pitchText();
				click(editor, editor.cellArea("t01_note").getCentre());
				editor.tick();
				return std::make_tuple(hidden, before, pitchText());
			};
			{
				const auto [hidden, before, after] = pitchOn({Family::Sophie, 0}, tune2, 71.0f, "t01_m2");
				check(hidden && before == "E4" && after == "E4" && plain(tune2) == 63 && plain(note) == 64,
					"FUSE, TUNE 71: TUNE hidden, PITCH E4 (" + before + "); a click: TUNE 63, NOTE E4 (TUNE "
					+ juce::String(plain(tune2)) + ", NOTE " + juce::String(plain(note)) + ", PITCH " + after + ")");
			}
			// SOPHIE plays 24 semitones about C4 at most: TUNE 127 (31.5) shows C6; a click puts TUNE at 64 and NOTE at
			// C6, and a drag up stops there
			{
				const auto [hidden, before, after] = pitchOn({Family::Sophie, 0}, tune2, 127.0f, "t01_m2");
				drag(editor, editor.cellArea("t01_note").getCentre(), {300, 0});
				editor.tick();
				check(hidden && before == "C6" && after == "C6" && plain(tune2) == 64 && plain(note) == 84
					&& pitchText() == "C6", "FUSE, TUNE 127: PITCH C6 (" + before + "); a click, a drag up: TUNE 64, "
					"NOTE C6 (TUNE " + juce::String(plain(tune2)) + ", NOTE " + juce::String(plain(note)) + ", PITCH "
					+ pitchText() + ")");
			}
			{
				const auto [hidden, before, after] = pitchOn({Family::SyntaktAnalog, 0}, tune, 70.0f, "t01_m1");
				check(hidden && before == "F#4" && after == "F#4" && plain(tune) == 64 && plain(note) == 66,
					"analog KICK HARD, TUNE 70: TUNE hidden, PITCH F#4 (" + before + "); a click: TUNE 64, NOTE F#4 "
					"(TUNE " + juce::String(plain(tune)) + ", NOTE " + juce::String(plain(note)) + ", PITCH " + after
					+ ")");
			}
			machine->setValueNotifyingHost(machineWas);
			tune->setValueNotifyingHost(tuneWas);
			tune2->setValueNotifyingHost(tune2Was);
			note->setValueNotifyingHost(noteWas);
			editor.tick();
		}

		// COLOR: Sound's field and Overview's number open the ten colours; a colour lights its Track's key, names the
		// field and the number
		{
			click(editor, editor.trackPage().colourArea().getCentre());
			click(editor, editor.selectorItemArea(4).getCentre());
			check(processor.trackColour(0) == 4, "COLOR's fifth entry makes Track 1 GREEN, "
				+ juce::String(processor.trackColour(0)));
			for(int k = 1; k < 16; ++k)
				processor.setTrackColour(k, k % 10);
			editor.tick();
			snapshot(editor, _folder.getChildFile("sound-colours.png"));
			editor.showPage(Editor::Page::Seq);
			editor.showSeqTab(1);
			click(editor, editor.seqPage().overviewNumberArea(2).getCentre());
			snapshot(editor, _folder.getChildFile("seq-colour-selector.png"));
			click(editor, editor.selectorItemArea(6).getCentre());
			// LENGTH's list dropped from its field, closed by a click beside it (on the list open, LIVE is outside)
			click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::PatLength).getCentre());
			snapshot(editor, _folder.getChildFile("seq-length-selector.png"));
			click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Live).getCentre());
			check(processor.trackColour(2) == 6, "Overview's number 3, then the seventh entry: Track 3 BLUE, "
				+ juce::String(processor.trackColour(2)));
			snapshot(editor, _folder.getChildFile("seq-overview-colours.png"));
			for(int k = 0; k < 16; ++k)
				processor.setTrackColour(k, 0);
			editor.showSeqTab(0);
			editor.showPage(Editor::Page::Track);
			editor.tick();
		}
		editor.showMenu(true);
		snapshot(editor, _folder.getChildFile("menu.png"));
		{
			// SIZE's list in its place, closed by a click beside it
			click(editor, editor.menuSizeArea().getCentre());
			snapshot(editor, _folder.getChildFile("menu-size-selector.png"));
			// Where the Menu had TEMPO, its panel now empty there
			click(editor, (juce::Point<float>(ui::cx(18) + ui::Col + ui::PageDX, 178.2f + 6.3f + ui::PageDY) * 3.0f)
				.toInt());
		}
		editor.showMenu(false);
		editor.showPage(Editor::Page::Seq);
		snapshot(editor, _folder.getChildFile("seq.png"));
		// The step's NOTE and CONDITION lists in their fields' places, each closed by a click beside it
		click(editor, editor.seqPage().stepFieldArea(0).getCentre());
		snapshot(editor, _folder.getChildFile("seq-note-selector.png"));
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Live).getCentre());
		click(editor, editor.seqPage().stepFieldArea(2).getCentre());
		snapshot(editor, _folder.getChildFile("seq-condition-selector.png"));
		click(editor, editor.seqPage().seqButtonArea(SeqPage::SeqButton::Live).getCentre());
		// Seq's lanes after u.html's variant 2: empty lanes open + LOCK's menu; the menu lists every parameter that takes a
		// Lock, one with a lane greyed and inert, and a press beside it shuts it; past five lanes LANES turns the page; a
		// lane's X asks again where it holds Locks, any other press disarms it
		{
			using SB = SeqPage::SeqButton;
			const auto index = [&](const juce::String& _id) { return processor.parameter(_id)->getParameterIndex(); };
			const auto locksOf = [&](const juce::String& _id)
			{
				int n = 0;
				const auto& p = processor.sequencer().pattern(processor.currentPattern());
				for(int s = 0; s < SeqSteps; ++s)
					for(int i = 0; p.locks(0, s) && i < p.step(0, s).lockCount; ++i)
						n += p.locks(0, s)[i].parameter == index(_id) ? 1 : 0;
				return n;
			};
			processor.editSequencer([](Sequencer& _s)
			{
				auto& p = _s.editPattern(_s.currentPattern());
				for(int s = 0; s < SeqSteps; ++s)
					while(p.step(0, s).lockCount)
						p.removeLock(0, s, p.locks(0, s)[0].parameter);
			});
			editor.tick();
			check(editor.seqPage().lockLanes() == 0 && !editor.seqPage().lockMenuOpen(),
				"Track 1 without a Lock: no lane");
			snapshot(editor, _folder.getChildFile("seq-empty-lanes.png"));
			click(editor, editor.seqPage().laneArea(1).getCentre());
			check(editor.seqPage().lockMenuOpen(), "a click on an empty lane opens + LOCK's menu");
			int listed = 0, expected = 0;
			const auto* machine = dynamic_cast<juce::AudioParameterChoice*>(processor.parameter("t01_machine"));
			const int used = machineParameters(processor.machines()[static_cast<size_t>(machine->getIndex())]);
			std::vector<juce::Rectangle<int>> areas;
			for(const auto& id : processor.trackIds(0))
			{
				// REPEAT GAP's two neither: the Processor plays no Lock of them
				if(id.endsWith("_machine") || id.endsWith("_output") || id.endsWith("_chokes") || id.endsWith("_gap_sync")
					|| id.endsWith("_gap_note"))
				{
					check(editor.seqPage().lockMenuArea(index(id)).isEmpty(), id + " is not in the menu");
					continue;
				}
				const auto suffix = id.substring(4);
				if(suffix.startsWithChar('m') && suffix.substring(1).containsOnly("0123456789")
					&& suffix.substring(1).getIntValue() > used)
					continue;
				++expected;
				const auto area = editor.seqPage().lockMenuArea(index(id));
				if(area.isEmpty())
					continue;
				++listed;
				for(const auto& other : areas)
					check(!area.intersects(other), id + "'s entry lies over another");
				areas.push_back(area);
			}
			// The samples, Locks of no parameter: the Sampler's SAMPLE, LAYER SAMPLE
			for(const uint16_t parameter : {SampleLock, SampleLayerLock})
				if(const auto area = editor.seqPage().lockMenuArea(parameter); !area.isEmpty())
				{
					for(const auto& other : areas)
						check(!area.intersects(other), "a sample's entry lies over another");
					areas.push_back(area);
				}
			check(!editor.seqPage().lockMenuArea(SampleLayerLock).isEmpty(), "+ LOCK lists LAYER SAMPLE");
			check(listed == expected && expected > 50, "the menu lists " + juce::String(listed) + " of the Track's "
				+ juce::String(expected) + " parameters that take a Lock, the sample layer's 14 among them, none over "
				"another");
			snapshot(editor, _folder.getChildFile("seq-lock-menu.png"));
			click(editor, editor.seqPage().lockMenuArea(index("t01_flt_res")).getCentre());
			check(editor.seqPage().lockLanes() == 1 && !editor.seqPage().lockMenuOpen(),
				"an entry adds its lane and shuts the menu");
			click(editor, editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
			check(editor.seqPage().lockMenuOpen() && editor.seqPage().lockMenuArea(index("t01_flt_res")).isEmpty(),
				"+ LOCK opens it again, "
				"RESO's entry greyed and inert");
			const float s = static_cast<float>(editor.getWidth()) / ui::UnitWidth;
			click(editor, {juce::roundToInt(470 * s), juce::roundToInt(236 * s)});
			check(!editor.seqPage().lockMenuOpen(), "a press beside the entries shuts it");
			for(const char* id : {"t01_flt_type", "t01_flt_freq", "t01_amp_decay", "t01_lfo1_depth", "t01_send_delay",
				"t01_drv1_amount"})
			{
				click(editor, editor.seqPage().seqButtonArea(SB::AddLock).getCentre());
				click(editor, editor.seqPage().lockMenuArea(index(id)).getCentre());
			}
			check(editor.seqPage().lockLanes() == 7 && editor.seqPage().lockScroll() == 6,
				"seven lanes, the page of the last added shown");
			click(editor, editor.seqPage().seqButtonArea(SB::Lanes).getCentre());
			check(editor.seqPage().lockScroll() == 0, "LANES turns back to lanes 1-3");

			// Locks to draw: RESO on trigs 5 and 9, 5 sliding to 9; the filter's TYPE on 9
			processor.editSequencer([&](Sequencer& _s)
			{
				auto& p = _s.editPattern(_s.currentPattern());
				for(const int t : {0, 4, 8, 12})
					p.setTrig(0, t, true);
				p.step(0, 4).slide = true;
				auto* res = processor.parameter("t01_flt_res");
				p.setLock(0, 4, static_cast<uint16_t>(index("t01_flt_res")), res->convertFrom0to1(0.85f));
				p.setLock(0, 8, static_cast<uint16_t>(index("t01_flt_res")), res->convertFrom0to1(0.2f));
				p.setLock(0, 8, static_cast<uint16_t>(index("t01_flt_type")), 2);
			});
			editor.tick();
			snapshot(editor, _folder.getChildFile("seq-lanes.png"));
			click(editor, editor.seqPage().seqButtonArea(SB::Lanes).getCentre());
			snapshot(editor, _folder.getChildFile("seq-lanes-p2.png"));
			click(editor, editor.seqPage().seqButtonArea(SB::Lanes).getCentre());
			click(editor, editor.seqPage().seqButtonArea(SB::Lanes).getCentre());

			// RESO's lane, first: its X asks again; another press disarms; the X twice takes its two Locks off
			check(locksOf("t01_flt_res") == 2, "RESO holds 2 Locks");
			click(editor, editor.seqPage().laneDeleteArea(0).getCentre());
			snapshot(editor, _folder.getChildFile("seq-delete-armed.png"));
			check(locksOf("t01_flt_res") == 2 && editor.seqPage().lockLanes() == 7,
				"a first click on RESO's X keeps its Locks");
			click(editor, {juce::roundToInt(20 * s), juce::roundToInt(75 * s)});	// on the screen, nothing there
			click(editor, editor.seqPage().laneDeleteArea(0).getCentre());
			check(locksOf("t01_flt_res") == 2, "a press elsewhere disarms it: the next click asks again");
			click(editor, editor.seqPage().laneDeleteArea(0).getCentre());
			check(locksOf("t01_flt_res") == 0 && editor.seqPage().lockLanes() == 6,
				"the second click in a row takes RESO's Locks "
				"and its lane off");
			// The rest: a lane without a Lock goes at one click
			for(int guard = 0; editor.seqPage().lockLanes() > 0 && guard < 20; ++guard)
				click(editor, editor.seqPage().laneDeleteArea(0).getCentre());
			check(editor.seqPage().lockLanes() == 0, "every lane taken off");
		}
		// Ticket 17: Overview's rows take a click as a trig; Patterns shows the chain
		{
			processor.editSequencer([](Sequencer& _s)
			{
				for(int t = 0; t < 6; ++t)
					for(int i = t % 3; i < 16; i += 3 + t)
						_s.editPattern(_s.currentPattern()).setTrig(t, i, true, 60 + 10 * t);
				_s.editPattern(_s.currentPattern()).trackLength[2] = 12;
				_s.editPattern(5).setTrig(0, 0, true);
				_s.setChain({{0, 2, false}, {5, 1, true}});
				_s.setMute(4, true);
			});
			editor.showSeqTab(1);
			const int pattern = processor.currentPattern();
			const bool before = processor.sequencer().pattern(pattern).step(7, 3).trig;
			click(editor, editor.seqPage().overviewStepArea(7, 3).getCentre());
			check(processor.sequencer().pattern(pattern).step(7, 3).trig != before,
				"a click on tracks' row 8 toggles step 4");
			snapshot(editor, _folder.getChildFile("seq-overview.png"));
			editor.showSeqTab(2);
			snapshot(editor, _folder.getChildFile("seq-patterns.png"));
			// Ticket 04: a click chooses a pattern, "+" adds it to the chain; a cell dragged onto an entry goes before
			// it; an entry dragged onto another moves there, dragged out of the chain it leaves; REQUEST asks for the
			// pattern chosen; EMPTY empties the chain
			{
				using PB = SeqPage::PatternButton;
				const auto chain = [&]
				{
					std::vector<int> c;
					const auto& s = processor.sequencer();
					for(int i = 0; i < s.chainLength(); ++i)
						c.push_back(s.chainEntry(i).pattern);
					return c;
				};
				const auto across = [&](const juce::Rectangle<int> _from, const juce::Rectangle<int> _to)
				{
					drag(editor, _from.getCentre(), _to.getCentre() - _from.getCentre());
					editor.tick();
				};
				click(editor, editor.seqPage().patternCellArea(18).getCentre());
				check(editor.seqPage().patternChosen() == 18, "a click on B03 chooses it");
				click(editor, editor.seqPage().patternButtonArea(PB::Add).getCentre());
				check(chain() == std::vector<int>{0, 5, 18}, "+ adds B03 at the chain's end");
				across(editor.seqPage().patternCellArea(33), editor.seqPage().chainEntryArea(1));
				check(chain() == std::vector<int>{0, 33, 5, 18}, "C02 dragged onto the second entry goes before it");
				across(editor.seqPage().chainEntryArea(3), editor.seqPage().chainEntryArea(0));
				check(chain() == std::vector<int>{18, 0, 33, 5}, "the fourth entry dragged onto the first moves there");
				snapshot(editor, _folder.getChildFile("seq-patterns-chain.png"));
				drag(editor, editor.seqPage().chainEntryArea(1).getCentre(), {0, -200});
				editor.tick();
				check(chain() == std::vector<int>{18, 33, 5}, "an entry dragged out of the chain leaves it");
				auto* asked = processor.parameter("pattern");
				const float askedWas = asked->getValue();
				click(editor, editor.seqPage().patternButtonArea(PB::Request).getCentre());
				check(juce::roundToInt(asked->convertFrom0to1(asked->getValue())) == 19, "REQUEST asks for B03");
				asked->setValueNotifyingHost(askedWas);
				click(editor, editor.seqPage().patternButtonArea(PB::Empty).getCentre());
				check(chain().empty(), "EMPTY empties the chain");
			}
			editor.showSeqTab(0);
		}
		stepGestures(editor, processor);
		editor.showPage(Editor::Page::Master);
		snapshot(editor, _folder.getChildFile("master.png"));
		// Ticket 12: the compressor and drive's detail, opened by a click on the compressor's title, closed by its
		// back link
		click(editor, (juce::Point<float>(ui::sx(740) + ui::PageDX, ui::sy(64) + ui::PageDY) * 3.0f).toInt());
		check(editor.masterPage().detail(), "Master: a click on the compressor's title opens the detail");
		snapshot(editor, _folder.getChildFile("master-detail.png"));
		click(editor, (juce::Point<float>(ui::sx(290) + ui::PageDX, ui::sy(26) + ui::PageDY) * 3.0f).toInt());
		check(!editor.masterPage().detail(), "Master: its back link closes it");
		{
			// Ticket 32: the Master at its widest values, every label at its longest
			std::vector<std::pair<juce::String, float>> kept;
			const auto put = [&](const juce::String& _id, const float _value)
			{
				auto* p = processor.parameter(_id);
				kept.emplace_back(_id, p->getValue());
				p->setValueNotifyingHost(_value);
			};
			for(const char* id : {"master_on", "master_threshold", "master_makeup", "master_drive", "master_filter"})
				put(id, std::strcmp(id, "master_threshold") == 0 ? 0.0f : 1.0f);
			put("master_ratio", 0);
			for(const char* id : {"delay_output", "reverb_output", "chorus_output", "phaser_output"})
				put(id, 1);
			for(int t = 0; t < 16; ++t)
				put(juce::String::formatted("t%02d_output", t + 1), 1);
			snapshot(editor, _folder.getChildFile("master-widest.png"));
			// Ticket 03: DRIVE on ANALOG ≈, at 127: its model on MASTER's title line, its gain in dB
			put("master_drive_model", 1);
			snapshot(editor, _folder.getChildFile("master-analog.png"));
			auto* drive = processor.parameter("master_drive");
			const auto text = drive->getText(drive->getValue(), 32);
			check(text == "+30.0 dB" && processor.parameter("master_drive_model")->getCurrentValueAsText()
				== juce::String::fromUTF8("Analog \xE2\x89\x88"), "Master DRIVE on ANALOG: 127 reads \"" + text + "\"");
			for(const auto& [id, value] : kept)
				processor.parameter(id)->setValueNotifyingHost(value);
		}
		editor.showPage(Editor::Page::Fx);
		snapshot(editor, _folder.getChildFile("fx.png"));
		for(int e = 0; e < 4; ++e)
		{
			editor.showFx(e);
			const char* names[]{"delay", "reverb", "chorus", "phaser"};
			snapshot(editor, _folder.getChildFile(juce::String("fx-") + names[e] + ".png"));
		}
		{
			// Bucket Brigade's X-Over
			auto* chorusType = processor.parameter("chorus_type");
			chorusType->setValueNotifyingHost(chorusType->convertTo0to1(3.0f));
			editor.showFx(2);
			snapshot(editor, _folder.getChildFile("fx-bucket-brigade.png"));
			chorusType->setValueNotifyingHost(0.0f);
			editor.tick();
		}
		editor.showFx(-1);
		editor.showPage(Editor::Page::Kits);
		snapshot(editor, _folder.getChildFile("kits.png"));
		editor.showKits(2);
		snapshot(editor, _folder.getChildFile("kits-slot.png"));
		editor.showKits(-1);
		editor.showPage(Editor::Page::Browse);
		snapshot(editor, _folder.getChildFile("browse.png"));
		// Ticket 27's names: nothing drawn on Browse's five lists, the LOCKER's segments and the Menu names a brand, and
		// the Menu holds WINDOW and AUDIO alone
		{
			juce::StringArray drawn;
			ui::Painter::drawnTexts = &drawn;
			const auto draw = [&]
			{
				editor.tick();
				editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.0f);
			};
			for(int tree = 0; tree < 5; ++tree)
			{
				click(editor, editor.browsePage().treeArea(tree).getCentre());
				draw();
				for(int s = 1; tree == 2 && s < editor.browsePage().segments(); ++s)
				{
					click(editor, editor.browsePage().segmentArea(s).getCentre());
					draw();
				}
			}
			const int browseTexts = drawn.size();
			editor.showMenu(true);
			draw();
			editor.showMenu(false);
			ui::Painter::drawnTexts = nullptr;
			juce::StringArray menu;
			for(int i = browseTexts; i < drawn.size(); ++i)
				menu.add(drawn[i]);
			juce::StringArray branded;
			for(const auto& t : drawn)
			{
				const auto words = juce::StringArray::fromTokens(t.toUpperCase(), " ,.:;()/-", "");
				if(t.containsIgnoreCase("ELEKTRON") || t.containsIgnoreCase("MACHINEDRUM") || words.contains("UW"))
					branded.addIfNotAlreadyThere(t);
			}
			check(branded.isEmpty() && drawn.contains("locker") && drawn.contains("add folder")
				&& drawn.contains("import pack"), "Browse and the Menu: " + juce::String(drawn.size())
				+ " texts drawn, none names a brand" + (branded.isEmpty() ? juce::String() : ": " + branded.joinIntoString(" | ")));
			check(menu.contains("window") && menu.contains("audio") && !menu.contains("ELEKTRON CONTENT", true)
				&& !menu.contains("IMPORT MY CONTENT", true), "the Menu: window and audio, no ELEKTRON CONTENT block");
		}
		// Ticket 27: the names the list, the host and the editor show
		machineNames(processor);
		hostNames(processor);
		editorNames(editor, processor);
		editor.showPage(Editor::Page::Seq);
		snapshot(editor, _folder.getChildFile("seq-lock-names.png"));
		{
			// The names to look at: a sample player's, a long-named Track's third page, LFO 1 on Machine 1; a machine's card
			auto* machine = processor.parameter("t01_machine");
			auto* target = processor.parameter("t01_lfo1_target");
			const float was = machine->getValue(), targetWas = target->getValue();
			const auto& list = processor.machines();
			const auto put = [&](const Machine& _m)
			{
				const auto at = std::find(list.begin(), list.end(), _m) - list.begin();
				machine->setValueNotifyingHost(machine->convertTo0to1(static_cast<float>(at)));
				editor.tick();
			};
			target->setValueNotifyingHost(target->convertTo0to1(static_cast<float>(LfoTarget::Machine1)));
			editor.showPage(Editor::Page::Track);
			put({Family::Machinedrum, 48});
			snapshot(editor, _folder.getChildFile("sound-names-lofi-kick.png"));
			put({Family::OpenDrum, 3});
			editor.showMachinePage(2);
			snapshot(editor, _folder.getChildFile("sound-names-va-hihat-p3.png"));
			editor.showMachinePage(0);
			put({Family::Syntakt, 6});
			snapshot(editor, _folder.getChildFile("sound-names-toy-synth.png"));
			editor.showPage(Editor::Page::Browse);
			editor.showBrowseLibrary(3);
			snapshot(editor, _folder.getChildFile("browse-machine.png"));
			{
				// Ticket 35: every machine has a type (OTHER only for those named so), the type's segment, the family's
				// and the source's chips filter the list, together
				const auto& list = processor.machines();
				const std::set<juce::String> others{"OFF", "SILENCE", "NOISE", "IMPULSE", "DUO SAMPLE", "SAMPLER", "HYPER FM",
					"NOISE GEN"};
				int untyped = 0;
				for(const auto& m : list)
					if(names::type(m) == names::Type::Other && !others.count(names::machine(m)))
					{
						++untyped;
						std::printf("  no type: %s\n", names::machine(m));
					}
				check(untyped == 0, "every machine has its type");
				click(editor, editor.browsePage().segmentArea(1 + static_cast<int>(names::Type::Kick)).getCentre());
				auto shown = editor.browsePage().machinesListed();
				bool kicks = !shown.empty();
				for(const int i : shown)
					kicks = kicks && names::type(list[static_cast<size_t>(i)]) == names::Type::Kick;
				check(kicks, "KICK lists " + juce::String(static_cast<int>(shown.size())) + " machines, all kicks");
				click(editor, editor.browsePage().machineSourceArea(2).getCentre());
				shown = editor.browsePage().machinesListed();
				check(shown.size() == 1 && juce::String(names::machine(list[static_cast<size_t>(shown[0])])) == "LOFI KICK",
					"KICK and SAMPLES list LOFI KICK alone");
				snapshot(editor, _folder.getChildFile("browse-machine-filters.png"));
				click(editor, editor.browsePage().machineSourceArea(0).getCentre());
				click(editor, editor.browsePage().segmentArea(0).getCentre());
				int analog = -1;
				for(int c = 1; c < 16 && analog < 0; ++c)
				{
					click(editor, editor.browsePage().familyArea().getCentre());
					editor.tick();
					click(editor, editor.selectorItemArea(c).getCentre());
					editor.tick();
					const auto f = editor.browsePage().machinesListed();
					if(!f.empty() && juce::String(names::family(list[static_cast<size_t>(f[0])])) == "ANALOG")
						analog = static_cast<int>(f.size());
				}
				check(analog == SyntaktAnalogMachines, "the ANALOG chip lists its " + juce::String(analog) + " machines");
				click(editor, editor.browsePage().treeArea(3).getCentre());
				check(editor.browsePage().machinesListed().size() == list.size(), "MACHINES again lists them all");
				// Ticket 07 of the redesign: TYPE's title sorts the rows by type, a second click the other way; a row
				// opens its machine's detail
				const auto typeOf = [&](const int _i)
				{
					const auto& m = list[static_cast<size_t>(_i)];
					return m.family == Family::Off ? juce::String() : juce::String(names::typeName(names::type(m)))
						.toLowerCase();
				};
				const auto sorted = [&](const int _way)
				{
					const auto order = editor.browsePage().order();
					bool in = order.size() == list.size();
					for(size_t i = 1; in && i < order.size(); ++i)
						in = typeOf(order[i - 1]).compareNatural(typeOf(order[i])) * _way <= 0;
					return in;
				};
				click(editor, editor.browsePage().sortArea(1).getCentre());
				editor.tick();
				const bool up = sorted(1);
				snapshot(editor, _folder.getChildFile("browse-machines-sorted.png"));
				click(editor, editor.browsePage().sortArea(1).getCentre());
				editor.tick();
				check(up && sorted(-1), "TYPE sorts the machines by type, a second click the other way");
				const int first = editor.browsePage().order()[0];
				click(editor, editor.browsePage().rowArea(0).getCentre());
				check(editor.browsePage().chosen() && editor.browsePage().item() == first,
					"a row chooses its machine, the band shows it");
				snapshot(editor, _folder.getChildFile("browse-machine-detail.png"));
				editor.tick();

				// Ticket 08 of the redesign: each machine's Hit rendered apart, the rows shown first, drawn on its row;
				// its play triangle plays it. The audio block's time while nothing renders, then while the machines do
				const auto blockTime = [&](const bool _rendering, double& _worst)
				{
					processor.setRateAndBufferSizeDetails(44100, 256);
					processor.prepareToPlay(44100, 256);
					juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
					juce::MidiBuffer midi;
					double total = 0;
					_worst = 0;
					for(int i = 0; i < 400; ++i)
					{
						// A Hit every eight blocks, the Tracks in turn
						midi.clear();
						if(i % 8 == 0)
							midi.addEvent(juce::MidiMessage::noteOn(1, 36 + (i / 8) % 16,
								static_cast<juce::uint8>(100)), 0);
						if(_rendering)
							editor.tick();
						const double t0 = juce::Time::getMillisecondCounterHiRes();
						processor.processBlock(buffer, midi);
						const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
						total += ms;
						_worst = std::max(_worst, ms);
					}
					return total / 400;
				};
				double quietWorst = 0, renderingWorst = 0;
				const double quiet = blockTime(false, quietWorst);
				const double rendering = blockTime(true, renderingWorst);
				std::printf("  an audio block of 256: %.3f ms on average, %.3f the worst; while the machines render "
					"%.3f, %.3f (5.805 ms of sound)\n", quiet, quietWorst, rendering, renderingWorst);
				const auto order = editor.browsePage().order();
				const auto drawn = [&]
				{
					int n = 0;
					for(int r = 0; r < 4; ++r)
						n += processor.machinePreview(order[static_cast<size_t>(r)]) ? 1 : 0;
					return n;
				};
				const auto until = juce::Time::getMillisecondCounter() + 60000;
				while(drawn() < 4 && juce::Time::getMillisecondCounter() < until)
				{
					editor.tick();
					juce::Thread::sleep(5);
				}
				check(drawn() >= 3 && rendering < 5.805, "the first rows' machines rendered apart ("
					+ juce::String(drawn()) + " of 4), the audio block " + juce::String(rendering, 3)
						+ " ms meanwhile");
				snapshot(editor, _folder.getChildFile("browse-machines-drawn.png"));
				int row = 0;
				const auto heard = [&](const int _row)
				{
					const auto* m = processor.machinePreview(order[static_cast<size_t>(_row)]);
					return m && !m->pcm.empty();
				};
				while(row < 3 && !heard(row))
					++row;
				click(editor, editor.browsePage().playArea(row).getCentre());
				const auto* sound = processor.machinePreview(order[static_cast<size_t>(row)]);
				check(sound && processor.auditioned()
					&& processor.auditioned()->pcm.size() == sound->pcm.size(), "a machine's play plays its Hit");
				click(editor, editor.browsePage().rowArea(row).getCentre());
				snapshot(editor, _folder.getChildFile("browse-machine-sound.png"));
				editor.tick();
			}
			machine->setValueNotifyingHost(was);
			target->setValueNotifyingHost(targetWas);
		}
		// A frame with nothing new repaints nothing, on every page; the CPU's readout is what processBlock measured
		for(const auto page : {Editor::Page::Track, Editor::Page::Seq, Editor::Page::Master, Editor::Page::Fx,
			Editor::Page::Kits, Editor::Page::Browse, Editor::Page::Pattern})
		{
			editor.showPage(page);
			editor.tick();
			editor.tick();
			check(editor.repainted() == 0, "page " + juce::String(static_cast<int>(page)) + ": a frame with nothing new "
				"repaints nothing (" + juce::String(editor.repainted()) + " areas)");
		}
		{
			editor.showPage(Editor::Page::Track);
			// As a host does: the rate first, which getSampleRate gives the measure
			processor.setRateAndBufferSizeDetails(44100, 256);
			processor.prepareToPlay(44100, 256);
			juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), 256);
			juce::MidiBuffer midi;
			for(int i = 0; i < 400; ++i)
				processor.processBlock(buffer, midi);
			const float load = processor.cpuLoad();
			check(load > 0 && load < 1, "the CPU readout: " + juce::String(100 * load, 2) + " % of the block's time");
			editor.tick();
			editor.tick();
			check(editor.repainted() == 0, "a frame with the load unchanged in whole percent repaints nothing");
		}
		// What a full repaint of Sound and of Seq costs at 1920: printed, to compare before and after a layout's
		// change. Drawn into a software image, as a window's paint is: JUCE 9's native (Direct2D) image adds the
		// picture's read-back, which no window pays (without the plates about 270 ms a frame, while a window on the
		// desktop repainted the same pages at the display's rate: ticket 01 of .scratch/lockstep-v25)
		for(const auto page : {Editor::Page::Track, Editor::Page::Seq})
		{
			editor.showPage(page);
			editor.tick();
			const int frames = 40;
			const double start = juce::Time::getMillisecondCounterHiRes();
			for(int i = 0; i < frames; ++i)
				memorySnapshot(editor, editor.getLocalBounds());
			std::printf("frame cost, %s: %.2f ms a full repaint\n", page == Editor::Page::Track ? "Sound" : "Seq",
				(juce::Time::getMillisecondCounterHiRes() - start) / frames);
		}
		// Browse's wheel repaints its rows alone: nothing outside them changes, and the rows drawn alone are what the
		// whole window draws there (the texts outside a paint's clip are skipped), but for a path's antialiased edge,
		// a level off at most in a channel: drawn from another origin, its coverage rounds otherwise (since the screen
		// went 8 mm lower, ticket 01 of .scratch/lockstep-v25, a machine's line on its row differs so in 9 pixels).
		// Outside the rows the same level: once a machine has been auditioned its drawings' column is a region of its
		// own, which a scroll's frame leaves out, and an edge crossing that column's sides rounds otherwise (ticket 02:
		// 11 pixels, at x 290 and 434 on the rules and the Track panes)
		{
			const auto near = [](const juce::Colour _a, const juce::Colour _b)
			{
				return std::abs(_a.getRed() - _b.getRed()) <= 1 && std::abs(_a.getGreen() - _b.getGreen()) <= 1
					&& std::abs(_a.getBlue() - _b.getBlue()) <= 1 && _a.getAlpha() == _b.getAlpha();
			};
			editor.showPage(Editor::Page::Browse);
			editor.showBrowseLibrary(3);
			editor.tick();
			const auto whole = [&editor] { return memorySnapshot(editor, editor.getLocalBounds()); };
			const auto before = whole();
			juce::MouseWheelDetails wheel{};
			wheel.deltaY = -1.0f;
			editor.mouseWheelMove(mouse(editor, editor.browsePage().rowsArea().getCentre(),
				editor.browsePage().rowsArea().getCentre()), wheel);
			editor.tick();
			const auto after = whole();
			const auto rows = editor.browsePage().rowsArea();
			const auto alone = memorySnapshot(editor, rows);
			int outside = 0, differs = 0, inside = 0;
			for(int y = 0; y < after.getHeight(); ++y)
				for(int x = 0; x < after.getWidth(); ++x)
				{
					if(rows.contains(x, y))
					{
						if(!near(after.getPixelAt(x, y), alone.getPixelAt(x - rows.getX(), y - rows.getY())))
							++differs;
						inside += before.getPixelAt(x, y) != after.getPixelAt(x, y) ? 1 : 0;
					}
					else if(!near(before.getPixelAt(x, y), after.getPixelAt(x, y)))
						++outside;
				}
			check(inside > 0 && outside == 0 && differs == 0, "Browse: a wheel's step changes the rows ("
				+ juce::String(inside) + " pixels) and nothing outside them (" + juce::String(outside)
				+ "); the rows drawn alone as the whole window draws them (" + juce::String(differs) + " differ)");
			wheel.deltaY = 1.0f;
			editor.mouseWheelMove(mouse(editor, editor.browsePage().rowsArea().getCentre(),
				editor.browsePage().rowsArea().getCentre()), wheel);
		}
		editor.showPage(Editor::Page::Track);
		editor.setSize(Editor::SmallWidth, Editor::SmallHeight);
		snapshot(editor, _folder.getChildFile("sound-1280.png"));
		editor.showPage(Editor::Page::Seq);
		snapshot(editor, _folder.getChildFile("seq-1280.png"));
		{
			// The tracks: a double click on a trig of another Track puts back the trig its first click took off, with
			// its velocity, and opens the step in that Track's Detail (the Track shown changing lays the page out
			// again under the double click)
			const int t = (editor.track() + 3) % 16;
			const int pattern = processor.currentPattern();
			processor.editSequencer([&](Sequencer& _s) { _s.editPattern(pattern).setTrig(t, 2, true, 77); });
			editor.showSeqTab(1);
			doubleClick(editor, editor.seqPage().overviewStepArea(t, 2).getCentre());
			editor.tick();
			const auto& s = processor.sequencer().pattern(pattern).step(t, 2);
			check(s.trig && s.velocity == 77 && editor.track() == t && editor.seqPage().tab() == 0,
				"a double click on a trig of Track " + juce::String(t + 1) + " puts it back and opens its Detail");
		}
	}
}

int main(const int _argc, char** _argv)
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	// A data folder of the test's own, empty: the Kits' Bank is written there, never in the user's
	const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("edDrumsEditorTestData");
	root.deleteRecursively();
	_putenv_s("GEARMULATOR_DATA_ROOT", root.getFullPathName().toRawUTF8());
	// A new instance blank, its Bank empty: the factory start has its own test in edDrumsProcessorTest
	_putenv_s("ED_DRUMS_BLANK_START", "1");
	const juce::ScopedJuceInitialiser_GUI juce;
	const auto folder = _argc > 1 ? juce::File(juce::String::fromUTF8(_argv[1]))
		: juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("edDrumsEditor");
	run(folder);
	reachable();
	masterReduction();
	topBar();
	paintsByFrame();
	resizing();
	std::printf("%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
	return g_failures == 0 ? 0 : 1;
}
