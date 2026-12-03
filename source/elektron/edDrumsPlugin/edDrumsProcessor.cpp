#include "edDrumsProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <utility>
#include <variant>

#include <juce_audio_formats/juce_audio_formats.h>

#include "FactoryAssets.h"
#include "edDrumsEditor.h"
#include "edDrumsNames.h"
#include "edDrumsRate.h"
#include "edDrumsSampleFiles.h"
#include "mdProtocol/mdmachines.h"
#include "sophieMachine.h"

namespace elektron::drums
{
	namespace
	{
		constexpr int FirstNote = 36;	// notes 36-51: Tracks 1-16
		constexpr int DefaultLevel = 100, DefaultNote = 60, Centre = 64;

		// 7: the Sampler's GRAIN in thirds (takeGrain). 8: the CLEAN grain's SLICE no longer ONESHOT
		// (takeSliceMode), the Tracks' slices
		constexpr int StateVersion = 8;
		// The compressed state's header (getStateInformation): "LKSZ", the container's format, the XML's size in bytes
		constexpr int StateMagic = 0x5a534b4c;
		constexpr int StateFormat = 1;

		// The Machinedrum's input, control, MIDI and RAM machines are not the instrument's, and since state version 5 nor
		// are its ROM machines: the factory bank's samples play on the Sampler (ticket 27)
		bool offered(const md::machines::Machine& _m, const bool _roms)
		{
			const auto* family = md::machines::familyOf(md::MachineModel::Machinedrum, _m.id);
			return !family || (family->name != "INP" && family->name != "CTR" && family->name != "MID" && family->name != "RAM"
				&& (_roms || family->name != "ROM"));
		}

		// The lists Machine's choice was stored in: before state version 4 and Kit version 2, the Machinedrum's that
		// played; until state version 5 and Kit version 3, with ROM-01 to -32; the list now
		enum class ListOf { Before4, Before5, Now };

		// Machine's choices: Off, the Syntakt's, the Machinedrum's, the Sampler, OPEN DRUM's, then SOPHIE
		std::vector<Machine> machineList(const ListOf _of = ListOf::Now)
		{
			std::vector<Machine> list{Machine{}};
			for(int id = 0; id < SyntaktMachines; ++id)
				list.push_back({Family::Syntakt, static_cast<uint8_t>(id)});
			for(const auto& m : md::machines::machines(md::MachineModel::Machinedrum))
			{
				const Machine machine{Family::Machinedrum, static_cast<uint8_t>(m.id)};
				if(m.id < 256 && playable(machine) && (_of == ListOf::Before4 || offered(m, _of == ListOf::Before5)))
					list.push_back(machine);
			}
			// Where ROM-33 stood: ROM-33 to -48, the Sampler's entries now, were the list's last 16
			list.push_back(Sampler);
			if(_of == ListOf::Before4)
				return list;
			for(int id = 0; id < OpenDrumMachines; ++id)
				list.push_back({Family::OpenDrum, static_cast<uint8_t>(id)});
			// Last, so that no choice before it moves
			for(int id = 0; id < SophieMachines; ++id)
				list.push_back({Family::Sophie, static_cast<uint8_t>(id)});
			// The analog machines after it, appended for the same reason
			for(int id = 0; id < SyntaktAnalogMachines; ++id)
				list.push_back({Family::SyntaktAnalog, static_cast<uint8_t>(id)});
			// The Rytm's own analog machines after them, appended for the same reason
			for(int id = 0; id < RytmAnalogMachines; ++id)
				list.push_back({Family::RytmAnalog, static_cast<uint8_t>(id)});
			// FM DRUMS's after them, appended for the same reason
			for(int id = 0; id < FmDrumsMachines; ++id)
				list.push_back({Family::FmDrums, static_cast<uint8_t>(id)});
			return list;
		}

		// The machine a state of _version (a Kit's if not _state) stored as _stored: before version 3 ROM-33 to -48
		// followed the Sampler, which plays them; Off for a choice its list lacks
		Machine storedMachine(const int _stored, const int _version, const bool _state)
		{
			static const auto before4 = machineList(ListOf::Before4), before5 = machineList(ListOf::Before5),
				now = machineList(ListOf::Now);
			const auto& old = (_state ? _version >= 5 : _version >= 3) ? now
				: (_state ? _version >= 4 : _version >= 2) ? before5 : before4;
			const int sampler = static_cast<int>(before4.size()) - 1;
			const int stored = _state && _version < 3 ? std::min(_stored, sampler) : _stored;
			return stored < 0 || stored >= static_cast<int>(old.size()) ? Machine{} : old[static_cast<size_t>(stored)];
		}

		// ROM-n's slot of the factory bank, 1 to 32, for ROM-01 to -32; 0 for any other machine
		int romSlot(const Machine& _machine)
		{
			return _machine.family == Family::Machinedrum && _machine.id >= 128 && _machine.id < 128 + FactorySlots
				? _machine.id - 127 : 0;
		}

		// The choice _list gives the machine a state of _version (a Kit's if not _state) stored as _stored: a ROM machine
		// the Sampler, which plays its sample (Processor::takeRoms); a machine no longer offered Off
		int choiceOf(const std::vector<Machine>& _list, const int _stored, const int _version, const bool _state)
		{
			if(_state ? _version >= StateVersion : _version >= KitBank::Version)
				return _stored;
			const Machine stored = storedMachine(_stored, _version, _state);
			const auto found = std::find(_list.begin(), _list.end(), romSlot(stored) ? Sampler : stored);
			return found == _list.end() ? 0 : static_cast<int>(found - _list.begin());
		}

		// A Track's reference to a factory sample (Sample::factory), where m_sampleRefs keeps a Library file's
		// fingerprint: the slot it names, 0 for none
		constexpr const char* FactoryRef = "factory:";
		// A slot of the factory bank, 1 to FactorySlots; 0, no sample, for any other number
		int factorySlot(const int _slot)
		{
			return _slot >= 1 && _slot <= FactorySlots ? _slot : 0;
		}
		int factorySlotOf(const juce::String& _ref)
		{
			return _ref.startsWith(FactoryRef) ? factorySlot(_ref.substring(8).getIntValue()) : 0;
		}
		juce::String factoryRef(const int _slot)
		{
			return FactoryRef + juce::String(_slot);
		}

		// The sample elements of a state or Kit by sample slot (Processor::writeSound): a Track's "sample", then its
		// layer's "layerSample"; nullptr where it holds none
		std::array<const juce::XmlElement*, Processor::SampleSlots> sampleElements(const juce::XmlElement& _xml)
		{
			std::array<const juce::XmlElement*, Processor::SampleSlots> elements{};
			for(const auto layer : {false, true})
				for(const auto* element : _xml.getChildWithTagNameIterator(layer ? "layerSample" : "sample"))
					if(const int t = element->getIntAttribute("track", -1); t >= 0 && t < Tracks)
						elements[static_cast<size_t>(layer ? Processor::layerSlot(t) : t)] = element;
			return elements;
		}

		// Ticket 27's house name (edDrumsNames.h); a machine without one, by its id alone, no code of an old machine
		juce::String machineName(const Machine& _machine)
		{
			if(const char* name = names::machine(_machine))
				return name;
			return "MACHINE " + juce::String(_machine.id);
		}

		// Tracks 1-8 start on the Syntakt's machines, which need nothing, Track 9 on TRX-CL for SP TWINSHOT, which
		// needs its samples, the others on the Machinedrum's TRX, which play without an image what they can
		int defaultMachine(const std::vector<Machine>& _list, const int _track)
		{
			const Machine machine = _track == SyntaktTwinshot ? Machine{Family::Machinedrum, 26}
				: _track < SyntaktMachines ? Machine{Family::Syntakt, static_cast<uint8_t>(_track)}
				: Machine{Family::Machinedrum, static_cast<uint8_t>(16 + _track - SyntaktMachines)};
			return static_cast<int>(std::find(_list.begin(), _list.end(), machine) - _list.begin());
		}

		// A parameter that sets its bit of a dirty word as its value is set, notified or not, on whatever thread sets
		// it: what reads it knows to read it again (Processor::syncSound)
		struct Marking
		{
			virtual ~Marking() = default;
		};

		template<typename Parameter, typename Value>
		class Marked final : public Parameter, public Marking
		{
		public:
			template<typename... Args>
			Marked(std::atomic<uint32_t>& _dirty, const uint32_t _bit, Args&&... _args)
				: Parameter(std::forward<Args>(_args)...), m_dirty(_dirty), m_bit(_bit)
			{
			}

		private:
			void valueChanged(Value) override { m_dirty.fetch_or(m_bit, std::memory_order_release); }
			std::atomic<uint32_t>& m_dirty;
			const uint32_t m_bit;
		};
		using MarkedInt = Marked<juce::AudioParameterInt, int>;
		using MarkedChoice = Marked<juce::AudioParameterChoice, int>;
		using MarkedFloat = Marked<juce::AudioParameterFloat, float>;
		using MarkedBool = Marked<juce::AudioParameterBool, bool>;

		bool marks(const juce::AudioProcessorParameter* _p) { return dynamic_cast<const Marking*>(_p) != nullptr; }

		void setQuietly(juce::RangedAudioParameter& _parameter, const float _value)
		{
			static_cast<juce::AudioProcessorParameter&>(_parameter).setValue(_parameter.convertTo0to1(_value));
		}

		// What tells two samples apart, for the audio thread to give the engine a Kit's only where it changes one: 0 for
		// none (FNV-1a of the name, the rate and the values)
		uint64_t sampleHash(const Sample* _sample)
		{
			if(!_sample)
				return 0;
			uint64_t h = 14695981039346656037ull;
			const auto add = [&h](const void* _data, const size_t _size)
			{
				for(size_t i = 0; i < _size; ++i)
					h = (h ^ static_cast<const uint8_t*>(_data)[i]) * 1099511628211ull;
			};
			add(&_sample->factory, sizeof(_sample->factory));	// read where the bank holds it, not from its slot
			add(_sample->name.data(), _sample->name.size());
			add(&_sample->rate, sizeof(_sample->rate));
			add(_sample->pcm.data(), _sample->pcm.size() * sizeof(int16_t));
			return h | 1;
		}

		// ---- the state's patterns: only what differs from a new Pattern's ----

		bool isDefault(const Step& _s)
		{
			const Step d;
			return _s.trig == d.trig && _s.accent == d.accent && _s.slide == d.slide && _s.velocity == d.velocity
				&& _s.note == d.note && _s.gate == d.gate && _s.timing == d.timing && _s.ratchets == d.ratchets && _s.ratchetRate == d.ratchetRate
				&& _s.ratchetVelocity == d.ratchetVelocity && _s.condition.kind == d.condition.kind
				&& _s.condition.a == d.condition.a && _s.condition.b == d.condition.b && _s.lockCount == 0;
		}

		// A float as text that reads back the same float
		juce::String exact(const float _v)
		{
			char text[32];
			std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(_v));
			return text;
		}

		// The pattern as an element, nullptr for one as new
		std::unique_ptr<juce::XmlElement> patternXml(const Pattern& _p, const int _index)
		{
			const Pattern blank;
			auto xml = std::make_unique<juce::XmlElement>("pattern");
			bool used = _p.masterLength != blank.masterLength || _p.swing != blank.swing
				|| _p.trackLength != blank.trackLength || _p.trackScale != blank.trackScale || _p.kit != blank.kit;
			juce::StringArray lengths, scales;
			for(int t = 0; t < SeqTracks; ++t)
			{
				lengths.add(juce::String(_p.trackLength[static_cast<size_t>(t)]));
				scales.add(juce::String(static_cast<int>(_p.trackScale[static_cast<size_t>(t)])));
				for(int i = 0; i < SeqSteps; ++i)
				{
					const Step& s = _p.step(t, i);
					if(isDefault(s))
						continue;
					used = true;
					auto* step = xml->createNewChildElement("step");
					step->setAttribute("track", t);
					step->setAttribute("index", i);
					step->setAttribute("trig", s.trig ? 1 : 0);
					step->setAttribute("accent", s.accent ? 1 : 0);
					step->setAttribute("slide", s.slide ? 1 : 0);
					step->setAttribute("velocity", s.velocity);
					step->setAttribute("note", s.note);
					step->setAttribute("gate", s.gate);
					step->setAttribute("timing", s.timing);
					step->setAttribute("ratchets", s.ratchets);
					step->setAttribute("ratchetRate", s.ratchetRate);
					step->setAttribute("ratchetVelocity", s.ratchetVelocity);
					step->setAttribute("condition", static_cast<int>(s.condition.kind));
					step->setAttribute("conditionA", s.condition.a);
					step->setAttribute("conditionB", s.condition.b);
					// The Locks as "parameter:value" pairs, a Lock of the sample "parameter:value:fingerprint"
					juce::StringArray locks;
					const Lock* l = _p.locks(t, i);
					for(int k = 0; k < s.lockCount; ++k)
						locks.add(juce::String(l[k].parameter) + ":" + exact(l[k].value) + (isSampleLock(l[k].parameter)
							? ":" + SampleLibrary::fingerprintText(l[k].sample) : juce::String()));
					if(!locks.isEmpty())
						step->setAttribute("locks", locks.joinIntoString(" "));
				}
			}
			if(!used)
				return nullptr;
			xml->setAttribute("index", _index);
			xml->setAttribute("length", _p.masterLength);
			xml->setAttribute("swing", _p.swing);
			xml->setAttribute("kit", _p.kit);
			xml->setAttribute("trackLengths", lengths.joinIntoString(" "));
			xml->setAttribute("trackScales", scales.joinIntoString(" "));
			return xml;
		}

		void readPattern(Pattern& _p, const juce::XmlElement& _xml)
		{
			_p.masterLength = std::clamp(_xml.getIntAttribute("length", 16), Pattern::AutoLength, SeqMaxLength);
			_p.swing = std::clamp(_xml.getIntAttribute("swing", 50), 50, 80);
			_p.kit = KitBank::valid(_xml.getIntAttribute("kit", -1)) ? _xml.getIntAttribute("kit", -1) : -1;
			const auto lengths = juce::StringArray::fromTokens(_xml.getStringAttribute("trackLengths"), false);
			const auto scales = juce::StringArray::fromTokens(_xml.getStringAttribute("trackScales"), false);
			for(int t = 0; t < SeqTracks && t < lengths.size(); ++t)
				_p.trackLength[static_cast<size_t>(t)] = std::clamp(lengths[t].getIntValue(), 1, SeqSteps);
			for(int t = 0; t < SeqTracks && t < scales.size(); ++t)
				_p.trackScale[static_cast<size_t>(t)] = static_cast<StepScale>(std::clamp(scales[t].getIntValue(), 0,
					static_cast<int>(StepScale::Count) - 1));
			for(const auto* step : _xml.getChildWithTagNameIterator("step"))
			{
				const int t = step->getIntAttribute("track", -1), i = step->getIntAttribute("index", -1);
				if(t < 0 || t >= SeqTracks || i < 0 || i >= SeqSteps)
					continue;
				Step s;
				s.trig = step->getIntAttribute("trig") != 0;
				s.accent = step->getIntAttribute("accent") != 0;
				s.slide = step->getIntAttribute("slide") != 0;
				s.velocity = static_cast<uint8_t>(std::clamp(step->getIntAttribute("velocity", 100), 1, 127));
				// A step of a state before notes and gates: the Track's note, no gate
				s.note = static_cast<uint8_t>(std::clamp(step->getIntAttribute("note", NoNote), 0, static_cast<int>(NoNote)));
				s.gate = static_cast<uint16_t>(std::clamp(step->getIntAttribute("gate", 0), 0, 0xffff));
				s.timing = static_cast<int8_t>(std::clamp(step->getIntAttribute("timing"), -(TimingUnits - 1), TimingUnits - 1));
				s.ratchets = static_cast<uint8_t>(std::clamp(step->getIntAttribute("ratchets", 1), 1, 8));
				s.ratchetRate = static_cast<uint8_t>(std::clamp(step->getIntAttribute("ratchetRate"), 0, 255));
				s.ratchetVelocity = static_cast<int8_t>(std::clamp(step->getIntAttribute("ratchetVelocity"), -127, 127));
				s.condition.kind = static_cast<ConditionKind>(std::clamp(step->getIntAttribute("condition"), 0,
					static_cast<int>(ConditionKind::NotFirst)));
				s.condition.a = static_cast<uint8_t>(std::clamp(step->getIntAttribute("conditionA"), 0, 255));
				s.condition.b = static_cast<uint8_t>(std::clamp(step->getIntAttribute("conditionB"), 0, 255));
				_p.step(t, i) = s;
				for(const auto& pair : juce::StringArray::fromTokens(step->getStringAttribute("locks"), false))
				{
					const int colon = pair.indexOfChar(':');
					if(colon <= 0)
						continue;
					const int parameter = pair.substring(0, colon).getIntValue();
					uint64_t sample = 0;
					if(isSampleLock(parameter))
					{
						const int second = pair.indexOfChar(colon + 1, ':');
						sample = second > colon ? SampleLibrary::fingerprintValue(pair.substring(second + 1)) : 0;
						if(!sample)
							continue;
					}
					if(parameter >= 0 && parameter <= 0xffff)
						_p.setLock(t, i, static_cast<uint16_t>(parameter),
							std::strtof(pair.substring(colon + 1).toRawUTF8(), nullptr), sample);
				}
			}
		}

		// What the sequencer keeps besides its patterns: mutes and solos a bit per Track, fill, the seed, the chain as
		// "pattern:repeats:fill" triples and whether it plays
		std::unique_ptr<juce::XmlElement> sequencerXml(const Sequencer& _s, const bool _chainOn)
		{
			auto xml = std::make_unique<juce::XmlElement>("sequencer");
			int mutes = 0, solos = 0;
			for(int t = 0; t < SeqTracks; ++t)
			{
				mutes |= _s.mute(t) ? 1 << t : 0;
				solos |= _s.solo(t) ? 1 << t : 0;
			}
			xml->setAttribute("mutes", mutes);
			xml->setAttribute("solos", solos);
			xml->setAttribute("fill", _s.fill() ? 1 : 0);
			xml->setAttribute("seed", juce::String(_s.seed()));
			juce::StringArray chain;
			for(int i = 0; i < _s.chainLength(); ++i)
			{
				const auto& e = _s.chainEntry(i);
				chain.add(juce::String(e.pattern) + ":" + juce::String(e.repeats) + ":" + (e.fill ? "1" : "0"));
			}
			xml->setAttribute("chain", chain.joinIntoString(" "));
			xml->setAttribute("chainOn", _chainOn ? 1 : 0);
			return xml;
		}

		// A state without the element: no mute, no solo, fill off, seed 1, no chain. Returns whether the chain played
		bool readSequencer(Sequencer& _s, const juce::XmlElement* _xml)
		{
			const int mutes = _xml ? _xml->getIntAttribute("mutes") : 0, solos = _xml ? _xml->getIntAttribute("solos") : 0;
			for(int t = 0; t < SeqTracks; ++t)
			{
				_s.setMute(t, (mutes >> t) & 1);
				_s.setSolo(t, (solos >> t) & 1);
			}
			_s.setFill(_xml && _xml->getIntAttribute("fill") != 0);
			_s.setSeed(_xml ? static_cast<uint32_t>(_xml->getStringAttribute("seed", "1").getLargeIntValue()) : 1);
			std::vector<ChainEntry> chain;
			if(_xml)
				for(const auto& triple : juce::StringArray::fromTokens(_xml->getStringAttribute("chain"), false))
				{
					const auto parts = juce::StringArray::fromTokens(triple, ":", "");
					if(parts.size() != 3)
						continue;
					chain.push_back({static_cast<uint8_t>(std::clamp(parts[0].getIntValue(), 0, SeqPatterns - 1)),
						static_cast<uint8_t>(std::clamp(parts[1].getIntValue(), 1, 64)), parts[2].getIntValue() != 0});
				}
			_s.setChain(chain);
			return _xml && _xml->getIntAttribute("chainOn") != 0 && !chain.empty();
		}

		juce::AudioParameterInt* intParameter(std::atomic<uint32_t>& _dirty, const uint32_t _bit,
			const juce::String& _id,
			const juce::String& _name, const int _max, const int _default, const bool _automatable = true,
			const juce::AudioParameterIntAttributes& _attributes = juce::AudioParameterIntAttributes())
		{
			return new MarkedInt(_dirty, _bit, juce::ParameterID{_id, 1}, _name, 0, _max, _default,
				_attributes.withAutomatable(_automatable));
		}

		// The value's text in its unit, parameters::valueText's, for the parameter _prefix + _id, the others it depends on
		// read from the same Track's or the shared ones
		juce::AudioParameterIntAttributes unitsOf(const Processor* _processor, const juce::String& _prefix,
			const std::string& _id, const int _min, const int _max)
		{
			const parameters::Other other = [_processor, _prefix](const char* _other)
			{
				// Not a parameter: the rate the Track's chain runs at, which the DAC drive's clock starts from
				if(std::strcmp(_other, "chain_rate") == 0)
					return _prefix.isEmpty() ? 0 : juce::roundToInt(_processor->chainRate(_prefix.substring(1, 3).getIntValue() - 1));
				const auto* p = _processor->parameter(_prefix + _other);
				return p ? juce::roundToInt(p->convertFrom0to1(p->getValue())) : 0;
			};
			return juce::AudioParameterIntAttributes()
				.withStringFromValueFunction([other, _id](const int _value, int)
				{
					return juce::String(parameters::valueText(_id, _value, other));
				})
				.withValueFromStringFunction([other, _id, _min, _max](const juce::String& _text)
				{
					return parameters::valueOf(_id, _text.toStdString(), _min, _max, other);
				});
		}

		// The top bar's CPU: the time a processBlock takes over the block's own length, from the CPU's counter (no lock, no
		// allocation), smoothed by a one-pole of 0.3 s so that the reading does not jump block by block
		class CpuTimer
		{
		public:
			CpuTimer(std::atomic<float>& _load, const int _samples, const double _rate)
				: m_load(_load), m_samples(_samples), m_rate(_rate), m_start(juce::Time::getHighResolutionTicks())
			{
			}
			~CpuTimer()
			{
				if(m_samples <= 0 || m_rate <= 0)
					return;
				const double seconds = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - m_start);
				const double block = m_samples / m_rate;
				const double k = 1 - std::exp(-block / 0.3);
				const float last = m_load.load(std::memory_order_relaxed);
				m_load.store(last + static_cast<float>(k * (seconds / block - last)), std::memory_order_relaxed);
			}
			CpuTimer(const CpuTimer&) = delete;
			CpuTimer& operator=(const CpuTimer&) = delete;
		private:
			std::atomic<float>& m_load;
			const int m_samples;
			const double m_rate;
			const juce::int64 m_start;
		};

		// A free rate in Hz, the engine's own (an LFO's Hz, the delay's 1 / Hz), OFF at 0
		juce::AudioParameterFloatAttributes rateUnits()
		{
			return juce::AudioParameterFloatAttributes()
				.withStringFromValueFunction([](const float _hz, int) { return juce::String(parameters::rateText(_hz)); })
				.withValueFromStringFunction([](const juce::String& _text)
				{
					return static_cast<float>(parameters::rateOf(_text.toStdString()));
				});
		}
	}

	juce::AudioParameterIntAttributes Processor::machineUnits(const int _track, const int _index) const
	{
		// In the unit the Track's machine gives Machine _index + 1 (parameters::machineText), read when the host asks
		const auto machine = [this, _track]
		{
			const auto* choice = m_tracks[static_cast<size_t>(_track)].machine;
			return choice ? m_machines[static_cast<size_t>(choice->getIndex())] : Machine{};
		};
		// The Sampler's page follows its GRAIN, Machine 9, and on CLEAN its MODE and GRID, Machine 3 and 4
		const auto grain = [this, _track]
		{
			const auto& values = m_tracks[static_cast<size_t>(_track)].values;
			const auto at = [&](const int _i) { return values[static_cast<size_t>(_i)] ? values[static_cast<size_t>(_i)]->get() : 0; };
			return vintage::SamplerPage{at(vintage::GrainSlot), at(Dt2Player::Mode), at(Dt2Player::Loop)};
		};
		return juce::AudioParameterIntAttributes()
			.withStringFromValueFunction([machine, grain, _index](const int _v, int)
			{
				return juce::String(parameters::machineText(machine(), _index, _v, grain()));
			})
			.withValueFromStringFunction([this, machine, grain, _track, _index](const juce::String& _text)
			{
				const auto* own = m_tracks[static_cast<size_t>(_track)].values[static_cast<size_t>(_index)];
				const int value = own ? own->get() : 0;
				return parameters::machineValueOf(machine(), _index, _text.toStdString(), value, grain());
			});
	}

	juce::AudioProcessor::BusesProperties Processor::buses()
	{
		auto b = BusesProperties().withOutput("Main", juce::AudioChannelSet::stereo(), true);
		for(int o = 1; o < Outputs; ++o)
			b = b.withOutput(juce::String::formatted("Out %02d", o), juce::AudioChannelSet::stereo(), false);
		return b;
	}

	Processor::Processor() : AudioProcessor(buses()), m_machines(machineList())
	{
		// The host makes the instrument on its message thread: the old data folder's files come over before anything
		// reads the new one
		migrateData(legacyDataFolder(), dataFolder());
		m_library = sharedLibrary(m_libraryFromWords);
		// The Locker's FACTORY: the factory bank's slots that hold a sample, by what their directory entries say
		for(int slot = 1; slot <= FactorySlots && !m_library->directory.empty(); ++slot)
		{
			const auto* entry = m_library->directory.data() + 4 * static_cast<size_t>(slot - 1);
			if((entry[1] & 0xffffff) == 0)
				continue;
			SampleLibrary::Entry e;
			e.name = "FACTORY " + juce::String(slot).paddedLeft('0', 2);
			e.folder = SampleLibrary::FactoryFolder;
			e.length = static_cast<int64_t>(entry[1] & 0xffffff);
			e.rate = std::clamp(static_cast<double>(entry[3] & 0xffffff) * 44100.0 / Sample::Unity, Sample::MinRate,
				Sample::MaxRate);
			e.channels = 1;
			e.fingerprint = factoryRef(slot);
			m_factorySamples.push_back(e);
		}

		juce::StringArray names;
		for(const auto& m : m_machines)
			names.add(machineName(m));
		for(int t = 0; t < Tracks; ++t)
		{
			const auto id = juce::String::formatted("t%02d_", t + 1);
			const auto name = juce::String::formatted("T%02d ", t + 1);
			auto& p = m_tracks[static_cast<size_t>(t)];
			const int machine = defaultMachine(m_machines, t);
			const uint32_t bit = trackDirty(t);
			p.machine = new MarkedChoice(m_dirty, bit, juce::ParameterID{id + "machine", 1}, name + "Machine", names,
				machine, juce::AudioParameterChoiceAttributes().withAutomatable(false));
			add(p.machine, Section::Machine, t);
			m_machineSeen[static_cast<size_t>(t)] = machine;
			const auto machineDefaults = allDefaults(m_machines[static_cast<size_t>(machine)]);
			for(int i = 0; i < 8; ++i)
			{
				p.values[static_cast<size_t>(i)] = intParameter(m_dirty, bit, id + "m" + juce::String(i + 1),
					name + "Machine " + juce::String(i + 1), 127, machineDefaults[static_cast<size_t>(i)], true,
					machineUnits(t, i));
				add(p.values[static_cast<size_t>(i)], Section::Machine, t);
			}
			add(p.note = intParameter(m_dirty, bit, id + "note", name + "Note", 127, DefaultNote, true,
				unitsOf(this, id, "note", 0, 127)), Section::Machine, t);
			add(p.level = intParameter(m_dirty, bit, id + "level", name + "Level", 127, DefaultLevel, true,
				unitsOf(this, id, "level", 0, 127)), Section::Amp, t);
			add(p.pan = intParameter(m_dirty, bit, id + "pan", name + "Pan", 127, Centre, true,
				unitsOf(this, id, "pan", 0, 127)), Section::Amp, t);
			add(p.output = intParameter(m_dirty, bit, id + "output", name + "Out", Outputs - 1, 0), Section::Sends, t);
			add(p.chokes = intParameter(m_dirty, bit, id + "chokes", name + "Chokes", 0xffff, 0, false),
				Section::Machine, t);
		}
		// The host's tempo where its playhead gives one, else this
		m_tempo = new juce::AudioParameterFloat({"tempo", 1}, "Tempo", juce::NormalisableRange<float>(30.0f, 300.0f),
			120.0f);
		add(m_tempo, Section::Global);

		// Ticket 18's, appended. A Track's chain starts as its default machine's family brings it, as the engine does
		using namespace parameters;
		for(int t = 0; t < Tracks; ++t)
		{
			const auto id = juce::String::formatted("t%02d_", t + 1);
			const auto name = juce::String::formatted("T%02d ", t + 1);
			auto& p = m_tracks[static_cast<size_t>(t)];
			const auto& machine = m_machines[static_cast<size_t>(defaultMachine(m_machines, t))];
			m_chainFamily[static_cast<size_t>(t)] = machine.family;
			const auto chain = valuesOf(familyChain(machine));
			for(size_t i = 0; i < ChainValues; ++i)
			{
				const auto section = i < BandKind ? Section::Drive : i < FilterKind ? Section::Band
					: i < AmpOn ? Section::Filter : Section::Amp;
				const auto& spec = chainSpecs[i];
				watch(p.chain[i], spec, id + spec.id, name + spec.name, chain[i], section, t);
			}
			const auto lfo = valuesOf(LfoSettings{});
			for(size_t l = 0; l < 2; ++l)
			{
				const auto lfoId = id + "lfo" + juce::String(l + 1) + "_";
				const auto lfoName = name + "LFO" + juce::String(l + 1) + " ";
				const auto section = l == 0 ? Section::Lfo1 : Section::Lfo2;
				for(size_t i = 0; i < LfoValues; ++i)
				{
					if(i != LfoHz)
					{
						watch(p.lfo[l][i], lfoSpecs[i], lfoId + lfoSpecs[i].id, lfoName + lfoSpecs[i].name,
							juce::roundToInt(lfo[i]), section, t);
						continue;
					}
					// HZ, an LFO free of the tempo: the Syntakt's go from 1/256 Hz to 504 Hz
					juce::NormalisableRange<float> range(0.01f, 500.0f);
					range.setSkewForCentre(2.0f);
					p.lfo[l][i].parameter = add(new MarkedFloat(m_dirty, trackDirty(t),
						juce::ParameterID{lfoId + lfoSpecs[i].id, 1}, lfoName + lfoSpecs[i].name, range,
						static_cast<float>(lfo[i]), rateUnits()), section, t);
					m_watched.push_back(&p.lfo[l][i]);
				}
			}
			for(size_t s = 0; s < SendCount; ++s)
				watch(p.sends[s], sendSpecs[s], id + sendSpecs[s].id, name + sendSpecs[s].name, 0, Section::Sends, t);
			watch(p.accent, accentSpec, id + accentSpec.id, name + accentSpec.name, 0, Section::Amp, t);
		}
		const auto shared = [this](Watched& _watched, const Spec& _spec, const int _default, const Section _section)
		{
			watch(_watched, _spec, _spec.id, _spec.name, _default, _section);
		};
		for(size_t i = 0; i < m_sources.size(); ++i)
			shared(m_sources[i], sourceSpecs[i], static_cast<int>(SendSource::Machinedrum), Section::Effects);
		for(size_t i = 0; i < SendCount; ++i)
			shared(m_sendOutputs[i], sendOutputSpecs[i], 0, Section::Effects);
		for(size_t i = 0; i < m_echo.size(); ++i)
			shared(m_echo[i], echoSpecs[i], echoDefaults[i], Section::Effects);
		for(size_t i = 0; i < m_gateBox.size(); ++i)
			shared(m_gateBox[i], gateBoxSpecs[i], gateBoxDefaults[i], Section::Effects);
		for(size_t i = 0; i < m_syntaktDelay.size(); ++i)
			shared(m_syntaktDelay[i], syntaktDelaySpecs[i], syntaktDelayDefaults[i], Section::Effects);
		for(size_t i = 0; i < m_syntaktReverb.size(); ++i)
			shared(m_syntaktReverb[i], syntaktReverbSpecs[i], syntaktReverbDefaults[i], Section::Effects);
		shared(m_syntaktDelaySend, syntaktDelaySendSpec, 0, Section::Effects);
		{
			// A delay time of 1 / Hz in place of TIME's, 0 TIME's (Sends::setDelayFree)
			juce::NormalisableRange<float> range(0.0f, 1378.125f);
			range.setSkewForCentre(4.0f);
			m_delayFree.parameter = add(new MarkedFloat(m_dirty, SharedDirty, juce::ParameterID{"delay_free", 1},
				"Delay Free Rate", range, 0.0f, rateUnits()), Section::Effects);
			m_watched.push_back(&m_delayFree);
		}
		for(size_t i = 0; i < m_chorus.size(); ++i)
			shared(m_chorus[i], chorusSpecs[i], chorusDefaults[i], Section::Effects);
		for(size_t i = 0; i < m_phaser.size(); ++i)
			shared(m_phaser[i], phaserSpecs[i], phaserDefaults[i], Section::Effects);
		shared(m_masterOn, masterOnSpec, 0, Section::Master);
		for(size_t i = 0; i < m_master.size(); ++i)
			shared(m_master[i], masterSpecs[i], masterDefaults[i], Section::Master);
		shared(m_oversampling, oversamplingSpec, Engine::DefaultOversampling / 2, Section::Global);

		// Ticket 17's: the pattern the sequencer plays, from the end of the one playing
		m_pattern = add(new juce::AudioParameterInt({"pattern", 1}, "Pattern", 1, SeqPatterns, 1), Section::Global);

		// Ticket 26's: Machine 9-24, for the machines that use more than 8
		for(int t = 0; t < Tracks; ++t)
		{
			const auto id = juce::String::formatted("t%02d_", t + 1);
			const auto name = juce::String::formatted("T%02d ", t + 1);
			auto& p = m_tracks[static_cast<size_t>(t)];
			const auto machineDefaults = allDefaults(m_machines[static_cast<size_t>(defaultMachine(m_machines, t))]);
			for(int i = 8; i < MachineParameters; ++i)
			{
				p.values[static_cast<size_t>(i)] = intParameter(m_dirty, trackDirty(t), id + "m" + juce::String(i + 1),
					name + "Machine " + juce::String(i + 1), 127, machineDefaults[static_cast<size_t>(i)], true,
					machineUnits(t, i));
				add(p.values[static_cast<size_t>(i)], Section::Machine, t);
			}
		}

		// Ticket 14's: the effects' tempo sync and the DP/4's S&H
		shared(m_delaySync, delaySyncSpec, 1, Section::Effects);
		shared(m_delayNote, delayNoteSpec, DefaultDelayNote, Section::Effects);
		for(size_t i = 0; i < m_lfoSync.size(); ++i)
		{
			shared(m_lfoSync[i], lfoSyncSpecs[i], 0, Section::Effects);
			shared(m_lfoNote[i], lfoNoteSpecs[i], DefaultLfoNote, Section::Effects);
		}
		shared(m_dp4SampleHold, dp4SampleHoldSpec, 0, Section::Effects);

		// The relays for Push, last: each made as Track 1's parameter it aims at, the same range and choices, its text the
		// Track shown's; the Track relay 1-16
		m_firstRelay = getParameters().size();
		for(size_t r = 0; r < relaySpecs.size(); ++r)
		{
			const auto& spec = relaySpecs[r];
			const juce::ParameterID id{juce::String("push_") + (spec.target ? spec.target : "track"), 1};
			juce::RangedAudioParameter* relay = nullptr;
			if(!spec.target)
				relay = new juce::AudioParameterInt(id, spec.name, 1, Tracks, 1);
			else
			{
				for(int t = 0; t < Tracks; ++t)
					m_relayTargets[static_cast<size_t>(t)][r] = parameter(juce::String::formatted("t%02d_", t + 1) + spec.target);
				const auto* target = m_relayTargets[0][r];
				jassert(target);
				const float plainDefault = target->convertFrom0to1(target->getDefaultValue());
				if(dynamic_cast<const juce::AudioParameterBool*>(target))
					relay = new juce::AudioParameterBool(id, spec.name, plainDefault >= 0.5f);
				else if(const auto* c = dynamic_cast<const juce::AudioParameterChoice*>(target))
					relay = new juce::AudioParameterChoice(id, spec.name, c->choices, juce::roundToInt(plainDefault));
				else if(const auto* f = dynamic_cast<const juce::AudioParameterFloat*>(target))
					relay = new juce::AudioParameterFloat(id, spec.name, f->range, plainDefault, rateUnits());
				else
				{
					const auto& range = target->getNormalisableRange();
					const auto text = juce::AudioParameterIntAttributes().withStringFromValueFunction([this, r](const int _v, int)
					{
						const auto* shown = m_relayTargets[static_cast<size_t>(shownTrack())][r];
						return shown->getText(shown->convertTo0to1(static_cast<float>(_v)), 0);
					}).withValueFromStringFunction([this, r](const juce::String& _text)
					{
						const auto* shown = m_relayTargets[static_cast<size_t>(shownTrack())][r];
						return juce::roundToInt(shown->convertFrom0to1(shown->getValueForText(_text)));
					});
					relay = new juce::AudioParameterInt(id, spec.name, juce::roundToInt(range.start),
						juce::roundToInt(range.end), juce::roundToInt(plainDefault), text);
				}
			}
			add(relay, Section::Relays);
			// Track 1's value to the bit: a skewed range's default does not come back exactly through its plain value
			if(spec.target)
				static_cast<juce::AudioProcessorParameter&>(*relay).setValue(m_relayTargets[0][r]->getValue());
			m_relays[r].parameter = relay;
			m_relays[r].taken.store(relay->getValue());
		}

		// Appended after the relays, in the frozen order: ticket 14's chorus types
		shared(m_chorusType, chorusTypeSpec, 0, Section::Effects);
		// ... then each Track's REPEAT GAP in note values
		for(int t = 0; t < Tracks; ++t)
		{
			const auto id = juce::String::formatted("t%02d_", t + 1);
			const auto name = juce::String::formatted("T%02d ", t + 1);
			auto& p = m_tracks[static_cast<size_t>(t)];
			watch(p.repeatSync, repeatSyncSpec, id + repeatSyncSpec.id, name + repeatSyncSpec.name, 0, Section::Machine, t);
			watch(p.repeatNote, repeatNoteSpec, id + repeatNoteSpec.id, name + repeatNoteSpec.name, DefaultRepeatNote,
				Section::Machine, t);
		}
		// ... then Bucket Brigade's X-Over
		shared(m_chorusXOver, chorusXOverSpec, 0, Section::Effects);
		// ... then each Track's sample layer, its 14 together
		for(int t = 0; t < Tracks; ++t)
		{
			const auto id = juce::String::formatted("t%02d_", t + 1);
			const auto name = juce::String::formatted("T%02d ", t + 1);
			auto& p = m_tracks[static_cast<size_t>(t)];
			for(size_t v = 0; v < layerSpecs.size(); ++v)
			{
				const auto& spec = layerSpecs[v];
				watch(p.layer[v], spec, id + spec.id, name + spec.name, layerDefaults()[v], Section::Machine, t);
			}
		}
		// ... then the Syntakt delay's VOL, at the gain of 1 it had before
		shared(m_syntaktDelayVolume, syntaktDelayVolumeSpec, 127, Section::Effects);
		// ... then the DT2 chorus's seven
		for(size_t i = 0; i < m_chorusDt2.size(); ++i)
			shared(m_chorusDt2[i], chorusDt2Specs[i], chorusDt2Defaults[i], Section::Effects);
		// ... then the DT2 reverb's seven
		for(size_t i = 0; i < m_dense.size(); ++i)
			shared(m_dense[i], denseSpecs[i], denseDefaults[i], Section::Effects);
		// ... then the master saturation's model
		shared(m_masterModel, masterModelSpec, 0, Section::Master);

		m_edited = std::make_unique<Sequencer>();
		m_sequencers = std::make_unique<handoff::TripleBuffer<Sequencer>>(std::array<std::unique_ptr<Sequencer>, 3>{
			std::make_unique<Sequencer>(), std::make_unique<Sequencer>(), std::make_unique<Sequencer>()});
		for(auto& step : m_playingStep)
			step = -1;
		for(auto& step : m_playingRowStep)
			step = -1;
		buildLockTargets();
		// LIVE hears the gestures on the parameters
		m_gestures.assign(static_cast<size_t>(getParameters().size()), 0);
		m_liveLocks.reserve(LiveNotes);
		addListener(&m_liveListener);
		// Every parameter syncSound reads sets its bit as it changes, or syncSound reads them all at each block
		m_allMarked = std::all_of(m_watched.begin(), m_watched.end(), [](const Watched* _w)
		{
			return marks(_w->parameter);
		});
		for(const auto& p : m_tracks)
		{
			m_allMarked = m_allMarked && marks(p.machine) && marks(p.note) && marks(p.level) && marks(p.pan)
				&& marks(p.output) && marks(p.chokes);
			for(const auto* v : p.values)
				m_allMarked = m_allMarked && marks(v);
		}
		jassert(m_allMarked);

		// A Kit holds every parameter but the Global ones and the relays
		const auto& global = ids(Section::Global);
		for(auto* parameter : getParameters())
		{
			const auto* p = dynamic_cast<juce::RangedAudioParameter*>(parameter);
			m_kitParameter.push_back(p && !global.contains(p->getParameterID()) && !isRelay(p->getParameterIndex()) ? 1 : 0);
		}
		// ED_DRUMS_BLANK_START, which tests set: a new instance with nothing in it, the Bank, the Track sounds and the
		// Locker left as they are
		const auto* blankStart = std::getenv("ED_DRUMS_BLANK_START");
		const bool blank = blankStart && *blankStart;
		// The first open on this computer: no Kits folder yet, the factory's Kits fill the Bank's first Slots; no
		// TrackSounds folder yet, the factory's Track sounds fill it; no Locker yet, the factory's samples are an
		// IMPORTED source of it, which adoptImported takes
		const bool firstOpen = !dataFolder().getChildFile("Kits").exists();
		const bool firstSounds = !dataFolder().getChildFile("TrackSounds").exists();
		if(!blank && !SampleLibrary::lockerFolder(dataFolder()).exists())
			writeFactorySamples();
		m_kits = std::make_unique<KitBank>(dataFolder().getChildFile("Kits"));
		m_trackSounds = std::make_unique<TrackSounds>(dataFolder().getChildFile("TrackSounds"));
		m_sampleLibrary = std::make_unique<SampleLibrary>(dataFolder());
		m_sampleLibrary->adoptImported();
		m_import = std::make_unique<LockerImport>(dataFolder());
		if(!blank)
			factoryStart(firstOpen, firstSounds);
		startTimerHz(20);
	}

	Processor::~Processor()
	{
		stopTimer();
		removeListener(&m_liveListener);
	}

	template<typename P> P* Processor::add(P* _parameter, const Section _section, const int _track)
	{
		addParameter(_parameter);
		const auto& id = _parameter->getParameterID();
		jassert(m_byId.count(id) == 0);
		m_byId[id] = _parameter;
		if(_track < 0)
		{
			m_sharedSections[static_cast<size_t>(_section) - TrackSections].add(id);
			return _parameter;
		}
		m_trackSections[static_cast<size_t>(_track)][static_cast<size_t>(_section)].add(id);
		m_trackIds[static_cast<size_t>(_track)].add(id);
		return _parameter;
	}

	void Processor::watch(Watched& _watched, const parameters::Spec& _spec, const juce::String& _id,
		const juce::String& _name, const int _default, const Section _section, const int _track)
	{
		juce::RangedAudioParameter* p;
		const uint32_t bit = trackDirty(_track);
		const juce::ParameterID id{_id, 1};
		if(_spec.toggle)
			p = new MarkedBool(m_dirty, bit, id, _name, _default != 0);
		else if(_spec.choices)
			p = new MarkedChoice(m_dirty, bit, id, _name, juce::StringArray::fromTokens(_spec.choices, "|", ""),
				_default);
		else
		{
			// A Track's ID after its "tNN_"
			const auto prefix = _track >= 0 ? _id.substring(0, 4) : juce::String();
			p = new MarkedInt(m_dirty, bit, id, _name, _spec.min, _spec.max, _default,
				unitsOf(this, prefix, _id.substring(prefix.length()).toStdString(), _spec.min, _spec.max));
		}
		_watched.parameter = add(p, _section, _track);
		m_watched.push_back(&_watched);
	}

	juce::RangedAudioParameter* Processor::parameter(const juce::String& _id) const
	{
		const auto found = m_byId.find(_id);
		return found == m_byId.end() ? nullptr : found->second;
	}

	const juce::StringArray& Processor::ids(const Section _section, const int _track) const
	{
		const auto s = static_cast<size_t>(_section);
		if(s < TrackSections)
			return m_trackSections[static_cast<size_t>(_track)][s];
		return m_sharedSections[s - TrackSections];
	}

	void Processor::buildLockTargets()
	{
		std::vector<LockTarget> targets(static_cast<size_t>(getParameters().size()));
		const auto target = [&](const juce::AudioProcessorParameter* _p, const int _track, const LockKind _kind,
			const int _a = 0, const int _b = 0)
		{
			targets[static_cast<size_t>(_p->getParameterIndex())] = {_track, _kind, _a, _b};
		};
		for(int t = 0; t < Tracks; ++t)
		{
			const auto& p = m_tracks[static_cast<size_t>(t)];
			for(int i = 0; i < MachineParameters; ++i)
				target(p.values[static_cast<size_t>(i)], t, LockKind::Machine, i);
			target(p.note, t, LockKind::Note);
			target(p.level, t, LockKind::Level);
			target(p.pan, t, LockKind::Pan);
			for(size_t i = 0; i < p.chain.size(); ++i)
				target(p.chain[i].parameter, t, LockKind::Chain, static_cast<int>(i));
			for(size_t l = 0; l < p.lfo.size(); ++l)
				for(size_t i = 0; i < p.lfo[l].size(); ++i)
					target(p.lfo[l][i].parameter, t, LockKind::Lfo, static_cast<int>(l), static_cast<int>(i));
			for(size_t i = 0; i < p.sends.size(); ++i)
				target(p.sends[i].parameter, t, LockKind::Send, static_cast<int>(i));
			target(p.accent.parameter, t, LockKind::Accent);
			for(size_t i = 0; i < p.layer.size(); ++i)
				target(p.layer[i].parameter, t, LockKind::Layer, static_cast<int>(i));
		}
		m_locks.setTargets(std::move(targets));
	}

	float Processor::lockOr(const Watched& _watched) const
	{
		return held(_watched.parameter) ? m_locks.value(_watched.parameter->getParameterIndex()) : _watched.value();
	}

	namespace
	{
		// A Track's chain or its layer, and one of its LFOs, as _values reads them
		template<typename Array, typename Values, typename Watched>
		Array wholeFrom(const Watched& _watched, const Values& _values)
		{
			Array values{};
			for(size_t i = 0; i < values.size(); ++i)
				values[i] = juce::roundToInt(_values.value(_watched[i]));
			return values;
		}

		template<typename Values, typename Lfo>
		parameters::LfoArray lfoFrom(const Lfo& _lfo, const Values& _values)
		{
			parameters::LfoArray values{};
			for(size_t i = 0; i < values.size(); ++i)
				values[i] = _values.value(_lfo[i]);
			return values;
		}

		// The chain whole, when it is not the one the engine holds (_held, if known): given again, the same chain is not
		// quite a no-op (ulps of the plug-in's build against the engine's)
		void giveChain(Engine& _engine, const int _track, const parameters::ChainArray& _values,
			parameters::ChainArray* _held)
		{
			if(_held && *_held == _values)
				return;
			_engine.setChain(_track, parameters::chainOf(_values));
			if(_held)
				*_held = _values;
		}
	}

	// The Track played: the host's values, a Lock's while it holds one; a watched value given once it moved, or once due
	struct Processor::PlayedValues
	{
		const Processor& processor;

		// Asked only of a value no Lock holds (giveTrack asks held first)
		static float value(const juce::AudioParameterInt* _p) { return static_cast<float>(_p->get()); }
		// The value changed() took, as the engine's watch remembers it
		float value(const Watched& _w) const { return processor.lockOr(_w); }
		bool held(const juce::RangedAudioParameter* _p) const { return processor.held(_p); }
		static bool moved(Watched& _w) { return _w.changed(); }
	};

	// A Kit's values (normalised, by parameter index), every one given, no Lock
	struct Processor::KitValues
	{
		const std::vector<float>& values;

		float value(const juce::RangedAudioParameter* _p) const
		{
			return _p->convertFrom0to1(values[static_cast<size_t>(_p->getParameterIndex())]);
		}
		float value(const Watched& _w) const { return value(_w.parameter); }
		static bool held(const juce::RangedAudioParameter*) { return false; }
		static bool moved(const Watched&) { return true; }
	};

	parameters::ChainArray Processor::chainValues(const int _track) const
	{
		return wholeFrom<parameters::ChainArray>(m_tracks[static_cast<size_t>(_track)].chain, PlayedValues{*this});
	}

	parameters::LayerArray Processor::layerValues(const int _track) const
	{
		return wholeFrom<parameters::LayerArray>(m_tracks[static_cast<size_t>(_track)].layer, PlayedValues{*this});
	}

	parameters::LfoArray Processor::lfoValues(const int _track, const int _lfo) const
	{
		return lfoFrom(m_tracks[static_cast<size_t>(_track)].lfo[static_cast<size_t>(_lfo)], PlayedValues{*this});
	}

	void Processor::setChainHeld(const int _track)
	{
		giveChain(*m_engine, _track, chainValues(_track), &m_chainHeld[static_cast<size_t>(_track)]);
	}

	// _values tells, for a parameter of the Track: value(p), its plain value, and value(w) a watched one's as moved(w)
	// took it; held(p), whether a Lock holds it, which then stays the Lock's until the Track's next Hit gives the host's
	// value back; moved(w), whether a watched value moved since the engine took it. A parameter of the Track sound
	// reaches an engine here alone, the played Track's and an audition's alike; a lockable one also names its Lock's
	// kind (buildLockTargets, applyTarget), and where the Track sounds (output, chokes) is syncSound's
	template<typename Values>
	void Processor::giveTrack(Engine& _engine, const int _track, TrackParameters& _p, Values& _values,
		parameters::ChainArray* _chainHeld)
	{
		auto& e = _engine;
		const int t = _track;
		const auto plain = [&](const auto& _q) { return juce::roundToInt(_values.value(_q)); };
		for(int i = 0; i < MachineParameters; ++i)
		{
			const auto* q = _p.values[static_cast<size_t>(i)];
			if(_values.held(q))
				continue;
			if(const int v = plain(q); v != e.parameter(t, i))
				e.setParameter(t, i, static_cast<uint8_t>(v));
		}
		if(!_values.held(_p.note))
			e.setNote(t, plain(_p.note));
		if(!_values.held(_p.level))
			e.setLevel(t, plain(_p.level));
		if(!_values.held(_p.pan))
			e.setPan(t, plain(_p.pan));

		// The chain whole, and each LFO whole, when any of its values moved: every one asked, each remembering it was
		bool chainMoved = false;
		for(auto& w : _p.chain)
			chainMoved |= _values.moved(w);
		if(chainMoved)
			giveChain(e, t, wholeFrom<parameters::ChainArray>(_p.chain, _values), _chainHeld);
		for(size_t l = 0; l < _p.lfo.size(); ++l)
		{
			bool lfoMoved = false;
			for(auto& w : _p.lfo[l])
				lfoMoved |= _values.moved(w);
			if(lfoMoved)
				e.setLfo(t, static_cast<int>(l), parameters::lfoOf(lfoFrom(_p.lfo[l], _values)));
		}
		for(size_t s = 0; s < _p.sends.size(); ++s)
			if(_values.moved(_p.sends[s]) && !_values.held(_p.sends[s].parameter))
				e.setSend(t, static_cast<Send>(s), plain(_p.sends[s]));
		if(_values.moved(_p.accent) && !_values.held(_p.accent.parameter))
			e.setAccent(t, plain(_p.accent));
		// Both read: a change of either gives the engine the pair
		const bool repeatSync = _values.moved(_p.repeatSync);
		if(_values.moved(_p.repeatNote) || repeatSync)
			e.setRepeatNote(t, plain(_p.repeatSync) ? parameters::repeatNoteQuarters(plain(_p.repeatNote)) : 0.0);
		// The layer whole when any of its values moved, as the chain
		bool layerMoved = false;
		for(auto& w : _p.layer)
			layerMoved |= _values.moved(w);
		if(layerMoved)
			e.setLayer(t, parameters::layerOf(wholeFrom<parameters::LayerArray>(_p.layer, _values)));
	}

	// One parameter of a Track to the engine: the Lock's value while it holds one, else the host's
	void Processor::applyTarget(const int _parameter)
	{
		const auto i = static_cast<size_t>(_parameter);
		const auto& target = m_locks.target(_parameter);
		const int t = target.track;
		auto& e = *m_engine;
		const int v = juce::roundToInt(m_locks.held(_parameter) ? m_locks.value(_parameter) : host(_parameter));
		switch(target.kind)
		{
		case LockKind::None:	break;
		case LockKind::Machine:
			if(v != e.parameter(t, target.a))
				e.setParameter(t, target.a, static_cast<uint8_t>(v));
			break;
		case LockKind::Note:	e.setNote(t, v); break;
		case LockKind::Level:	e.setLevel(t, v); break;
		case LockKind::Pan:		e.setPan(t, v); break;
		case LockKind::Chain:	setChainHeld(t); break;
		case LockKind::Layer:	e.setLayer(t, parameters::layerOf(layerValues(t))); break;
		case LockKind::Lfo:		e.setLfo(t, target.a, parameters::lfoOf(lfoValues(t, target.a))); break;
		case LockKind::Send:	e.setSend(t, static_cast<Send>(target.a), v); break;
		case LockKind::Accent:	e.setAccent(t, v); break;
		}
	}

	float Processor::host(const int _parameter) const
	{
		const auto* p = static_cast<const juce::RangedAudioParameter*>(getParameters()[_parameter]);
		return p->convertFrom0to1(p->getValue());
	}

	float Processor::snap(const int _parameter, const float _value) const
	{
		const auto* p = static_cast<const juce::RangedAudioParameter*>(getParameters()[_parameter]);
		return p->convertFrom0to1(p->convertTo0to1(_value));
	}

	void Processor::hitLock(const int _track, const int _machine, const uint8_t _value)
	{
		m_engine->lock(_track, _machine, _value);
	}

	// _at: the event's sample since prepareToPlay
	void Processor::applyEvent(const Event& _event, const int64_t _at)
	{
		// The end of a Hit's gate: what it locked holds until the Track's next Hit or Lock
		if(_event.off)
		{
			m_engine->noteOff(_event.track);
			return;
		}
		m_locks.play(_event, _at, *this);
		if(_event.trig)
			m_engine->noteOn(_event.track, _event.velocity, _event.accent);
	}

	void Processor::editSequencer(const std::function<void(Sequencer&)>& _edit)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		_edit(*m_edited);
		// A pattern pasted or edited may name a Kit no pattern named: read it ahead, else it would not load
		prepareKits(0);
		publishSequencer();
	}

	// The triple buffer's writer: the spare takes the edits, then is published
	void Processor::publishSequencer()
	{
		m_sequencers->spare().copyEdits(*m_edited);
		m_sequencers->publish();
		m_lockSamplesDue = true;
	}

	bool Processor::exportPatternMidi(const int _pattern, const juce::File& _file) const
	{
		const auto bytes = Sequencer::patternMidi(m_edited->pattern(_pattern), m_edited->seed());
		return _file.replaceWithData(bytes.data(), bytes.size());
	}

	juce::File Processor::patternMidiForDrag(const int _pattern, const juce::String& _name) const
	{
		const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(MidiDragFolder);
		if(!folder.createDirectory())
			return {};
		const auto file = folder.getChildFile(juce::File::createLegalFileName(_name + ".mid"));
		return exportPatternMidi(_pattern, file) ? file : juce::File();
	}

	// LIVE's Locks: the gestures counted on the message thread, the host's own automation having none
	void Processor::liveGesture(const int _index, const bool _begin)
	{
		if(!juce::MessageManager::existsAndIsCurrentThread() || _index < 0 || _index >= static_cast<int>(m_gestures.size()))
			return;
		auto& n = m_gestures[static_cast<size_t>(_index)];
		n = _begin ? n + 1 : std::max(0, n - 1);
	}

	void Processor::liveParameter(const int _index, const float _value)
	{
		if(!m_live.load() || _index < 0 || _index >= static_cast<int>(m_gestures.size()))
			return;
		// Off the message thread it is the host's: VST3 sets parameters on the audio thread while it plays
		if(!juce::MessageManager::existsAndIsCurrentThread())
		{
			liveHostChange(_index, _value);
			return;
		}
		if(!m_gestures[static_cast<size_t>(_index)])
			return;
		const auto& target = m_locks.target(_index);
		const int step = target.track < 0 ? -1 : playingStep(target.track);
		if(target.kind == LockKind::None || step < 0)
			return;
		const auto* p = static_cast<const juce::RangedAudioParameter*>(getParameters()[_index]);
		addLiveLock({currentPattern(), target.track, step, _index, p->convertFrom0to1(_value)});
	}

	// Message thread: a Lock recorded, replacing the value of one already at its step
	void Processor::addLiveLock(const LiveLock& _lock)
	{
		// A relay turned while the companion holds steps: a Lock of each held on the parameter's Track
		if(_lock.pattern == HeldSteps)
		{
			if(m_locks.target(_lock.parameter).kind == LockKind::None)
				return;
			for(const auto& [pattern, track, step] : m_pushHolds)
				if(track == _lock.track)
				{
					addLiveLock({pattern, track, step, _lock.parameter, _lock.value});
					if(std::find(m_pushLocked.begin(), m_pushLocked.end(), std::array{pattern, track, step})
						== m_pushLocked.end())
						m_pushLocked.push_back({pattern, track, step});
				}
			return;
		}
		for(auto& l : m_liveLocks)
			if(l.pattern == _lock.pattern && l.track == _lock.track && l.step == _lock.step && l.parameter == _lock.parameter)
			{
				l.value = _lock.value;
				return;
			}
		if(m_liveLocks.size() < LiveNotes)
			m_liveLocks.push_back(_lock);
	}

	// Audio thread: a host's move of parameter _index (normalised _value) while LIVE is on, a Lock of the step its Track
	// plays, for the timer. Nothing allocated or locked; a full queue drops the move
	void Processor::liveHostChange(const int _index, const float _value)
	{
		const auto& target = m_locks.target(_index);
		const int step = target.track < 0 ? -1 : playingStep(target.track);
		if(!m_live.load(std::memory_order_relaxed) || target.kind == LockKind::None || step < 0)
			return;
		const auto* p = static_cast<const juce::RangedAudioParameter*>(getParameters()[_index]);
		const juce::AbstractFifo::ScopedWrite write(m_hostLockFifo, 1);
		if(write.blockSize1 > 0)
			m_hostLocks[static_cast<size_t>(write.startIndex1)] = {currentPattern(), target.track, step, _index,
				p->convertFrom0to1(_value)};
	}

	// What LIVE recorded since the timer last ran, into the patterns
	void Processor::takeLive()
	{
		{
			const juce::AbstractFifo::ScopedRead read(m_hostLockFifo, LiveNotes);
			for(int i = 0; i < read.blockSize1; ++i)
				addLiveLock(m_hostLocks[static_cast<size_t>(read.startIndex1 + i)]);
			for(int i = 0; i < read.blockSize2; ++i)
				addLiveLock(m_hostLocks[static_cast<size_t>(read.startIndex2 + i)]);
		}
		std::array<LiveNote, LiveNotes> notes;
		int count = 0;
		{
			const juce::AbstractFifo::ScopedRead read(m_liveFifo, LiveNotes);
			for(int i = 0; i < read.blockSize1; ++i)
				notes[static_cast<size_t>(count++)] = m_liveNotes[static_cast<size_t>(read.startIndex1 + i)];
			for(int i = 0; i < read.blockSize2; ++i)
				notes[static_cast<size_t>(count++)] = m_liveNotes[static_cast<size_t>(read.startIndex2 + i)];
		}
		if(!count && m_liveLocks.empty())
			return;
		editSequencer([&](Sequencer& _s)
		{
			for(int i = 0; i < count; ++i)
			{
				const auto& n = notes[static_cast<size_t>(i)];
				auto& p = _s.editPattern(n.pattern);
				p.setTrig(n.track, n.step, true, n.velocity);
				p.step(n.track, n.step).timing = n.timing;
			}
			for(const auto& l : m_liveLocks)
				_s.editPattern(l.pattern).setLock(l.track, l.step, static_cast<uint16_t>(l.parameter), l.value);
		});
		m_liveLocks.clear();
	}

	void Processor::serviceCompanion()
	{
		constexpr int PadSteps = 16;
		bool resend = false;
		if(const int port = m_pushHelloPort.exchange(0, std::memory_order_acquire))
		{
			if(!m_pushLink)
				m_pushLink = std::make_unique<PushLink>();
			// A companion's port changed: it was reloaded, and holds nothing
			if(port != m_pushLink->companionPort())
				m_pushHolds.clear();
			m_pushHelloAt = juce::Time::getMillisecondCounter();
			m_pushLink->setCompanionPort(port);
			m_pushLink->send({"/lockstep/hello", {m_pushLink->port()}});
			resend = true;
		}
		if(!m_pushLink)
			return;

		// Its writes, in their order, each in range or ignored: a trig set or removed on a step of a pattern, a Track
		// muted or not (ticket 23), into the patterns at once; the Track shown, as the editor shows one
		const auto inRange = [](const int _v, const int _end) { return _v >= 0 && _v < _end; };
		std::vector<osc::Message> edits;
		for(auto& m : m_pushLink->take())
		{
			const auto& a = m.args;
			if(m.address == "/lockstep/trig" && a.size() == 4 && inRange(a[0], SeqPatterns) && inRange(a[1], Tracks)
				&& inRange(a[2], SeqSteps) && inRange(a[3], 128))
				edits.push_back(std::move(m));
			else if(m.address == "/lockstep/mute" && a.size() == 2 && inRange(a[0], Tracks) && inRange(a[1], 2))
				edits.push_back(std::move(m));
			else if(m.address == "/lockstep/track" && a.size() == 1 && inRange(a[0], Tracks))
				setShownTrack(a[0]);
			// A pattern asked for (ticket 25), as the editor asks: Pattern set as an edit, from the end of the one
			// playing
			else if(m.address == "/lockstep/pattern" && a.size() == 1 && inRange(a[0], SeqPatterns))
			{
				m_pattern->beginChangeGesture();
				*m_pattern = a[0] + 1;
				m_pattern->endChangeGesture();
			}
			else if(m.address == "/lockstep/live" && a.size() == 1 && inRange(a[0], 2))
				setLive(a[0] != 0);
			// A step held or let go (ticket 24): while one is held, the relays turned lock it
			else if(m.address == "/lockstep/hold" && a.size() == 4 && inRange(a[0], SeqPatterns)
				&& inRange(a[1], Tracks) && inRange(a[2], SeqSteps) && inRange(a[3], 2))
			{
				const std::array<int, 3> h{a[0], a[1], a[2]};
				const auto at = std::find(m_pushHolds.begin(), m_pushHolds.end(), h);
				if(a[3] && at == m_pushHolds.end())
					m_pushHolds.push_back(h);
				else if(!a[3] && at != m_pushHolds.end())
					m_pushHolds.erase(at);
			}
		}
		// A companion silent past a few of its hellos (every 2 s) let go of what it held, whatever was lost on the way
		if(juce::Time::getMillisecondCounter() - m_pushHelloAt > HoldTimeout)
			m_pushHolds.clear();
		// Only a step held on the Track shown, whose parameters the relays turn, keeps them from the Kit
		const int shown = shownTrack();
		m_holding.store(std::any_of(m_pushHolds.begin(), m_pushHolds.end(),
			[&](const std::array<int, 3>& _h) { return _h[1] == shown; }), std::memory_order_release);
		// The steps a relay locked, so that a short press there keeps its trig
		for(const auto& [pattern, track, step] : m_pushLocked)
			m_pushLink->send({"/lockstep/locked", {pattern, track, step}});
		m_pushLocked.clear();
		if(!edits.empty())
			editSequencer([&](Sequencer& _s)
			{
				for(const auto& m : edits)
				{
					const auto& a = m.args;
					if(m.address == "/lockstep/mute")
						_s.setMute(a[0], a[1] != 0);
					else
						_s.editPattern(a[0]).setTrig(a[1], a[2], a[3] > 0, std::max(a[3], 1));
				}
			});

		// What its pads show, sent when it changes
		const int pattern = currentPattern(), track = shownTrack();
		const auto& p = m_edited->pattern(pattern);
		// Each Track: 2 muted, 1 with a trig in its length in the pattern playing, else 0
		std::vector<int> tracks;
		for(int t = 0; t < Tracks; ++t)
		{
			bool trigs = false;
			for(int s = 0; s < p.trackLength[static_cast<size_t>(t)] && !trigs; ++s)
				trigs = p.step(t, s).trig;
			tracks.push_back(m_edited->mute(t) ? 2 : trigs ? 1 : 0);
		}
		if(resend || tracks != m_pushTracks)
		{
			m_pushLink->send({"/lockstep/tracks", tracks});
			m_pushTracks = std::move(tracks);
		}
		// The pattern playing, the one asked for (-1 none), LIVE on or not, then each pattern: 1 with a trig, else 0
		std::vector<int> patterns{pattern, askedPattern(), live() ? 1 : 0};
		for(int i = 0; i < SeqPatterns; ++i)
		{
			const auto& q = m_edited->pattern(i);
			bool trigs = false;
			for(int t = 0; t < Tracks && !trigs; ++t)
				for(int s = 0; s < q.trackLength[static_cast<size_t>(t)] && !trigs; ++s)
					trigs = q.step(t, s).trig;
			patterns.push_back(trigs ? 1 : 0);
		}
		if(resend || patterns != m_pushPatterns)
		{
			m_pushLink->send({"/lockstep/patterns", patterns});
			m_pushPatterns = std::move(patterns);
		}
		std::vector<int> view{pattern, track, p.trackLength[static_cast<size_t>(track)]};
		for(int s = 0; s < PadSteps; ++s)
		{
			const auto& step = p.step(track, s);
			view.push_back(step.trig ? step.velocity : 0);
		}
		if(resend || view != m_pushView)
		{
			m_pushLink->send({"/lockstep/view", view});
			m_pushView = std::move(view);
		}
		int play = playingStep(track);
		if(play >= PadSteps)
			play = -1;
		if(resend || play != m_pushPlay)
		{
			m_pushLink->send({"/lockstep/play", {play}});
			m_pushPlay = play;
		}
	}

	bool Processor::loadSample(const int _track, const juce::File& _file, juce::String& _error)
	{
		auto result = readSampleFile(_file);
		if(const auto* error = std::get_if<std::string>(&result))
		{
			_error = juce::String::fromUTF8(error->c_str());
			return false;
		}
		m_samples[static_cast<size_t>(_track)] = std::make_unique<Sample>(std::move(std::get<Sample>(result)));
		m_sampleRefs[static_cast<size_t>(_track)] = SampleLibrary::fingerprintOf(_file);
		publishSample(_track);
		return true;
	}

	namespace
	{
		// SOPHIE's sounds, searched once: the editor asks which one a Track holds at every frame
		const std::array<std::array<uint8_t, sophie::MachineSlots>, sophie::Sounds>& sophieSounds()
		{
			static const auto sounds = []
			{
				std::array<std::array<uint8_t, sophie::MachineSlots>, sophie::Sounds> s{};
				for(int i = 0; i < sophie::Sounds; ++i)
					s[static_cast<size_t>(i)] = sophie::soundValues(i);
				return s;
			}();
			return sounds;
		}
	}

	void Processor::setSophieSound(const int _track, const int _sound)
	{
		const auto& values = sophieSounds()[static_cast<size_t>(std::clamp(_sound, 0, sophie::Sounds - 1))];
		auto& p = m_tracks[static_cast<size_t>(_track)];
		for(size_t i = 0; i < values.size(); ++i)
		{
			auto* value = p.values[i];
			value->beginChangeGesture();
			*value = values[i];
			value->endChangeGesture();
		}
	}

	int Processor::sophieSound(const int _track) const
	{
		const auto& p = m_tracks[static_cast<size_t>(_track)];
		for(int s = 0; s < sophie::Sounds; ++s)
		{
			const auto& values = sophieSounds()[static_cast<size_t>(s)];
			bool same = true;
			for(size_t i = 0; i < values.size() && same; ++i)
				same = p.values[i]->get() == values[i];
			if(same)
				return s;
		}
		return -1;
	}

	bool Processor::loadLibrarySample(const int _track, const juce::String& _fingerprint, juce::String& _error)
	{
		if(const int slot = factorySlotOf(_fingerprint))
		{
			auto sample = factorySample(*m_library, slot);
			if(!sample)
			{
				_error = "FACTORY BANK NOT IN THE LOCKER";
				return false;
			}
			m_samples[static_cast<size_t>(_track)] = std::make_unique<Sample>(std::move(*sample));
			m_sampleRefs[static_cast<size_t>(_track)] = factoryRef(slot);
			publishSample(_track);
			return true;
		}
		if(const auto* entry = m_sampleLibrary->find(_fingerprint))
			return loadSample(_track, entry->file, _error);
		// IN THIS SET: another Track's copy
		if(const int from = slotHolding(_fingerprint); from >= 0)
		{
			if(from != _track)
			{
				m_samples[static_cast<size_t>(_track)] = std::make_unique<Sample>(*m_samples[static_cast<size_t>(from)]);
				m_sampleRefs[static_cast<size_t>(_track)] = _fingerprint;
				publishSample(_track);
			}
			return true;
		}
		_error = "No sample of the Locker has fingerprint " + _fingerprint;
		return false;
	}

	namespace
	{
		// The samples sample Locks name in every instance of the process, by fingerprint: each loaded once while one
		// holds it
		struct SharedLockSamples
		{
			std::mutex mutex;
			std::map<uint64_t, std::weak_ptr<const Sample>> samples;
		};
		SharedLockSamples& sharedLockSamples()
		{
			static SharedLockSamples shared;
			return shared;
		}
	}

	bool Processor::lockSample(const int _pattern, const int _track, const int _step, const juce::String& _fingerprint,
		const juce::String& _name, const bool _layer)
	{
		// A FACTORY sample by its slot, 1 to 32, which a hash of 16 hex digits is not in practice
		const int factory = factorySlotOf(_fingerprint);
		const uint64_t fingerprint = factory ? static_cast<uint64_t>(factory)
			: SampleLibrary::fingerprintValue(_fingerprint);
		if(!fingerprint)
			return false;
		m_lockNames[fingerprint] = _name;
		editSequencer([&](Sequencer& _s) { _s.editPattern(_pattern).setLock(_track, _step,
			_layer ? SampleLayerLock : SampleLock, 0, fingerprint); });
		return true;
	}

	// The Locker's sample of _fingerprint: FACTORY's, a source's file, or IN THIS SET's copy; null where none is
	std::shared_ptr<const Sample> Processor::lockerSample(const uint64_t _fingerprint) const
	{
		if(_fingerprint <= static_cast<uint64_t>(FactorySlots))
		{
			auto sample = factorySample(*m_library, static_cast<int>(_fingerprint));
			return sample ? std::make_shared<const Sample>(std::move(*sample)) : nullptr;
		}
		const auto text = SampleLibrary::fingerprintText(_fingerprint);
		if(const auto* entry = m_sampleLibrary->find(text))
		{
			auto result = readSampleFile(entry->file);
			if(auto* sample = std::get_if<Sample>(&result))
				return std::make_shared<const Sample>(std::move(*sample));
			return nullptr;
		}
		if(const int from = slotHolding(text); from >= 0)
			return std::make_shared<const Sample>(*m_samples[static_cast<size_t>(from)]);
		return nullptr;
	}

	void Processor::takeLockSamples()
	{
		if(!m_lockSamplesDue && m_lockGeneration == m_sampleLibrary->generation())
			return;
		m_lockSamplesDue = false;
		m_lockGeneration = m_sampleLibrary->generation();
		std::set<uint64_t> named;
		for(int p = 0; p < SeqPatterns; ++p)
		{
			const auto& pattern = m_edited->pattern(p);
			for(int t = 0; t < SeqTracks; ++t)
				for(int s = 0; s < SeqSteps; ++s)
				{
					const auto* l = pattern.locks(t, s);
					for(int k = 0; l && k < pattern.step(t, s).lockCount; ++k)
						if(isSampleLock(l[k].parameter))
							named.insert(l[k].sample);
				}
		}
		bool added = false;
		juce::StringArray missing;
		auto& shared = sharedLockSamples();
		for(const uint64_t fingerprint : named)
		{
			if(m_lockSamples.count(fingerprint))
				continue;
			std::shared_ptr<const Sample> sample;
			{
				const std::lock_guard<std::mutex> lock(shared.mutex);
				if(const auto it = shared.samples.find(fingerprint); it != shared.samples.end())
					sample = it->second.lock();
			}
			if(!sample)
				sample = lockerSample(fingerprint);
			if(!sample)
			{
				const auto name = m_lockNames.find(fingerprint);
				missing.add(name != m_lockNames.end() && name->second.isNotEmpty() ? name->second
					: SampleLibrary::fingerprintText(fingerprint));
				continue;
			}
			{
				const std::lock_guard<std::mutex> lock(shared.mutex);
				shared.samples[fingerprint] = sample;
			}
			m_lockSamples[fingerprint] = std::move(sample);
			added = true;
		}
		if(added)
		{
			auto table = std::make_unique<LockTable>();
			for(const auto& [fingerprint, sample] : m_lockSamples)
				table->emplace_back(fingerprint, sample.get());
			m_lockTable.store(table.get(), std::memory_order_release);
			m_lockTables.push_back(std::move(table));
		}
		// Missing once the Locker's scan is known, which its end calls this again for (its generation moves); noticed
		// when that list changes
		if(!m_sampleLibrary->known())
		{
			if(!missing.isEmpty())
				m_sampleLibrary->scanOnce();
			return;
		}
		if(missing != m_missingSamples)
		{
			m_missingSamples = missing;
			if(!missing.isEmpty())
				notice(juce::String(missing.size()) + (missing.size() == 1 ? " SAMPLE MISSING" : " SAMPLES MISSING"),
					missing.joinIntoString(", "));
		}
	}

	void Processor::hitSample(const int _track, const uint64_t _sample, const bool _layer)
	{
		const auto* table = m_lockTable.load(std::memory_order_acquire);
		if(!table)
			return;
		const auto& s = *table;
		const auto it = std::lower_bound(s.begin(), s.end(), _sample,
			[](const std::pair<uint64_t, const Sample*>& _e, const uint64_t _f) { return _e.first < _f; });
		// A sample not loaded: the Track's own
		if(it == s.end() || it->first != _sample)
			return;
		if(_layer)
			m_engine->lockLayerSample(_track, it->second);
		else
			m_engine->lockSample(_track, it->second);
	}

	int Processor::slotHolding(const juce::String& _fingerprint) const
	{
		for(size_t t = 0; t < m_samples.size(); ++t)
			if(m_samples[t] && _fingerprint.isNotEmpty() && m_sampleRefs[t] == _fingerprint)
				return static_cast<int>(t);
		return -1;
	}

	bool Processor::auditionSample(const juce::File& _file, juce::String& _error)
	{
		auto result = readSampleFile(_file);
		if(const auto* error = std::get_if<std::string>(&result))
		{
			_error = juce::String::fromUTF8(error->c_str());
			return false;
		}
		m_auditioned = std::make_unique<Sample>(std::move(std::get<Sample>(result)));
		sendAudition();
		return true;
	}

	bool Processor::auditionFactorySample(const int _slot, juce::String& _error)
	{
		auto sample = factorySample(*m_library, _slot);
		if(!sample)
		{
			_error = "FACTORY BANK NOT IN THE LOCKER";
			return false;
		}
		m_auditioned = std::make_unique<Sample>(std::move(*sample));
		sendAudition();
		return true;
	}

	const std::vector<SampleLibrary::Entry>& Processor::factorySamples()
	{
		if(m_factoryGeneration != m_sampleLibrary->generation())
		{
			m_factoryGeneration = m_sampleLibrary->generation();
			m_factoryDressed = m_factorySamples;
			for(auto& e : m_factoryDressed)
				m_sampleLibrary->dress(e);
		}
		return m_factoryDressed;
	}

	bool Processor::removeFactory()
	{
		if(!m_libraryFromWords || !LockerImport::wordsFile(dataFolder()).deleteFile())
			return false;
		m_factorySamples.clear();
		m_factoryDressed.clear();
		return true;
	}

	int64_t Processor::factoryBytes() const
	{
		const auto words = LockerImport::wordsFile(dataFolder());
		return m_libraryFromWords && words.existsAsFile() ? words.getSize() : 0;
	}

	const std::vector<SampleLibrary::Entry>& Processor::setSamples()
	{
		// Rebuilt only when what it is made of changes, so that the editor's references stay
		m_sampleLibrary->scanOnce();
		const bool known = m_sampleLibrary->known();
		juce::String key(known ? static_cast<int>(m_sampleLibrary->generation()) : -1);
		for(const auto& ref : m_sampleRefs)
			key << "/" << ref;
		if(key == m_setKey)
			return m_setSamples;
		m_setKey = key;
		m_setSamples.clear();
		for(size_t t = 0; known && t < m_samples.size(); ++t)
		{
			const auto& sample = m_samples[t];
			const auto& ref = m_sampleRefs[t];
			const auto listed = [&](const SampleLibrary::Entry& _e) { return _e.fingerprint == ref; };
			if(!sample || ref.isEmpty() || factorySlotOf(ref) || m_sampleLibrary->find(ref)
				|| std::any_of(m_setSamples.begin(), m_setSamples.end(), listed))
				continue;
			SampleLibrary::Entry e;
			e.name = juce::String::fromUTF8(sample->name.c_str());
			e.folder = SampleLibrary::SetFolder;
			e.length = static_cast<int64_t>(sample->pcm.size());
			e.rate = sample->rate;
			e.channels = 1;
			e.bytes = 2 * e.length;
			e.fingerprint = ref;
			e.type = SampleLibrary::guessType(e.name);
			m_setSamples.push_back(e);
		}
		return m_setSamples;
	}

	bool Processor::auditionSetSample(const juce::String& _fingerprint, juce::String& _error)
	{
		const int t = slotHolding(_fingerprint);
		if(t < 0)
		{
			_error = "No Track holds that sample any more";
			return false;
		}
		m_auditioned = std::make_unique<Sample>(*m_samples[static_cast<size_t>(t)]);
		sendAudition();
		return true;
	}

	bool Processor::keepInLocker(const juce::String& _fingerprint, juce::String& _error)
	{
		const int t = slotHolding(_fingerprint);
		if(t < 0)
		{
			_error = "No Track holds that sample any more";
			return false;
		}
		const auto& sample = *m_samples[static_cast<size_t>(t)];
		// Its 16-bit values at its rate, as the state keeps them: a WAV of the Locker's own
		const auto folder = SampleLibrary::importedFolder(dataFolder()).getChildFile("From sets");
		auto name = juce::File::createLegalFileName(juce::String::fromUTF8(sample.name.c_str())).upToLastOccurrenceOf(".",
			false, false);
		if(name.isEmpty())
			name = "Sample";
		const auto file = folder.getNonexistentChildFile(name, ".wav", false);
		{
			juce::AudioBuffer<float> buffer(1, static_cast<int>(sample.pcm.size()));
			for(size_t n = 0; n < sample.pcm.size(); ++n)
				buffer.setSample(0, static_cast<int>(n), static_cast<float>(sample.pcm[n]) / 32768.0f);
			juce::WavAudioFormat wav;
			std::unique_ptr<juce::AudioFormatWriter> writer;
			if(folder.createDirectory().wasOk())
			{
				// The writer owns the stream once made; the stream is ours until then
				auto stream = std::make_unique<juce::FileOutputStream>(file);
				if(stream->openedOk())
					writer.reset(wav.createWriterFor(stream.get(), sample.rate, 1, 16, {}, 0));
				if(writer)
					stream.release();
			}
			const bool written = writer && writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
			writer.reset();
			if(!written)
			{
				file.deleteFile();
				_error = "The sample could not be written to " + folder.getFullPathName();
				return false;
			}
		}
		const auto fingerprint = SampleLibrary::fingerprintOf(file);
		if(!m_sampleLibrary->addSource(SampleLibrary::Kind::Imported, folder, "FROM SETS"))
		{
			_error = "The Locker's list could not be written";
			return false;
		}
		for(size_t i = 0; i < m_sampleRefs.size(); ++i)
			if(m_sampleRefs[i] == _fingerprint)
				m_sampleRefs[i] = fingerprint;
		// The set's state names the Tracks' samples: the host saves it again
		updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
		return true;
	}

	void Processor::stopAudition()
	{
		// An empty sample's mail: the audio thread plays none
		m_auditionBox.post(SampleMail{});
		m_auditionProgress.store(-1, std::memory_order_relaxed);
		pruneSamples();
	}

	// m_auditioned to the audio thread, which plays it from its next block
	void Processor::sendAudition()
	{
		SampleMail mail;
		mail.sample = *m_auditioned;
		m_auditionBox.post(std::move(mail));
		pruneSamples();
	}

	juce::String Processor::sampleName(const int _track) const
	{
		const auto& sample = m_samples[static_cast<size_t>(_track)];
		if(sample)
			return juce::String::fromUTF8(sample->name.c_str());
		// A factory sample whose bank this instrument's Locker lacks: the Track is silent, and says why
		if(const int slot = factorySlotOf(m_sampleRefs[static_cast<size_t>(_track)]))
			return "Factory " + juce::String(slot).paddedLeft('0', 2) + ", not in the Locker";
		return {};
	}

	void Processor::clearSample(const int _track)
	{
		m_samples[static_cast<size_t>(_track)].reset();
		m_sampleRefs[static_cast<size_t>(_track)].clear();
		publishSample(_track);
	}

	void Processor::setSlices(const int _track, const Slices& _slices)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		Slices s;
		std::vector<uint32_t> marks(_slices.marks.begin(), _slices.marks.begin() + juce::jlimit(0, Slices::Max - 1,
			_slices.count));
		std::sort(marks.begin(), marks.end());
		marks.erase(std::unique(marks.begin(), marks.end()), marks.end());
		marks.erase(std::remove(marks.begin(), marks.end(), 0u), marks.end());
		s.count = static_cast<int>(marks.size());
		std::copy(marks.begin(), marks.end(), s.marks.begin());
		auto& held = m_slices[static_cast<size_t>(juce::jlimit(0, Tracks - 1, _track))];
		if(held == s)
			return;
		held = s;
		publishSlices(_track);
		// The set's state keeps them: the host saves it again
		updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
	}

	void Processor::setRytmEnd(const int _track, const bool _on)
	{
		auto& held = m_rytmEnds[static_cast<size_t>(juce::jlimit(0, Tracks - 1, _track))];
		if(held.exchange(_on, std::memory_order_relaxed) == _on)
			return;
		updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
	}

	bool Processor::rytmEndIn(const juce::XmlElement& _xml, const int _track)
	{
		return _xml.getBoolAttribute(juce::String::formatted("t%02d_rytmEnd", _track + 1));
	}

	std::array<bool, Tracks> Processor::rytmEnds() const
	{
		std::array<bool, Tracks> ends{};
		for(int t = 0; t < Tracks; ++t)
			ends[static_cast<size_t>(t)] = rytmEnd(t);
		return ends;
	}

	// The Track's slices in their mailbox, as publishSample's
	void Processor::publishSlices(const int _track)
	{
		const auto t = static_cast<size_t>(_track);
		m_sliceBox[t].post(m_slices[t]);
	}

	Slices Processor::slicesIn(const juce::XmlElement& _xml, const int _track)
	{
		Slices s;
		const auto id = juce::String::formatted("t%02d_slices", _track + 1);
		for(const auto& mark : juce::StringArray::fromTokens(_xml.getStringAttribute(id), false))
		{
			const auto frame = mark.getLargeIntValue();
			if(s.count < Slices::Max - 1 && frame > 0 && frame <= std::numeric_limits<uint32_t>::max()
				&& (s.count == 0 || frame > s.marks[static_cast<size_t>(s.count - 1)]))
				s.marks[static_cast<size_t>(s.count++)] = static_cast<uint32_t>(frame);
		}
		return s;
	}

	// A copy of the Track's sample, an empty one for none, in its mailbox. One the audio thread had not taken yet goes at
	// once; one it took, once it has given the engine that one
	void Processor::publishSample(const int _track)
	{
		const auto t = static_cast<size_t>(_track);
		SampleMail mail;
		if(m_samples[t])
			mail.sample = *m_samples[t];
		mail.hash = sampleHash(m_samples[t].get());
		holdSource(&mail.sample);
		m_sampleBox[t].post(std::move(mail));
		pruneSamples();
	}

	void Processor::holdSource(const Sample* _sample)
	{
		if(_sample && _sample->source
			&& std::find(m_heldSources.begin(), m_heldSources.end(), _sample->source) == m_heldSources.end())
			m_heldSources.push_back(_sample->source);
	}

	// Audio thread (or prepareToPlay): the engine reads _sample's source until the Track's next one, which this holds; the
	// one it replaces the message thread holds too, so that letting it go here frees nothing
	void Processor::giveSample(const int _track, const Sample* _sample)
	{
		if(!isLayerSlot(_track))
			m_engine->setSample(_track, _sample);
		else
			m_engine->setLayerSample(trackOfSlot(_track), _sample);
		m_engineSources[static_cast<size_t>(_track)] = _sample ? _sample->source : nullptr;
	}

	void Processor::pruneSamples()
	{
		// A source only this list holds: no Sample, mail, Kit or engine has it
		m_heldSources.erase(std::remove_if(m_heldSources.begin(), m_heldSources.end(),
			[](const auto& _s) { return _s.use_count() == 1; }), m_heldSources.end());
		for(auto& box : m_sampleBox)
			box.prune();
		m_auditionBox.prune();
	}

	std::shared_ptr<Library> Processor::readLibrary(bool& _fromWords)
	{
		// Nothing leaves the constructor: the words the Locker keeps (ticket 20), else an image found, else the
		// sampled words are the house's, or silence
		std::shared_ptr<Library> library;
		_fromWords = false;
		try
		{
			ImageWords words;
			if(LockerImport::readWords(LockerImport::wordsFile(dataFolder()), words))
			{
				library = std::make_shared<Library>(words);
				_fromWords = true;
			}
		}
		catch(const std::exception&)
		{
		}
		try
		{
			if(!library)
			{
				const auto image = Library::findFlashImage(
					dataFolder().getChildFile("roms").getFullPathName().toStdString());
				library = image.empty() ? std::make_shared<Library>() : std::make_shared<Library>(image);
			}
		}
		catch(const std::exception&)
		{
			library = std::make_shared<Library>();
		}
		// FMD CHORD's waves from the user's Model:Cycles OS in the roms folder, else it plays silence
		try
		{
			const auto file = dataFolder().getChildFile("roms").getChildFile(Library::ChordSection3Name);
			library->chord = Library::loadChordWaves(std::filesystem::path(file.getFullPathName().toWideCharPointer()));
		}
		catch(const std::exception&)
		{
		}
		return library;
	}

	std::shared_ptr<Library> Processor::sharedLibrary(bool& _fromWords)
	{
		try
		{
			LockerImport::takeOldWords(dataFolder());
		}
		catch(const std::exception&)
		{
		}
		// What it is read from: the data folder, the Locker's words, the roms folder's files, each by its size and
		// time (where md::fw::findFlashImage looks besides, a process does not see change)
		const auto data = dataFolder();
		juce::String source = data.getFullPathName();
		const auto stamp = [&source](const juce::File& _file)
		{
			source << "|" << _file.getFileName() << "," << _file.getSize() << ","
				<< _file.getLastModificationTime().toMilliseconds();
		};
		stamp(LockerImport::wordsFile(data));
		auto roms = data.getChildFile("roms").findChildFiles(juce::File::findFiles, false);
		roms.sort();
		for(const auto& file : roms)
			stamp(file);

		static std::mutex mutex;
		static juce::String readFrom;
		static std::weak_ptr<Library> read;
		static bool readFromWords = false;
		const std::lock_guard lock(mutex);
		if(auto library = read.lock(); library && readFrom == source)
		{
			_fromWords = readFromWords;
			return library;
		}
		auto library = readLibrary(_fromWords);
		readFrom = source;
		read = library;
		readFromWords = _fromWords;
		return library;
	}

	juce::File Processor::dataFolder()
	{
		// As the stack's: GEARMULATOR_DATA_ROOT in place of Documents, which tests set to a folder of their own
		const auto* root = std::getenv("GEARMULATOR_DATA_ROOT");
		const auto base = root && *root ? juce::File(juce::String::fromUTF8(root))
			: juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
		return base.getChildFile("c0remusic").getChildFile(ED_DRUMS_NAME);
	}

	juce::File Processor::legacyDataFolder()
	{
		return dataFolder().getSiblingFile("Elektron Drums Dev");
	}

	bool Processor::migrateData(const juce::File& _from, const juce::File& _to)
	{
		const auto mark = _to.getChildFile(MigratedMark);
		if(!_from.isDirectory())
			return true;
		// The mark's first line names _from, each other one a file that could not be copied, which a later load tries
		// alone: a mark of one line, nothing more
		juce::StringArray paths;
		if(mark.existsAsFile())
		{
			mark.readLines(paths);
			paths.remove(0);
			paths.removeEmptyStrings();
			if(paths.isEmpty())
				return true;
		}
		else
			for(const auto& file : _from.findChildFiles(juce::File::findFiles, true, "*", juce::File::FollowSymlinks::no))
				paths.add(file.getRelativePathFrom(_from));
		juce::StringArray failed;
		for(const auto& path : paths)
		{
			const auto file = _from.getChildFile(path), target = _to.getChildFile(path);
			if(!file.existsAsFile() || target.exists())
				continue;
			if(!target.getParentDirectory().createDirectory().wasOk() || !file.copyFileTo(target))
				failed.add(path);
		}
		failed.insert(0, _from.getFullPathName());
		return _to.createDirectory().wasOk() && mark.replaceWithText(failed.joinIntoString("\n") + "\n")
			&& failed.size() == 1;
	}

	bool Processor::addToLocker(const juce::File& _folder, const bool _copy)
	{
		std::set<juce::String> known;
		for(const auto& e : m_sampleLibrary->entries())
			known.insert(e.fingerprint);
		// A copy in a folder of its own under Imported, named after the folder imported
		const auto copy = _copy ? SampleLibrary::importedFolder(dataFolder()).getNonexistentChildFile(
			juce::File::createLegalFileName(_folder.getFileName()), {}, true) : juce::File();
		return m_import->start(_folder, std::move(known), copy);
	}

	bool Processor::takeLockerImport()
	{
		if(!m_import->take(m_lastImport))
			return false;
		const auto& r = m_lastImport;
		if(r.copy != juce::File() && r.copied > 0)
			m_sampleLibrary->addSource(SampleLibrary::Kind::Imported, r.copy, r.folder.getFileName());
		else if(r.copy != juce::File())
			r.copy.deleteRecursively();	// the folder addToLocker made, which nothing was copied into
		else if(r.copy == juce::File() && r.audio > r.known)
			m_sampleLibrary->addSource(SampleLibrary::Kind::Linked, r.folder);
		// The Kits found, each into the first empty Slot of the Bank, under its own name; what Lockstep lacks of them said
		followKits();
		auto& taken = m_lastImport;
		int slot = 0;
		uint64_t written = 0;
		for(const auto& found : taken.kits)
		{
			while(slot < KitSlots && !m_kits->slot(slot).empty())
				++slot;
			if(slot == KitSlots)
			{
				taken.notTaken.add(found.name + ": not taken, no empty Slot left among the Kits");
				continue;
			}
			const auto kit = machineFiles::kitOf(found, m_machines, taken.notTaken);
			if(!m_kits->write(slot, *kit))
			{
				taken.notTaken.add(found.name + ": not taken, Slot " + juce::String(slot + 1) + " could not be written");
				continue;
			}
			m_kits->follow();
			taken.kitSlots.push_back(slot);
			written |= uint64_t{1} << slot;
		}
		if(written)
			prepareKits(written);
		for(const auto& line : taken.notTaken)
			juce::Logger::writeToLog("Import: " + line);
		++m_imports;
		return true;
	}

	void Processor::timerCallback()
	{
		if(m_reread.exchange(false))
			tellHostAll();
		syncRelays(false);
		pruneSamples();
		takeLive();
		serviceCompanion();
		takeKitSwitch();
		m_sampleLibrary->update();
		takeLockSamples();
		takeLockerImport();
		if(++m_kitFollow >= 10)
		{
			followKits();
			m_sampleLibrary->follow();
			m_trackSounds->follow();
		}
	}

	// Values changed in bulk (a state, a Kit, a machine's defaults): the relays follow them silently, then the host reads
	// every value again
	void Processor::tellHostAll()
	{
		syncRelays(true);
		updateHostDisplay(ChangeDetails().withProgramChanged(true));
	}

	// The host's turns of the relays, to the Track shown's parameters, silently: as MoDule's, the host learns nothing of
	// what follows a parameter, and nothing locks. The Track relay first, which says where the others go. Audio thread
	void Processor::takeRelays()
	{
		auto& track = m_relays[parameters::TrackRelay];
		if(const float v = track.parameter->getValue(); v != track.taken.load(std::memory_order_relaxed))
		{
			track.taken.store(v, std::memory_order_relaxed);
			setShownTrack(juce::roundToInt(track.parameter->convertFrom0to1(v)) - 1);
		}
		const auto& targets = m_relayTargets[static_cast<size_t>(shownTrack())];
		for(size_t r = 0; r < m_relays.size(); ++r)
		{
			auto& relay = m_relays[r];
			const float v = relay.parameter->getValue();
			if(r == parameters::TrackRelay || v == relay.taken.load(std::memory_order_relaxed))
				continue;
			relay.taken.store(v, std::memory_order_relaxed);
			// A step held on the companion (ticket 24): a Lock of the steps held, for the timer, and the Kit untouched;
			// a parameter that takes no Lock is set as ever
			if(m_holding.load(std::memory_order_acquire)
				&& m_locks.target(targets[r]->getParameterIndex()).kind != LockKind::None)
			{
				const auto* p = targets[r];
				const juce::AbstractFifo::ScopedWrite write(m_hostLockFifo, 1);
				if(write.blockSize1 > 0)
					m_hostLocks[static_cast<size_t>(write.startIndex1)] = {HeldSteps, shownTrack(), -1,
						p->getParameterIndex(), p->convertFrom0to1(v)};
				continue;
			}
			static_cast<juce::AudioProcessorParameter&>(*targets[r]).setValue(v);
			// A turn on Push is a controller's move: LIVE records it on the parameter it moved
			liveHostChange(targets[r]->getParameterIndex(), v);
		}
	}

	// The Track shown's values to the relays: the timer's, and before the host reads every value again (_reread). As
	// MoDule's (Controller::syncRelays, measured in Live 12.2.1 by its ticket 34): when the Track shown changes, the
	// relays reach the host as edits without a gesture, so that Push shows the new Track's values; otherwise silently,
	// since as an edit Live would take a relay for the parameter last touched in the editor, and as a re-read write
	// every parameter of its panel while it records; nothing as the instrument loads. A relay the host turned that the
	// audio thread has not taken yet waits, so that a turn is never undone
	void Processor::syncRelays(const bool _reread)
	{
		const int shown = shownTrack();
		// A step held on the companion (ticket 24): the relays show its Locks, else the Kit's values, as the hold
		// starts, and are left to the turns while it lasts; they reach the host as edits as a hold starts and ends, so
		// that Push shows them
		const std::array<int, 3>* hold = nullptr;
		for(const auto& h : m_pushHolds)
			if(h[1] == shown)
			{
				hold = &h;
				break;
			}
		const int holdKey = hold ? ((*hold)[0] * Tracks + (*hold)[1]) * SeqSteps + (*hold)[2] : -1;
		if(hold && holdKey == m_relaysHold && shown == m_relaysTrack && !_reread)
			return;
		const bool edits = (shown != m_relaysTrack || holdKey != m_relaysHold) && !_reread;
		m_relaysTrack = shown;
		m_relaysHold = holdKey;
		const auto valueOf = [&](const size_t _r)
		{
			const auto* target = m_relayTargets[static_cast<size_t>(shown)][_r];
			if(hold)
			{
				const auto& p = m_edited->pattern((*hold)[0]);
				const auto* locks = p.locks(shown, (*hold)[2]);
				for(int i = 0; locks && i < p.step(shown, (*hold)[2]).lockCount; ++i)
					if(locks[i].parameter == target->getParameterIndex())
						return target->convertTo0to1(locks[i].value);
			}
			return target->getValue();
		};
		for(size_t r = 0; r < m_relays.size(); ++r)
		{
			auto& relay = m_relays[r];
			auto& p = static_cast<juce::AudioProcessorParameter&>(*relay.parameter);
			const float taken = relay.taken.load(std::memory_order_relaxed);
			if(p.getValue() != taken)
				continue;
			const float v = r == parameters::TrackRelay ? relay.parameter->convertTo0to1(static_cast<float>(shown + 1))
				: valueOf(r);
			// A skewed range (an LFO's rate) may not give back the bit it was set to
			if(std::abs(v - taken) <= 1e-6f)
				continue;
			if(edits)
				p.setValueNotifyingHost(v);
			else
				p.setValue(v);
			relay.taken.store(p.getValue(), std::memory_order_relaxed);
		}
	}

	bool Processor::isBusesLayoutSupported(const BusesLayout& _layout) const
	{
		if(!_layout.inputBuses.isEmpty() || _layout.outputBuses.size() != Outputs)
			return false;
		if(_layout.outputBuses[0] != juce::AudioChannelSet::stereo())
			return false;
		for(int b = 1; b < _layout.outputBuses.size(); ++b)
		{
			const auto& set = _layout.outputBuses[b];
			if(set != juce::AudioChannelSet::stereo() && !set.isDisabled())
				return false;
		}
		return true;
	}

	void Processor::prepareToPlay(const double _sampleRate, const int)
	{
		m_engine = playableRate(_sampleRate) ? std::make_unique<Engine>(*m_library, _sampleRate) : nullptr;
		m_rate = m_engine ? _sampleRate : SampleRate;
		setLatencySamples(m_engine ? m_engine->hitDelay() : 0);
		// A new engine knows nothing yet, and holds no family's chain
		for(auto* w : m_watched)
			w->due = true;
		m_dirty.store(AllDirty, std::memory_order_release);
		m_engineFamily.fill(Family::Off);
		// ... no Lock, and the Tracks' samples, which a mail still on its way gives it again
		m_locks.forgetAll();
		m_now = 0;
		if(m_engine)
		{
			for(int t = 0; t < SampleSlots; ++t)
			{
				const auto* sample = m_samples[static_cast<size_t>(t)].get();
				holdSource(sample);
				giveSample(t, sample);
			}
			for(int t = 0; t < Tracks; ++t)
				m_engine->setSlices(t, m_slices[static_cast<size_t>(t)]);
		}
		else
			m_engineSources.fill(nullptr);
		for(int t = 0; t < SampleSlots; ++t)
			m_engineSampleHash[static_cast<size_t>(t)] = sampleHash(m_samples[static_cast<size_t>(t)].get());
	}

	// The Tracks' and the shared effects' parameters to the engine: at each block, and where a pattern's Kit loads
	void Processor::syncSound(const bool _hostIsTruth)
	{
		auto& e = *m_engine;
		// What changed since the last block, every Track where a state gave the values (or a parameter would not tell)
		uint32_t dirty = m_dirty.exchange(0, std::memory_order_acquire);
		if(_hostIsTruth || !m_allMarked)
			dirty = AllDirty;
		for(int t = 0; t < Tracks; ++t)
		{
			auto& p = m_tracks[static_cast<size_t>(t)];
			bool give = (dirty & trackDirty(t)) != 0;

			const int choice = p.machine->getIndex();
			const auto& machine = m_machines[static_cast<size_t>(choice)];
			e.setMachine(t, machine);
			// The engine has just loaded the family's chain (Engine::setMachine): the parameters' is compared with it
			auto& engineFamily = m_engineFamily[static_cast<size_t>(t)];
			if(machine.family != Family::Off && machine.family != engineFamily)
			{
				engineFamily = machine.family;
				m_chainHeld[static_cast<size_t>(t)] = parameters::valuesOf(parameters::familyChain(machine));
				p.chain[0].due = true;
				give = true;
			}
			// Machine 1-8 move to a new machine's defaults, which the host reads, unless a state gave them; a machine of
			// another family brings its family's chain, which the chain's parameters take in the same way
			if(choice != m_machineSeen[static_cast<size_t>(t)])
			{
				give = true;
				m_machineSeen[static_cast<size_t>(t)] = choice;
				auto& family = m_chainFamily[static_cast<size_t>(t)];
				const bool newChain = machine.family != Family::Off && machine.family != family;
				if(newChain)
					family = machine.family;
				if(!_hostIsTruth)
				{
					for(int i = 0; i < MachineParameters; ++i)
						setQuietly(*p.values[static_cast<size_t>(i)], static_cast<float>(e.parameter(t, i)));
					if(newChain)
					{
						const auto chain = parameters::valuesOf(parameters::familyChain(machine));
						for(size_t i = 0; i < chain.size(); ++i)
							setQuietly(*p.chain[i].parameter, static_cast<float>(chain[i]));
					}
					m_reread = true;
				}
			}
			if(!give)
				continue;
			PlayedValues played{*this};
			giveTrack(e, t, p, played, &m_chainHeld[static_cast<size_t>(t)]);
			// Where the Track sounds and what it cuts: the Track's, not its sound's (soundSuffix)
			e.setOutput(t, p.output->get());
			e.setChokes(t, static_cast<uint32_t>(p.chokes->get()));
		}
		if(dirty & SharedDirty)
			syncShared();
	}

	void Processor::sync(const bool _hostIsTruth)
	{
		auto& e = *m_engine;
		syncSound(_hostIsTruth);

		double bpm = m_tempo->get();
		juce::Optional<double> quarters;
		if(auto* playHead = getPlayHead())
			if(const auto position = playHead->getPosition())
			{
				if(const auto hostBpm = position->getBpm(); hostBpm && std::isfinite(*hostBpm))
					bpm = *hostBpm;
				if(position->getIsPlaying())
					quarters = position->getPpqPosition();
			}
		e.setTempo(bpm);
		// A transport that stands still leaves the LFOs running on at the tempo, as the machines' run without their sequencer
		m_blockBpm = bpm;
		m_blockPlaying = quarters && std::isfinite(*quarters);
		m_blockQuarters = m_blockPlaying ? *quarters : 0.0;
		if(m_blockPlaying)
			e.setPosition(*quarters);
	}

	void Processor::syncShared()
	{
		auto& e = *m_engine;
		auto& fx = e.sends();
		const auto byte = [](const Watched& _w) { return static_cast<uint8_t>(_w.integer()); };
		for(size_t i = 0; i < m_sources.size(); ++i)
			if(m_sources[i].changed())
				fx.setSource(i == 0 ? Send::Delay : Send::Reverb, static_cast<SendSource>(m_sources[i].integer()));
		for(size_t i = 0; i < m_sendOutputs.size(); ++i)
			if(m_sendOutputs[i].changed())
				fx.setOutput(static_cast<Send>(i), m_sendOutputs[i].integer());
		for(size_t i = 0; i < m_echo.size(); ++i)
			if(m_echo[i].changed())
				fx.setEcho(static_cast<int>(i), byte(m_echo[i]));
		for(size_t i = 0; i < m_gateBox.size(); ++i)
			if(m_gateBox[i].changed())
				fx.setGateBox(static_cast<int>(i), byte(m_gateBox[i]));
		for(size_t i = 0; i < m_syntaktDelay.size(); ++i)
			if(m_syntaktDelay[i].changed())
				fx.setSyntaktDelay(static_cast<int>(i), byte(m_syntaktDelay[i]));
		for(size_t i = 0; i < m_syntaktReverb.size(); ++i)
			if(m_syntaktReverb[i].changed())
				fx.setSyntaktReverb(static_cast<int>(i), byte(m_syntaktReverb[i]));
		if(m_syntaktDelaySend.changed())
			fx.setSyntaktDelaySend(byte(m_syntaktDelaySend));
		if(m_syntaktDelayVolume.changed())
			fx.setSyntaktDelayVolume(byte(m_syntaktDelayVolume));
		if(m_delayFree.changed())
			fx.setDelayFree(m_delayFree.value());
		for(size_t i = 0; i < m_chorus.size(); ++i)
			if(m_chorus[i].changed())
				fx.setChorus(static_cast<int>(i), byte(m_chorus[i]));
		for(size_t i = 0; i < m_phaser.size(); ++i)
			if(m_phaser[i].changed())
				fx.setPhaser(static_cast<int>(i), byte(m_phaser[i]));
		if(m_dp4SampleHold.changed())
			fx.setPhaser(PhaserDp4SampleHold, byte(m_dp4SampleHold));
		if(m_chorusType.changed())
			fx.setChorus(ChorusType, byte(m_chorusType));
		if(m_chorusXOver.changed())
			fx.setChorus(ChorusXOver, byte(m_chorusXOver));
		for(size_t i = 0; i < m_chorusDt2.size(); ++i)
			if(m_chorusDt2[i].changed())
				fx.setChorus(ChorusDt2Depth + static_cast<int>(i), byte(m_chorusDt2[i]));
		for(size_t i = 0; i < m_dense.size(); ++i)
			if(m_dense[i].changed())
				fx.setDense(static_cast<int>(i), byte(m_dense[i]));
		if(m_delayNote.changed())
			fx.setDelayNote(parameters::delayNoteQuarters(m_delayNote.integer()));
		if(m_delaySync.changed())
			fx.setDelaySync(m_delaySync.integer() != 0);
		for(size_t i = 0; i < m_lfoSync.size(); ++i)
		{
			const Send send = i == 0 ? Send::Chorus : Send::Phaser;
			if(m_lfoNote[i].changed())
				fx.setLfoNote(send, parameters::lfoNoteQuarters(m_lfoNote[i].integer()));
			if(m_lfoSync[i].changed())
				fx.setLfoSync(send, m_lfoSync[i].integer() != 0);
		}
		// The bytes before On: a master that comes on settles at them
		for(size_t i = 0; i < m_master.size(); ++i)
			if(m_master[i].changed())
				e.master().set(static_cast<int>(i), byte(m_master[i]));
		if(m_masterModel.changed())
			e.master().setAnalog(m_masterModel.integer() != 0);
		if(m_masterOn.changed())
			e.setMasterOn(m_masterOn.integer() != 0);
		if(m_oversampling.changed())
			e.setOversampling(1 << m_oversampling.integer());
	}

	void Processor::processBlock(juce::AudioBuffer<float>& _buffer, juce::MidiBuffer& _midi)
	{
		const CpuTimer cpu(m_cpu, _buffer.getNumSamples(), getSampleRate());
		juce::ScopedNoDenormals noDenormals;
		takeRelays();
		if(!m_engine)
		{
			_buffer.clear();
			m_preparedRetired.blockDone();
			return;
		}
		const uint32_t serial = m_stateSerial.load(std::memory_order_acquire);
		sync(serial != m_stateSeen);
		m_stateSeen = serial;

		// The sequencer published last, which carries on from where the one it replaces stands, copied out before that
		// one goes back to the message thread
		if(m_sequencers->fresh())
		{
			const auto playback = m_sequencers->reading().playback();
			m_sequencers->move();
			m_sequencers->reading().takePlayback(playback);
		}
		auto& sequencer = m_sequencers->reading();

		// The samples published since the last block
		for(size_t t = 0; t < m_sampleBox.size(); ++t)
			m_sampleBox[t].take([this, t](SampleMail& _mail)
			{
				giveSample(static_cast<int>(t), _mail.sample.pcm.empty() ? nullptr : &_mail.sample);
				m_engineSampleHash[t] = _mail.hash;
			});
		for(int t = 0; t < Tracks; ++t)
			m_engine->setLayerRytmEnd(t, m_rytmEnds[static_cast<size_t>(t)].load(std::memory_order_relaxed));
		for(size_t t = 0; t < m_sliceBox.size(); ++t)
			m_sliceBox[t].take([this, t](const Slices& _slices) { m_engine->setSlices(static_cast<int>(t), _slices); });
		m_auditionBox.take([this](SampleMail& _mail)
		{
			m_auditionPlaying = _mail.sample.pcm.empty() ? nullptr : &_mail.sample;
			m_auditionAt = 0;
		});

		// A pattern asked for by the parameter or a program change
		if(const int asked = m_pattern->get() - 1; asked != m_patternAsked)
		{
			m_patternAsked = asked;
			sequencer.requestPattern(asked);
		}
		for(const auto metadata : _midi)
			if(metadata.numBytes >= 2 && (metadata.data[0] & 0xf0) == 0xc0)
				sequencer.requestPattern(metadata.data[1]);
		if(m_chainAsked.exchange(false))
			sequencer.requestChain();

		const int count = _buffer.getNumSamples();
		Transport transport;
		transport.playing = m_blockPlaying;
		transport.quarters = m_blockQuarters;
		transport.bpm = m_blockBpm;
		transport.sampleRate = m_rate;
		transport.length = count;
		sequencer.process(transport, m_events);
		// Another pattern that began in the block (one asked for while stopped included) loads its Kit there, read ahead
		// (prepareKits)
		const PreparedKit* kitAhead = nullptr;
		int kitAt = m_events.patternStart;
		if(const int slot = sequencer.pattern(sequencer.currentPattern()).kit; kitAt >= 0 && KitBank::valid(slot))
			kitAhead = m_prepared[static_cast<size_t>(slot)].load(std::memory_order_acquire);
		if(!kitAhead)
			kitAt = -1;

		// A bus the host took has two channels, in the buses' order
		int channel = 0;
		for(int b = 0; b < Outputs; ++b)
		{
			const auto* bus = getBus(false, b);
			const bool on = bus && bus->isEnabled();
			for(size_t c = 0; c < 2; ++c)
				m_outputs[2 * static_cast<size_t>(b) + c] = on ? _buffer.getWritePointer(channel++) : nullptr;
		}
		const auto outputs = m_outputs;

		const auto renderTo = [&](const int _sample, int& _done)
		{
			if(_sample <= _done)
				return;
			m_engine->render(m_outputs.data(), _sample - _done);
			for(size_t c = 0; c < m_outputs.size(); ++c)
				if(m_outputs[c])
					m_outputs[c] += _sample - _done;
			_done = _sample;
		};
		// The slides' steps on the way, each at its sample, before an event at the same one
		const auto upTo = [&](const int _sample, int& _done)
		{
			for(;;)
			{
				const int64_t step = m_locks.nextSlideStep();
				if(step > m_now + _sample)
					break;
				renderTo(static_cast<int>(step - m_now), _done);
				m_locks.stepSlides(step, *this);
			}
			renderTo(_sample, _done);
		};

		int done = 0;
		int next = 0;	// the sequencer's next event, before a host's note at the same sample
		// The pattern's Kit, before the events at its sample
		const auto kitUpTo = [&](const int _sample)
		{
			if(kitAt < 0 || kitAt > _sample)
				return;
			upTo(kitAt, done);
			switchKit(*kitAhead);
			kitAt = -1;
		};
		const auto eventsUpTo = [&](const int _sample)
		{
			for(; next < m_events.count && static_cast<int>(m_events.events[next].offset) <= _sample; ++next)
			{
				kitUpTo(static_cast<int>(m_events.events[next].offset));
				upTo(static_cast<int>(m_events.events[next].offset), done);
				applyEvent(m_events.events[next], m_now + m_events.events[next].offset);
			}
		};
		for(const auto metadata : _midi)
		{
			// The bytes as they are: a MidiMessage would allocate for a long SysEx
			if(metadata.numBytes < 3)
				continue;
			const int status = metadata.data[0] & 0xf0;
			const int track = metadata.data[1] - FirstNote;
			const int velocity = metadata.data[2];
			// Notes 124-127: the Push companion's hello, which plays nothing
			if(status == 0x90 && velocity > 0 && metadata.data[1] >= PushHello::FirstNote)
			{
				if(const int port = m_pushHello.note(metadata.data[1], velocity))
					m_pushHelloPort.store(port, std::memory_order_release);
				continue;
			}
			if((status != 0x90 && status != 0x80) || track < 0 || track >= Tracks)
				continue;
			const int at = std::clamp(metadata.samplePosition, 0, count);
			eventsUpTo(at);
			kitUpTo(at);
			upTo(at, done);
			if(status == 0x90 && velocity > 0)
			{
				releaseLocks(track);
				m_engine->noteOn(track, velocity);
				m_hostNotes.fetch_add(1, std::memory_order_relaxed);
				// LIVE: the note to the timer, as a trig of the step nearest; a full queue drops it
				int step = 0, timing = 0;
				if(m_live.load(std::memory_order_relaxed) && sequencer.nearestStep(track,
					m_blockQuarters + at * m_blockBpm / (60.0 * m_rate), step, timing))
				{
					const juce::AbstractFifo::ScopedWrite write(m_liveFifo, 1);
					if(write.blockSize1 > 0)
						m_liveNotes[static_cast<size_t>(write.startIndex1)] = {static_cast<uint8_t>(sequencer.currentPattern()),
							static_cast<uint8_t>(track), static_cast<uint8_t>(step), static_cast<uint8_t>(velocity),
							static_cast<int8_t>(timing)};
				}
			}
			else
			{
				m_engine->noteOff(track);
			}
		}
		eventsUpTo(count);
		kitUpTo(count);
		upTo(count, done);
		m_now += count;

		// The audition on Main, its values as they are, at its rate by a line between two
		if(m_auditionPlaying && outputs[0] && outputs[1])
		{
			const auto& pcm = m_auditionPlaying->pcm;
			const double step = m_auditionPlaying->rate / m_rate;
			constexpr float Gain = 0.7f / 32768.0f;
			for(int n = 0; n < count; ++n, m_auditionAt += step)
			{
				const auto i = static_cast<size_t>(m_auditionAt);
				if(i + 1 >= pcm.size())
				{
					m_auditionPlaying = nullptr;
					break;
				}
				const float frac = static_cast<float>(m_auditionAt - static_cast<double>(i));
				const float x = (static_cast<float>(pcm[i]) + frac * static_cast<float>(pcm[i + 1] - pcm[i])) * Gain;
				outputs[0][n] += x;
				outputs[1][n] += x;
			}
		}
		m_auditionProgress.store(m_auditionPlaying ? static_cast<float>(m_auditionAt
			/ static_cast<double>(m_auditionPlaying->pcm.size())) : -1.0f, std::memory_order_relaxed);

		// What the editor shows: the peaks fall 20 dB a second, 10^-1 of the gain
		const float fall = static_cast<float>(std::pow(10.0, -count / m_rate));
		for(size_t b = 0; b < m_outputPeak.size(); ++b)
		{
			float peak = 0;
			for(size_t c = 2 * b; c < 2 * b + 2; ++c)
				if(const float* x = outputs[c])
					for(int n = 0; n < count; ++n)
						peak = std::max(peak, std::abs(x[n]));
			m_outputPeak[b].store(std::max(peak, m_outputPeak[b].load(std::memory_order_relaxed) * fall),
				std::memory_order_relaxed);
		}
		for(size_t t = 0; t < m_trackPeak.size(); ++t)
			m_trackPeak[t].store(std::max(m_engine->takePeak(static_cast<int>(t)),
				m_trackPeak[t].load(std::memory_order_relaxed) * fall), std::memory_order_relaxed);
		for(int s = 0; s < SendCount; ++s)
			m_returnPeak[static_cast<size_t>(s)].store(m_engine->sends().peak(static_cast<Send>(s)),
				std::memory_order_relaxed);
		m_reduction.store(m_masterOn.integer() ? m_engine->master().reduction() : 0.0f, std::memory_order_relaxed);
		for(int t = 0; t < Tracks; ++t)
			m_playingStep[static_cast<size_t>(t)].store(sequencer.stepAt(t, m_blockQuarters), std::memory_order_relaxed);
		m_currentPattern.store(sequencer.currentPattern(), std::memory_order_relaxed);
		m_askedPattern.store(sequencer.requestedPattern(), std::memory_order_relaxed);
		for(int t = 0; t < Tracks; ++t)
			m_playingRowStep[static_cast<size_t>(t)].store(sequencer.stepSinceStart(t, m_blockQuarters),
				std::memory_order_relaxed);
		m_chainSlot.store(sequencer.chainSlot(), std::memory_order_relaxed);
		m_chainPass.store(static_cast<int>(sequencer.pass()), std::memory_order_relaxed);
		m_fillPlaying.store(sequencer.fillPlaying(), std::memory_order_relaxed);
		m_liveTracks.store(m_engine->liveTracks(), std::memory_order_relaxed);
		// After the Kit read ahead it may have loaded: the message thread frees a replaced one once it sees this
		m_preparedRetired.blockDone();
	}

	// The parameters by ID, all but the relays or a Kit's, and the Tracks' samples, in elements of their own
	void Processor::writeSound(juce::XmlElement& _xml, const bool _all) const
	{
		for(auto* parameter : getParameters())
			if(auto* p = dynamic_cast<juce::RangedAudioParameter*>(parameter))
				if((_all && !isRelay(p->getParameterIndex())) || isKitParameter(p->getParameterIndex()))
					_xml.setAttribute(p->getParameterID(), p->convertFrom0to1(p->getValue()));
		for(int t = 0; t < SampleSlots; ++t)
			if(auto* element = writeSample(_xml, t))
				element->setAttribute("track", trackOfSlot(t));
		// The Tracks' slices (ticket 12 of the v2 map), their marks in frames; none, nothing written
		for(int t = 0; t < Tracks; ++t)
			if(const auto& s = m_slices[static_cast<size_t>(t)]; s.count)
				_xml.setAttribute(juce::String::formatted("t%02d_slices", t + 1), slicesText(s));
		// The layers that end as the Rytm's (ticket 21); the others, nothing written
		for(int t = 0; t < Tracks; ++t)
			if(rytmEnd(t))
				_xml.setAttribute(juce::String::formatted("t%02d_rytmEnd", t + 1), 1);
	}

	juce::String Processor::slicesText(const Slices& _slices)
	{
		juce::StringArray marks;
		for(int i = 0; i < _slices.count; ++i)
			marks.add(juce::String(static_cast<juce::int64>(_slices.marks[static_cast<size_t>(i)])));
		return marks.joinIntoString(" ");
	}

	// The Track's sample as a child of _xml: its copy, which file of the Library it is beside it; a factory sample only
	// its slot, so that no factory audio is written, and kept without the image that plays it. nullptr for none. A
	// layer's sample is a "layerSample" element, which a state or Kit made before it does not have
	juce::XmlElement* Processor::writeSample(juce::XmlElement& _xml, const int _track) const
	{
		const auto t = static_cast<size_t>(_track);
		const auto& sample = m_samples[t];
		const char* tag = isLayerSlot(_track) ? "layerSample" : "sample";
		if(const int slot = factorySlotOf(m_sampleRefs[t]))
		{
			auto* element = _xml.createNewChildElement(tag);
			element->setAttribute("factory", slot);
			return element;
		}
		if(!sample)
			return nullptr;
		const auto bytes = sampleToBytes(*sample);
		auto* element = _xml.createNewChildElement(tag);
		element->setAttribute("name", juce::String::fromUTF8(sample->name.c_str()));
		if(m_sampleRefs[t].isNotEmpty())
			element->setAttribute("fingerprint", m_sampleRefs[t]);
		element->addTextElement(juce::MemoryBlock(bytes.data(), bytes.size()).toBase64Encoding());
		return element;
	}

	// What writeSample wrote: the sample, nullptr for none or a factory one without the image; its reference in _ref
	std::unique_ptr<Sample> Processor::readSample(const juce::XmlElement& _element, juce::String& _ref) const
	{
		_ref.clear();
		if(_element.hasAttribute("factory"))
		{
			const int slot = factorySlot(_element.getIntAttribute("factory"));
			if(!slot)
				return nullptr;
			_ref = factoryRef(slot);
			auto sample = factorySample(*m_library, slot);
			return sample ? std::make_unique<Sample>(std::move(*sample)) : nullptr;
		}
		juce::MemoryBlock bytes;
		if(!bytes.fromBase64Encoding(_element.getAllSubText()))
			return nullptr;
		auto read = sampleFromBytes(static_cast<const uint8_t*>(bytes.getData()), bytes.getSize());
		if(!read)
			return nullptr;
		_ref = _element.getStringAttribute("fingerprint");
		return std::make_unique<Sample>(std::move(*read));
	}

	// A state of a version before 5 or a Kit before 3 (_state false) whose Track played ROM-n plays the Sampler, which
	// choiceOf gives it, on factory slot n: Machine 1-8 are the same knobs of the same ROM player; Machine 9-12 the
	// Sampler's defaults (its 12-bit grain), which ROM-n had none of; the Track's sample element, a reference to the slot
	void Processor::takeRoms(juce::XmlElement& _xml, const bool _state) const
	{
		const int version = _xml.getIntAttribute("version");
		if(_state ? version >= 5 : version >= 3)
			return;
		const auto defaults = allDefaults(Sampler);
		for(int t = 0; t < Tracks; ++t)
		{
			const auto prefix = juce::String::formatted("t%02d_", t + 1);
			if(!_xml.hasAttribute(prefix + "machine"))
				continue;
			const int slot = romSlot(storedMachine(_xml.getIntAttribute(prefix + "machine"), version, _state));
			if(!slot)
				continue;
			for(int i = 8; i < vintage::SamplerParameters; ++i)
				_xml.setAttribute(prefix + "m" + juce::String(i + 1), defaults[static_cast<size_t>(i)]);
			for(auto* element = _xml.getChildByName("sample"); element; )
			{
				auto* next = element->getNextElementWithTagName("sample");
				if(element->getIntAttribute("track", -1) == t)
				{
					// A Library file's: the log and the editor say which, to load it again from the Library
					if(const auto fingerprint = element->getStringAttribute("fingerprint"); fingerprint.isNotEmpty())
						notice("Track " + juce::String(t + 1) + ": sample " + element->getStringAttribute("name")
							+ " replaced by Factory " + juce::String(slot).paddedLeft('0', 2), "fingerprint " + fingerprint);
					_xml.removeChildElement(element, true);
				}
				element = next;
			}
			auto* element = _xml.createNewChildElement("sample");
			element->setAttribute("track", t);
			element->setAttribute("factory", slot);
		}
	}

	void Processor::notice(const juce::String& _text, const juce::String& _detail) const
	{
		if(m_noticesGiven.contains(_text))
			return;
		m_noticesGiven.add(_text);
		m_notices.add(_text);
		juce::Logger::writeToLog(_text + " (" + _detail + ")");
	}

	juce::StringArray Processor::takeNotices()
	{
		return std::exchange(m_notices, {});
	}

	// A state of a version before 6 or a Kit before 4 (_state false) played a Syntakt Track's Machine k at its voice's
	// index k - 1, which Machine k no longer is (syntaktSlotOf): each value goes where it plays now, the voice's HOLD into
	// Machine 9, OVERDRIVE, which it did not reach, off; an LFO aimed at Machine 1-8 of a Syntakt Track follows its value,
	// one on HOLD at Machine 9; so do a state's Locks (takePageOrderLocks). The voice gets the words it got. A Track
	// sound's Kit (_sound its Track) holds that Track alone: an LFO aimed at another follows the machine the set plays there
	void Processor::takePageOrder(juce::XmlElement& _xml, const bool _state, const int _sound) const
	{
		// The versions that brought page order, as takeRoms names its own: a later version must not run this again
		const int version = _xml.getIntAttribute("version");
		if(_state ? version >= 6 : version >= 4)
			return;
		std::array<bool, Tracks> syntakt{};
		for(int t = 0; t < Tracks; ++t)
		{
			const auto machine = _sound >= 0 && t != _sound
				? m_machines[static_cast<size_t>(m_tracks[static_cast<size_t>(t)].machine->getIndex())]
				: machineIn(_xml, t, _state);
			syntakt[static_cast<size_t>(t)] = machine.family == Family::Syntakt;
		}
		for(int t = 0; t < Tracks; ++t)
		{
			if(!syntakt[static_cast<size_t>(t)])
				continue;
			const auto prefix = juce::String::formatted("t%02d_m", t + 1);
			std::array<juce::String, 8> old;
			for(int i = 0; i < 8; ++i)
			{
				old[static_cast<size_t>(i)] = _xml.getStringAttribute(prefix + juce::String(i + 1));
				_xml.removeAttribute(prefix + juce::String(i + 1));
			}
			_xml.setAttribute(prefix + "9", 0);
			for(int i = 0; i < 8; ++i)
				if(old[static_cast<size_t>(i)].isNotEmpty())
					_xml.setAttribute(prefix + juce::String(syntaktSlotOf(i) + 1), old[static_cast<size_t>(i)]);
			_xml.setAttribute(prefix + "8", 0);
		}
		for(int t = 0; t < Tracks; ++t)
			for(int l = 1; l <= 2; ++l)
			{
				const auto id = juce::String::formatted("t%02d_lfo%d_", t + 1, l);
				const int aimed = juce::roundToInt(_xml.getDoubleAttribute(id + "track"));
				const int target = juce::roundToInt(_xml.getDoubleAttribute(id + "target"));
				const int track = aimed > 0 && aimed <= Tracks ? aimed - 1 : t;
				if(!syntakt[static_cast<size_t>(track)] || target < static_cast<int>(LfoTarget::Machine1)
					|| target > static_cast<int>(LfoTarget::Machine8))
					continue;
				const int slot = syntaktSlotOf(target - static_cast<int>(LfoTarget::Machine1));
				_xml.setAttribute(id + "target", static_cast<int>(machineTarget(slot)));
			}
		if(!_state)
			return;
		for(auto* pattern : _xml.getChildWithTagNameIterator("pattern"))
			takePageOrderLocks(*pattern, [&](const int _track) { return syntakt[static_cast<size_t>(_track)]; });
	}

	void Processor::takeGrain(juce::XmlElement& _xml, const bool _state, const int _sound) const
	{
		// The versions that brought the thirds, as literals: a later version must not run this again
		const int version = _xml.getIntAttribute("version");
		if(_state ? version >= 7 : version >= 5)
			return;
		for(int t = 0; t < Tracks; ++t)
		{
			if(_sound >= 0 && t != _sound)
				continue;
			if(!(machineIn(_xml, t, _state) == Sampler))
				continue;
			const auto id = juce::String::formatted("t%02d_m9", t + 1);
			if(!_xml.hasAttribute(id))
				continue;
			const bool vintage = _xml.getIntAttribute(id) >= 64;
			_xml.setAttribute(id, static_cast<int>(vintage::GrainValues[vintage ? 1 : 0]));
		}
	}

	// A state of a version before 8 or a Kit before 6 played the CLEAN grain's MODE SLICE as ONESHOT (ticket 12 of the
	// v2 map, which ports SLICE): such a Track's MODE, and a state's Locks of it, become ONESHOT, which they played
	void Processor::takeSliceMode(juce::XmlElement& _xml, const bool _state, const int _sound) const
	{
		// The versions that brought SLICE, as literals: a later version must not run this again
		const int version = _xml.getIntAttribute("version");
		if(_state ? version >= 8 : version >= 6)
			return;
		const auto slice = [](const double _plain)
		{
			return Dt2Player::modeOf(juce::jlimit(0, 127, juce::roundToInt(_plain))) == Dt2Player::SliceMode;
		};
		std::array<bool, Tracks> clean{};
		for(int t = 0; t < Tracks; ++t)
		{
			if(_sound >= 0 && t != _sound)
				continue;
			const auto grain = juce::String::formatted("t%02d_m%d", t + 1, vintage::GrainSlot + 1);
			clean[static_cast<size_t>(t)] = machineIn(_xml, t, _state) == Sampler && _xml.hasAttribute(grain)
				&& vintage::isDt2(_xml.getIntAttribute(grain));
			const auto mode = juce::String::formatted("t%02d_m%d", t + 1, Dt2Player::Mode + 1);
			if(clean[static_cast<size_t>(t)] && slice(_xml.getDoubleAttribute(mode)))
				_xml.setAttribute(mode, 0);
		}
		if(!_state)
			return;
		for(auto* pattern : _xml.getChildWithTagNameIterator("pattern"))
		{
			// A pattern that loads a Kit at its start plays that Kit's machines, as takePageOrderLocks reads them
			auto onClean = clean;
			if(const int slot = pattern->getIntAttribute("kit", -1); KitBank::valid(slot))
				if(const auto kit = readKit(slot))
					for(int t = 0; t < Tracks; ++t)
					{
						const auto grain = juce::String::formatted("t%02d_m%d", t + 1, vintage::GrainSlot + 1);
						onClean[static_cast<size_t>(t)] = machineIn(*kit, t, false) == Sampler
							&& kit->hasAttribute(grain) && vintage::isDt2(kit->getIntAttribute(grain));
					}
			for(auto* step : pattern->getChildWithTagNameIterator("step"))
			{
				juce::StringArray locks;
				bool moved = false;
				for(const auto& pair : juce::StringArray::fromTokens(step->getStringAttribute("locks"), false))
				{
					const int colon = pair.indexOfChar(':');
					const int parameter = colon > 0 ? pair.substring(0, colon).getIntValue() : -1;
					if(parameter >= 0 && parameter < m_locks.size())
					{
						const auto& target = m_locks.target(parameter);
						const float value = std::strtof(pair.substring(colon + 1).toRawUTF8(), nullptr);
						if(target.kind == LockKind::Machine && target.a == Dt2Player::Mode
							&& onClean[static_cast<size_t>(target.track)] && slice(value * 127))
						{
							locks.add(juce::String(parameter) + ":0");
							moved = true;
							continue;
						}
					}
					locks.add(pair);
				}
				if(moved)
					step->setAttribute("locks", locks.joinIntoString(" "));
			}
		}
	}

	int Processor::kitMachine(const int _slot, const int _track) const
	{
		const auto& s = kitSlot(_slot);
		if(s.empty())
			return -1;
		const int stored = s.machines[static_cast<size_t>(_track)];
		if(stored < 0)
			return defaultMachine(m_machines, _track);
		const auto m = storedMachine(stored, s.version, false);
		const auto it = std::find(m_machines.begin(), m_machines.end(), m);
		return it == m_machines.end() ? -1 : static_cast<int>(it - m_machines.begin());
	}

	// The machine _xml (a state's if _state, else a Kit's) puts Track _track on, as readSound reads it: one it lacks the
	// parameter's default
	Machine Processor::machineIn(const juce::XmlElement& _xml, const int _track, const bool _state) const
	{
		const auto id = juce::String::formatted("t%02d_machine", _track + 1);
		if(!_xml.hasAttribute(id))
			return m_machines[static_cast<size_t>(defaultMachine(m_machines, _track))];
		return storedMachine(_xml.getIntAttribute(id), _xml.getIntAttribute("version"), _state);
	}

	// A pattern of before page order (takePageOrder), its Locks on Machine 1-8 of a Track _syntakt says played a Syntakt
	// machine there: each on the Machine that plays its value now. A pattern that loads a Kit at its start, the Kit's
	// machines
	void Processor::takePageOrderLocks(juce::XmlElement& _pattern, const std::function<bool(int)>& _syntakt) const
	{
		std::unique_ptr<juce::XmlElement> kit;
		if(const int slot = _pattern.getIntAttribute("kit", -1); KitBank::valid(slot))
			kit = readKit(slot);
		const auto syntakt = [&](const int _track)
		{
			return kit ? machineIn(*kit, _track, false).family == Family::Syntakt : _syntakt(_track);
		};
		for(auto* step : _pattern.getChildWithTagNameIterator("step"))
		{
			juce::StringArray locks;
			for(const auto& pair : juce::StringArray::fromTokens(step->getStringAttribute("locks"), false))
			{
				const int colon = pair.indexOfChar(':');
				const int parameter = colon > 0 ? pair.substring(0, colon).getIntValue() : -1;
				if(parameter < 0 || parameter >= m_locks.size())
				{
					locks.add(pair);
					continue;
				}
				const auto& target = m_locks.target(parameter);
				if(target.kind != LockKind::Machine || target.a >= 8 || !syntakt(target.track))
				{
					locks.add(pair);
					continue;
				}
				const auto* moved = m_tracks[static_cast<size_t>(target.track)].values[static_cast<size_t>(syntaktSlotOf(target.a))];
				locks.add(juce::String(moved->getParameterIndex()) + pair.substring(colon));
			}
			if(!locks.isEmpty())
				step->setAttribute("locks", locks.joinIntoString(" "));
		}
	}

	void Processor::getStateInformation(juce::MemoryBlock& _data)
	{
		juce::XmlElement xml("ElektronDrums");
		// 2: ticket 18's parameters; the format is the same, every parameter by ID. 3: the Sampler last of Machine's
		// choices, the Tracks' samples and the patterns, in elements of their own. The Kit played's Slot since ticket 19.
		// 4: Machine's choices without the Machinedrum's INP, CTR, MID and RAM machines, OPEN DRUM's after the Sampler.
		// 5: without the ROM machines, a factory sample a Track's reference to it (writeSample). 6: a Syntakt machine's
		// Machine 1-8 in its SYN page's order (takePageOrder)
		xml.setAttribute("version", StateVersion);
		writeSound(xml, true);
		xml.setAttribute("kit", m_kitSlot);
		// The Tracks' colours, a digit each
		juce::String colours;
		for(const auto c : m_colours)
			colours << static_cast<int>(c);
		xml.setAttribute("colours", colours);
		for(int i = 0; i < SeqPatterns; ++i)
			if(auto pattern = patternXml(m_edited->pattern(i), i))
				xml.addChildElement(pattern.release());
		xml.addChildElement(sequencerXml(*m_edited, chainSlot() >= 0 || m_chainAsked.load()).release());
		// What the sample Locks' samples are called, should they go missing
		if(!m_lockNames.empty())
		{
			auto* names = xml.createNewChildElement("lockSamples");
			for(const auto& [fingerprint, name] : m_lockNames)
			{
				auto* sample = names->createNewChildElement("sample");
				sample->setAttribute("fingerprint", SampleLibrary::fingerprintText(fingerprint));
				sample->setAttribute("name", name);
			}
		}

		// The XML compressed with JUCE's zlib, behind its header: the 128 patterns' steps repeat, a few hundred kB of
		// text in a full set (readState reads it, and the uncompressed XML of before)
		const auto text = xml.toString(juce::XmlElement::TextFormat().singleLine().withoutHeader());
		const auto bytes = text.getNumBytesAsUTF8();
		juce::MemoryOutputStream out(_data, false);
		out.writeInt(StateMagic);
		out.writeInt(StateFormat);
		out.writeInt(static_cast<int>(bytes));
		{
			juce::GZIPCompressorOutputStream zip(out);
			zip.write(text.toRawUTF8(), bytes);
		}
	}

	std::unique_ptr<juce::XmlElement> Processor::readState(const void* _data, const int _size)
	{
		if(_size < 12)
			return getXmlFromBinary(_data, _size);
		juce::MemoryInputStream in(_data, static_cast<size_t>(_size), false);
		if(in.readInt() != StateMagic)
			return getXmlFromBinary(_data, _size);
		// A format to come is not this build's to read
		if(in.readInt() != StateFormat)
			return nullptr;
		// A full set's XML is about 26.5 MB: a header that claims ten times that is not a state of ours
		constexpr int MaxXmlBytes = 256 * 1024 * 1024;
		const int bytes = in.readInt();
		if(bytes <= 0 || bytes > MaxXmlBytes)
			return nullptr;
		juce::GZIPDecompressorInputStream unzip(&in, false);
		juce::MemoryBlock text;
		if(unzip.readIntoMemoryBlock(text, bytes) != static_cast<size_t>(bytes))
			return nullptr;
		return juce::parseXML(text.toString());
	}

	// What a state or a Kit gives: the parameters, all or a Kit's, and the Tracks' samples. Processing suspended
	// What syncSound gives the engine only where it changed, given again at the next block: the Track's values read
	// anew, from a state, a Kit or a Track sound
	void Processor::markDue(const int _track)
	{
		auto& p = m_tracks[static_cast<size_t>(_track)];
		p.chain[0].due = true;
		for(auto& lfo : p.lfo)
			lfo[0].due = true;
		for(auto& send : p.sends)
			send.due = true;
		p.accent.due = true;
		p.repeatSync.due = true;
		p.layer[0].due = true;
		m_dirty.fetch_or(trackDirty(_track), std::memory_order_release);
	}

	void Processor::readSound(const juce::XmlElement& _xml, const bool _all)
	{
		// No Lock outlives the state: the engine takes every value again at the next block
		m_locks.forgetAll();
		for(int t = 0; t < Tracks; ++t)
			markDue(t);
		// The relays follow the Track shown (syncRelays)
		const auto values = soundValues(_xml, _all);
		for(auto* parameter : getParameters())
			if(const int i = parameter->getParameterIndex(); dynamic_cast<juce::RangedAudioParameter*>(parameter)
				&& inSound(i, _all))
				parameter->setValue(values[static_cast<size_t>(i)]);

		// The samples the state holds, none else
		const auto samples = sampleElements(_xml);
		for(int t = 0; t < Processor::SampleSlots; ++t)
		{
			auto& sample = m_samples[static_cast<size_t>(t)];
			sample.reset();
			m_sampleRefs[static_cast<size_t>(t)].clear();
			if(samples[static_cast<size_t>(t)])
				sample = readSample(*samples[static_cast<size_t>(t)], m_sampleRefs[static_cast<size_t>(t)]);
			publishSample(t);
		}
		for(int t = 0; t < Tracks; ++t)
		{
			m_slices[static_cast<size_t>(t)] = slicesIn(_xml, t);
			publishSlices(t);
			m_rytmEnds[static_cast<size_t>(t)].store(rytmEndIn(_xml, t), std::memory_order_relaxed);
		}
	}

	void Processor::setStateInformation(const void* _data, const int _size)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		const auto xml = readState(_data, _size);
		if(!xml || !xml->hasTagName("ElektronDrums"))
			return;
		takeRoms(*xml, true);
		takePageOrder(*xml, true);
		takeGrain(*xml, true);
		takeSliceMode(*xml, true);
		// No block meanwhile: the audio thread sees the state whole
		suspendProcessing(true);
		readSound(*xml, true);
		for(int i = 0; i < SeqPatterns; ++i)
			m_edited->clearPattern(i);
		for(const auto* element : xml->getChildWithTagNameIterator("pattern"))
			if(const int i = element->getIntAttribute("index", -1); i >= 0 && i < SeqPatterns)
				readPattern(m_edited->editPattern(i), *element);
		if(readSequencer(*m_edited, xml->getChildByName("sequencer")))
			requestChain();
		m_lockNames.clear();
		if(const auto* names = xml->getChildByName("lockSamples"))
			for(const auto* sample : names->getChildWithTagNameIterator("sample"))
				if(const auto f = SampleLibrary::fingerprintValue(sample->getStringAttribute("fingerprint")))
					m_lockNames[f] = sample->getStringAttribute("name");
		publishSequencer();

		m_stateSerial.fetch_add(1, std::memory_order_acq_rel);
		suspendProcessing(false);
		tellHostAll();

		// A state without them, or a digit out of range: ivory
		const auto colours = xml->getStringAttribute("colours");
		for(int t = 0; t < Tracks; ++t)
		{
			const int c = t < colours.length() ? colours[t] - '0' : 0;
			m_colours[static_cast<size_t>(t)] = static_cast<uint8_t>(c >= 0 && c < TrackColours ? c : 0);
		}

		// The Kit played, compared from now on with what its Slot holds now
		const int slot = xml->getIntAttribute("kit", -1);
		m_kitSlot = KitBank::valid(slot) ? slot : -1;
		m_kits->follow();
		const auto kit = m_kitSlot < 0 ? nullptr : readKit(m_kitSlot);
		rememberKit(kit.get());
		prepareKits(~uint64_t{0});
	}

	void Processor::setTrackColour(const int _track, const int _colour)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		auto& c = m_colours[static_cast<size_t>(juce::jlimit(0, Tracks - 1, _track))];
		const auto to = static_cast<uint8_t>(juce::jlimit(0, TrackColours - 1, _colour));
		if(c == to)
			return;
		c = to;
		// The set's state keeps it: the host saves it again
		updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
	}

	// ---- the Kits ----

	// What the Slot played holds, to compare the sound with: _kit's values as readSound gives them (a missing one, its
	// default), nullptr for an empty Slot
	void Processor::rememberKit(const juce::XmlElement* _kit)
	{
		m_kitHeld = _kit != nullptr;
		m_kitValues.assign(m_kitParameter.size(), 0.0f);
		for(auto& s : m_kitSamples)
			s.reset();
		for(auto& r : m_kitRefs)
			r.clear();
		if(!_kit)
			return;
		m_kitValues = kitValuesOf(*_kit);
		const auto samples = sampleElements(*_kit);
		for(size_t t = 0; t < samples.size(); ++t)
			if(samples[t])
				m_kitSamples[t] = readSample(*samples[t], m_kitRefs[t]);
		for(int t = 0; t < Tracks; ++t)
		{
			m_kitSlices[static_cast<size_t>(t)] = slicesIn(*_kit, t);
			m_kitRytmEnds[static_cast<size_t>(t)] = rytmEndIn(*_kit, t);
		}
	}

	// A Slot's Kit as it plays: a Kit of a version before 3 on a ROM machine plays the Sampler (takeRoms)
	std::unique_ptr<juce::XmlElement> Processor::readKit(const int _slot) const
	{
		auto kit = m_kits->read(_slot);
		if(kit)
		{
			takeRoms(*kit, false);
			takePageOrder(*kit, false);
			takeGrain(*kit, false);
			takeSliceMode(*kit, false);
		}
		return kit;
	}

	std::vector<float> Processor::kitValuesOf(const juce::XmlElement& _kit) const
	{
		return soundValues(_kit, false);
	}

	bool Processor::inSound(const int _index, const bool _all) const
	{
		return !isRelay(_index) && (_all || isKitParameter(_index));
	}

	// What a state (_all) or a Kit gives the parameters, normalised by index; 0 for one it does not set:
	// - a parameter it lacks takes its default, one it holds that is not ours is not read;
	// - Machine's choice is in the list it was written with (choiceOf);
	// - one from before Delay Sync played its TIME: it keeps it, a new one starts synced;
	// - Machine 9-24, which one from before them lacks: the machine's own defaults;
	// - a chain it lacks is the one its machine's family brings, as the engine loads it
	std::vector<float> Processor::soundValues(const juce::XmlElement& _xml, const bool _all) const
	{
		const auto& all = getParameters();
		std::vector<float> values(static_cast<size_t>(all.size()), 0.0f);
		const auto set = [&](const juce::RangedAudioParameter& _p, const float _plain)
		{
			values[static_cast<size_t>(_p.getParameterIndex())] = _p.convertTo0to1(_plain);
		};
		for(auto* parameter : all)
		{
			const auto* p = dynamic_cast<juce::RangedAudioParameter*>(parameter);
			if(!p || !inSound(p->getParameterIndex(), _all))
				continue;
			if(_xml.hasAttribute(p->getParameterID()))
				set(*p, static_cast<float>(_xml.getDoubleAttribute(p->getParameterID())));
			else
				values[static_cast<size_t>(p->getParameterIndex())] = p->getDefaultValue();
		}
		if(const auto* sync = m_delaySync.parameter; !_xml.hasAttribute(sync->getParameterID())
			&& inSound(sync->getParameterIndex(), _all))
			set(*sync, 0.0f);
		const int version = _xml.getIntAttribute("version");
		for(const auto& p : m_tracks)
		{
			const auto& id = p.machine->getParameterID();
			if(_xml.hasAttribute(id))
				set(*p.machine, static_cast<float>(choiceOf(m_machines, _xml.getIntAttribute(id), version, _all)));
			const int choice = juce::roundToInt(p.machine->convertFrom0to1(values[static_cast<size_t>(
				p.machine->getParameterIndex())]));
			const auto& machine = m_machines[static_cast<size_t>(std::clamp(choice, 0,
				static_cast<int>(m_machines.size()) - 1))];
			const auto defaults = allDefaults(machine);
			for(size_t i = 8; i < p.values.size(); ++i)
				if(!_xml.hasAttribute(p.values[i]->getParameterID()))
					set(*p.values[i], static_cast<float>(defaults[i]));
			if(machine.family == Family::Off)
				continue;
			const auto chain = parameters::valuesOf(parameters::familyChain(machine));
			for(size_t i = 0; i < chain.size(); ++i)
				if(!_xml.hasAttribute(p.chain[i].parameter->getParameterID()))
					set(*p.chain[i].parameter, static_cast<float>(chain[i]));
		}
		return values;
	}

	void Processor::followKits()
	{
		m_kitFollow = 0;
		takeKitSwitch();
		const uint64_t changed = m_kits->follow();
		if(m_kitSlot >= 0 && (changed >> m_kitSlot) & 1)
		{
			const auto kit = readKit(m_kitSlot);
			rememberKit(kit.get());
		}
		if(changed)
			prepareKits(changed);
	}

	// The Slots the patterns load at their start, read ahead where they are not yet or their file changed (_changed, a
	// bit per Slot); the ones no pattern loads any more, given up. The replaced ones wait for the block that may read
	// them to end
	void Processor::prepareKits(const uint64_t _changed)
	{
		uint64_t used = 0;
		for(int i = 0; i < SeqPatterns; ++i)
			if(const int slot = m_edited->pattern(i).kit; KitBank::valid(slot))
				used |= uint64_t{1} << slot;
		for(int s = 0; s < KitSlots; ++s)
		{
			auto& owned = m_preparedKits[static_cast<size_t>(s)];
			const bool wanted = (used >> s) & 1;
			if(wanted && owned && !((_changed >> s) & 1))
				continue;
			if(!wanted && !owned)
				continue;
			std::unique_ptr<PreparedKit> kit;
			if(wanted)
				if(auto xml = readKit(s))
				{
					kit = std::make_unique<PreparedKit>();
					kit->slot = s;
					kit->values = kitValuesOf(*xml);
					const auto samples = sampleElements(*xml);
					for(size_t t = 0; t < samples.size(); ++t)
					{
						if(!samples[t])
							continue;
						kit->samples[t] = readSample(*samples[t], kit->refs[t]);
						kit->sampleHash[t] = sampleHash(kit->samples[t].get());
						holdSource(kit->samples[t].get());
					}
					for(int t = 0; t < Tracks; ++t)
					{
						kit->slices[static_cast<size_t>(t)] = slicesIn(*xml, t);
						kit->rytmEnds[static_cast<size_t>(t)] = rytmEndIn(*xml, t);
					}
					kit->xml = std::move(xml);
				}
			m_prepared[static_cast<size_t>(s)].store(kit.get(), std::memory_order_release);
			// Retired after the store: a block that still reads the old one ends past the count it takes
			m_preparedRetired.retire(std::move(owned));
			owned = std::move(kit);
		}
		// A block that read a replaced one has ended once one more is done than when it was replaced; the one it may have
		// loaded taken first, with the count read before
		const uint64_t done = m_preparedRetired.blocks();
		takeKitSwitch();
		m_preparedRetired.prune(done);
	}

	// The audio thread loaded a pattern's Kit: it is the Kit played, its samples the Tracks'
	void Processor::takeKitSwitch()
	{
		const auto* kit = m_kitSwitched.exchange(nullptr, std::memory_order_acq_rel);
		if(!kit)
			return;
		for(size_t t = 0; t < SampleSlots; ++t)
		{
			m_samples[t] = kit->samples[t] ? std::make_unique<Sample>(*kit->samples[t]) : nullptr;
			m_sampleRefs[t] = kit->refs[t];
		}
		// Again to the engine: a slice edit on its way when the Kit switched would otherwise outlast it
		m_slices = kit->slices;
		for(int t = 0; t < Tracks; ++t)
			publishSlices(t);
		m_kitSlot = kit->slot;
		rememberKit(kit->xml.get());
	}

	// Audio thread: the Kit's values where they differ, its samples where they do, as a state loads but within the
	// block, with nothing allocated: what the Tracks lock gives the Kit's values back, the host re-reads them
	void Processor::switchKit(const PreparedKit& _kit)
	{
		const auto& all = getParameters();
		for(size_t i = 0; i < _kit.values.size(); ++i)
			if(m_kitParameter[i] && all[static_cast<int>(i)]->getValue() != _kit.values[i])
				all[static_cast<int>(i)]->setValue(_kit.values[i]);
		syncSound(true);
		for(int t = 0; t < Tracks; ++t)
			releaseLocks(t);
		for(int t = 0; t < SampleSlots; ++t)
		{
			auto& hash = m_engineSampleHash[static_cast<size_t>(t)];
			if(hash == _kit.sampleHash[static_cast<size_t>(t)])
				continue;
			giveSample(t, _kit.samples[static_cast<size_t>(t)].get());
			hash = _kit.sampleHash[static_cast<size_t>(t)];
		}
		for(int t = 0; t < Tracks; ++t)
		{
			m_engine->setSlices(t, _kit.slices[static_cast<size_t>(t)]);
			m_rytmEnds[static_cast<size_t>(t)].store(_kit.rytmEnds[static_cast<size_t>(t)], std::memory_order_relaxed);
			m_engine->setLayerRytmEnd(t, _kit.rytmEnds[static_cast<size_t>(t)]);
		}
		m_kitSwitched.store(const_cast<PreparedKit*>(&_kit), std::memory_order_release);
		m_reread = true;
	}

	void Processor::setPatternKit(const int _pattern, const int _slot)
	{
		editSequencer([&](Sequencer& _s) { _s.editPattern(_pattern).kit = KitBank::valid(_slot) ? _slot : -1; });
		prepareKits(0);
	}

	bool Processor::exportKit(const int _slot, const juce::File& _file)
	{
		followKits();
		const auto kit = m_kits->read(_slot);
		return kit && KitBank::writeFile(_file, *kit);
	}

	bool Processor::importKit(const int _slot, const juce::File& _file)
	{
		const auto kit = KitBank::readFile(_file, KitBank::Tag);
		if(!kit || !m_kits->write(_slot, *kit))
			return false;
		followKits();
		return true;
	}

	namespace
	{
		constexpr const char* PatternTag = "ElektronDrumsPattern";
	}

	bool Processor::exportPattern(const int _pattern, const juce::File& _file) const
	{
		juce::XmlElement file(PatternTag);
		file.setAttribute("version", 2);	// 2: its Locks on a Syntakt machine's Machine 1-8 in page order
		if(auto pattern = patternXml(m_edited->pattern(_pattern), _pattern))
			file.addChildElement(pattern.release());
		return KitBank::writeFile(_file, file);
	}

	bool Processor::importPattern(const int _pattern, const juce::File& _file)
	{
		const auto file = KitBank::readFile(_file, PatternTag);
		if(!file)
			return false;
		auto* xml = file->getChildByName("pattern");
		// A pattern of before page order: its Locks where the Tracks' machines play them now
		if(xml && file->getIntAttribute("version") < 2)
			takePageOrderLocks(*xml, [this](const int _track)
			{
				return m_machines[static_cast<size_t>(m_tracks[static_cast<size_t>(_track)].machine->getIndex())].family
					== Family::Syntakt;
			});
		editSequencer([&](Sequencer& _s)
		{
			_s.clearPattern(_pattern);
			if(xml)
				readPattern(_s.editPattern(_pattern), *xml);
		});
		prepareKits(0);
		return true;
	}

	// ---- the factory's Kits and patterns (ticket 21) ----

	namespace
	{
		struct FactoryFile
		{
			juce::String name;
			const char* data = nullptr;
			int size = 0;
		};

		// The plug-in's factory files ending in _suffix, in their names' order: "01-boom-room" first
		std::vector<FactoryFile> factoryFiles(const char* _suffix)
		{
			std::vector<FactoryFile> files;
			for(int i = 0; i < FactoryAssets::namedResourceListSize; ++i)
			{
				const juce::String name = FactoryAssets::originalFilenames[i];
				if(!name.endsWith(_suffix))
					continue;
				FactoryFile f{name};
				f.data = FactoryAssets::getNamedResource(FactoryAssets::namedResourceList[i], f.size);
				files.push_back(f);
			}
			std::sort(files.begin(), files.end(),
				[](const FactoryFile& _a, const FactoryFile& _b) { return _a.name < _b.name; });
			return files;
		}
	}

	void Processor::writeFactorySamples()
	{
		const auto folder = SampleLibrary::importedFolder(dataFolder()).getChildFile("LOCKSTEP");
		bool written = folder.createDirectory().wasOk();
		for(const auto& f : factoryFiles(".flac"))
			written = written && folder.getChildFile(f.name).replaceWithData(f.data, static_cast<size_t>(f.size));
		// A write that failed takes the Locker it made away, so that the next open writes them all again
		if(!written)
			SampleLibrary::lockerFolder(dataFolder()).deleteRecursively();
	}

	void Processor::factoryStart(const bool _fillBank, const bool _fillSounds)
	{
		const auto kits = factoryFiles(".edkit"), patterns = factoryFiles(".edpattern");
		if(_fillSounds)
		{
			for(const auto& f : factoryFiles(TrackSounds::Extension))
				if(const auto sound = KitBank::readData(f.data, static_cast<size_t>(f.size), TrackSounds::Tag))
					m_trackSounds->write(*sound);
			m_trackSounds->follow();
		}
		std::unique_ptr<juce::XmlElement> first;
		// The Bank filled, every Kit; else the first alone, the Kit played
		const size_t read = _fillBank ? kits.size() : std::min<size_t>(kits.size(), 1);
		for(size_t i = 0; i < read && KitBank::valid(static_cast<int>(i)); ++i)
		{
			auto kit = KitBank::readData(kits[i].data, static_cast<size_t>(kits[i].size), KitBank::Tag);
			jassert(kit);
			if(kit && _fillBank)
				m_kits->write(static_cast<int>(i), *kit);
			if(i == 0)
				first = std::move(kit);
		}
		followKits();
		// Pattern n plays the Bank's Slot n at its start, where the first open put the factory's Kit n
		editSequencer([&](Sequencer& _s)
		{
			for(size_t i = 0; i < patterns.size() && i < static_cast<size_t>(SeqPatterns); ++i)
			{
				const auto& f = patterns[i];
				const auto file = KitBank::readData(f.data, static_cast<size_t>(f.size), PatternTag);
				const auto* xml = file ? file->getChildByName("pattern") : nullptr;
				jassert(xml);
				if(!xml)
					continue;
				_s.clearPattern(static_cast<int>(i));
				auto& p = _s.editPattern(static_cast<int>(i));
				readPattern(p, *xml);
				p.kit = static_cast<int>(i);
			}
		});
		prepareKits(0);
		// The first Kit played, from the plug-in's data whatever the Bank holds now; its Slot where the Bank keeps it
		if(first)
		{
			readSound(*first, false);
			const auto held = m_kits->read(0);
			m_kitSlot = held && held->isEquivalentTo(first.get(), false) ? 0 : -1;
			rememberKit(first.get());
		}
	}

	// ---- the Track sounds ----

	namespace
	{
		// A Track's parameters that are its sound: not its Output nor its Chokes, the Kit's routing
		bool soundSuffix(const juce::String& _suffix)
		{
			return _suffix != "output" && _suffix != "chokes";
		}
	}

	std::unique_ptr<juce::XmlElement> Processor::trackSoundOf(const int _track) const
	{
		auto xml = std::make_unique<juce::XmlElement>(TrackSounds::Tag);
		xml->setAttribute("version", KitBank::Version);
		xml->setAttribute("machineName", m_tracks[static_cast<size_t>(_track)].machine->getCurrentChoiceName());
		for(const auto& id : trackIds(_track))
		{
			const auto suffix = id.substring(4);
			if(!soundSuffix(suffix))
				continue;
			const auto* p = parameter(id);
			xml->setAttribute(suffix, p->convertFrom0to1(p->getValue()));
		}
		writeSample(*xml, _track);
		writeSample(*xml, layerSlot(_track));
		// Its slices as a Kit holds them (writeSound), without the Track's prefix
		if(const auto& s = m_slices[static_cast<size_t>(_track)]; s.count)
			xml->setAttribute("slices", slicesText(s));
		if(rytmEnd(_track))
			xml->setAttribute("rytmEnd", 1);
		return xml;
	}

	// _sound as _track's Kit would hold it: its IDs given the Track's prefix, its sample the Track's, then a ROM machine
	// taken as a Kit's is (takeRoms)
	std::unique_ptr<juce::XmlElement> Processor::soundAsKit(const juce::XmlElement& _sound, const int _track) const
	{
		auto kit = std::make_unique<juce::XmlElement>(KitBank::Tag);
		kit->setAttribute("version", _sound.getIntAttribute("version"));
		const auto prefix = juce::String::formatted("t%02d_", _track + 1);
		for(int i = 0; i < _sound.getNumAttributes(); ++i)
			if(const auto name = _sound.getAttributeName(i);
				name == "slices" || name == "rytmEnd" || (parameter(prefix + name) && soundSuffix(name)))
				kit->setAttribute(prefix + name, _sound.getAttributeValue(i));
		for(const auto* tag : {"sample", "layerSample"})
			if(const auto* sample = _sound.getChildByName(tag))
			{
				auto* element = new juce::XmlElement(*sample);
				element->setAttribute("track", _track);
				kit->addChildElement(element);
			}
		takeRoms(*kit, false);
		takePageOrder(*kit, false, _track);
		takeGrain(*kit, false, _track);
		takeSliceMode(*kit, false, _track);
		return kit;
	}

	juce::String Processor::trackSoundMachine(const TrackSounds::Entry& _sound) const
	{
		const int choice = _sound.machineChoice < 0 ? -1 : choiceOf(m_machines, _sound.machineChoice, _sound.version, false);
		if(choice < 0 || choice >= static_cast<int>(m_machines.size()))
			return _sound.machine;
		return machineName(m_machines[static_cast<size_t>(choice)]);
	}

	juce::File Processor::saveTrackSound(const int _track, const juce::String& _name)
	{
		auto xml = trackSoundOf(_track);
		xml->setAttribute("name", _name.trim().isEmpty() ? juce::String("Sound") : _name.trim());
		return m_trackSounds->write(*xml);
	}

	bool Processor::loadTrackSound(const int _track, const juce::File& _file)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		const auto sound = m_trackSounds->read(_file);
		if(!sound || _track < 0 || _track >= Tracks)
			return false;
		// The sound as this Track's Kit would hold it, then read as a Kit is
		const auto kit = soundAsKit(*sound, _track);
		const auto values = kitValuesOf(*kit);

		// As a Kit loads: no block meanwhile, the host reads the parameters again, none told as an edit
		// ... and no Lock of the Track outlives it: the engine takes its values again at the next block
		suspendProcessing(true);
		m_locks.forget(_track);
		markDue(_track);
		for(const auto& id : trackIds(_track))
			if(soundSuffix(id.substring(4)))
			{
				auto* q = parameter(id);
				static_cast<juce::AudioProcessorParameter*>(q)->setValue(values[static_cast<size_t>(q->getParameterIndex())]);
			}
		const auto samples = sampleElements(*kit);
		for(const int s : {_track, layerSlot(_track)})
		{
			auto& sample = m_samples[static_cast<size_t>(s)];
			sample.reset();
			m_sampleRefs[static_cast<size_t>(s)].clear();
			if(const auto* element = samples[static_cast<size_t>(s)])
				sample = readSample(*element, m_sampleRefs[static_cast<size_t>(s)]);
			publishSample(s);
		}
		m_slices[static_cast<size_t>(_track)] = slicesIn(*kit, _track);
		publishSlices(_track);
		m_rytmEnds[static_cast<size_t>(_track)].store(rytmEndIn(*kit, _track), std::memory_order_relaxed);
		m_stateSerial.fetch_add(1, std::memory_order_acq_rel);
		suspendProcessing(false);
		tellHostAll();
		return true;
	}

	bool Processor::auditionTrackSound(const juce::File& _file)
	{
		const auto sound = m_trackSounds->read(_file);
		if(!sound)
			return false;
		// On Track 1 of an engine of its own at its defaults, Main alone, one Hit at velocity 100: the Sampler's length
		const auto kit = soundAsKit(*sound, 0);
		const auto values = kitValuesOf(*kit);
		// Track 1's parameters name where each value sits in the Kit; KitValues never touches what they watch
		KitValues kitValues{values};
		const auto plain = [&](const juce::RangedAudioParameter* _p) { return juce::roundToInt(kitValues.value(_p)); };
		auto& p = m_tracks[0];
		Engine e(*m_library);
		e.setTempo(m_tempo->get());
		e.setMachine(0, m_machines[static_cast<size_t>(plain(p.machine))]);
		giveTrack(e, 0, p, kitValues, nullptr);
		std::unique_ptr<Sample> sample, layer;
		juce::String ref;
		const auto samples = sampleElements(*kit);
		if(const auto* element = samples[0])
			sample = readSample(*element, ref);
		if(const auto* element = samples[static_cast<size_t>(layerSlot(0))])
			layer = readSample(*element, ref);
		e.setSample(0, sample.get());
		e.setLayerSample(0, layer.get());
		e.setSlices(0, slicesIn(*kit, 0));
		e.setLayerRytmEnd(0, rytmEndIn(*kit, 0));
		e.noteOn(0, 100);
		// The ROM player's 1.29 s; on VINTAGE the sample at its pitch and a little tail, at most what a Sample holds
		size_t length = Sample::MaxLength;
		if(sample && m_machines[static_cast<size_t>(plain(p.machine))] == Sampler
			&& vintage::isVintage(plain(p.values[vintage::GrainSlot])))
		{
			const double played = static_cast<double>(sample->pcm.size()) * SampleRate / sample->rate
				/ std::exp2(vintage::semitones(plain(p.values[0])) / 12);
			length = static_cast<size_t>(std::clamp(played + 4096.0, 1.0, static_cast<double>(Sample::MaxSourceLength)));
		}
		std::vector<float> left(length), right(length), mono(length);
		std::array<float*, 2 * Outputs> out{};
		out[0] = left.data();
		out[1] = right.data();
		e.render(out.data(), static_cast<int>(length));
		for(size_t n = 0; n < mono.size(); ++n)
			mono[n] = 0.5f * (left[n] + right[n]);
		auto made = makeSample(sound->getStringAttribute("name").toStdString(), mono, SampleRate);
		if(!std::holds_alternative<Sample>(made))
			return false;
		m_auditioned = std::make_unique<Sample>(std::move(std::get<Sample>(made)));
		sendAudition();
		return true;
	}

	void Processor::previewTrack(const int _track)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		const auto t = static_cast<size_t>(_track);
		auto& parameters = m_previewParameters[t];
		if(parameters.empty())
			for(const auto& id : trackIds(_track))
				if(soundSuffix(id.substring(4)))
					parameters.push_back(parameter(id));

		// What the Hit is made of: the sound's values, its two samples, the tempo
		uint64_t key = static_cast<uint64_t>(_track) + 1;
		const auto mixIn = [&](const uint64_t _v) { key = (key ^ _v) * 0x100000001b3ull; };
		const auto bitsOf = [](const float _f)
		{
			uint32_t bits;
			std::memcpy(&bits, &_f, sizeof bits);
			return bits;
		};
		for(const auto* p : parameters)
			mixIn(bitsOf(p->getValue()));
		const int slots[]{_track, layerSlot(_track)};
		for(const int s : slots)
		{
			auto& copy = m_previewSamples[static_cast<size_t>(s)];
			const auto* from = m_samples[static_cast<size_t>(s)].get();
			if(from != copy.from || m_sampleRefs[static_cast<size_t>(s)] != copy.ref)
			{
				copy.from = from;
				copy.ref = m_sampleRefs[static_cast<size_t>(s)];
				copy.copy = from ? std::make_shared<const Sample>(*from) : nullptr;
			}
			mixIn(reinterpret_cast<uintptr_t>(copy.copy.get()));
		}
		const float tempo = m_tempo->get();
		mixIn(bitsOf(tempo));
		// ... and its slices
		const auto& cuts = m_slices[t];
		mixIn(static_cast<uint64_t>(cuts.count));
		for(int i = 0; i < cuts.count; ++i)
			mixIn(cuts.marks[static_cast<size_t>(i)]);
		const bool rytm = rytmEnd(_track);
		mixIn(rytm ? 1 : 0);
		// A change waits until PreviewGap has passed since the last request, which then takes the values of that moment
		if(key != m_previewKey)
		{
			m_previewKey = key;
			m_previewDue = true;
		}
		const auto now = juce::Time::getMillisecondCounter();
		if(!m_previewDue || (m_hitPreview && now - m_previewAt < PreviewGap))
			return;
		m_previewDue = false;
		m_previewAt = now;

		std::vector<float> values(static_cast<size_t>(getParameters().size()));
		for(const auto* p : parameters)
			values[static_cast<size_t>(p->getParameterIndex())] = p->getValue();
		if(!m_hitPreview)
			m_hitPreview = std::make_unique<HitPreview>(*m_library);
		// On the preview's thread: the Track's parameters and the machines are made once, and read alone there
		HitPreview::Request request;
		request.track = _track;
		request.prepare = [this, _track, values = std::move(values), tempo,
			slices = m_slices[static_cast<size_t>(_track)], rytm,
			sample = m_previewSamples[static_cast<size_t>(slots[0])].copy,
			layer = m_previewSamples[static_cast<size_t>(slots[1])].copy](Engine& _e)
		{
			KitValues kitValues{values};
			auto& p = m_tracks[static_cast<size_t>(_track)];
			_e.setTempo(tempo);
			_e.setMachine(_track, m_machines[static_cast<size_t>(juce::roundToInt(kitValues.value(p.machine)))]);
			giveTrack(_e, _track, p, kitValues, nullptr);
			for(int l = 0; l < 2; ++l)
				_e.setLfo(_track, l, LfoSettings{});
			for(int s = 0; s < SendCount; ++s)
				_e.setSend(_track, static_cast<Send>(s), 0);
			_e.setSample(_track, sample.get());
			_e.setLayerSample(_track, layer.get());
			_e.setSlices(_track, slices);
			_e.setLayerRytmEnd(_track, rytm);
		};
		m_hitPreview->request(std::move(request));
	}

	std::shared_ptr<const HitPreview::Picture> Processor::trackPreview() const
	{
		return m_hitPreview ? m_hitPreview->picture() : nullptr;
	}

	bool Processor::previewPending() const
	{
		if(!m_hitPreview)
			return false;
		const auto picture = m_hitPreview->picture();
		return m_previewDue || !picture || picture->serial != m_hitPreview->requested();
	}

	bool Processor::auditionPreview()
	{
		const auto picture = trackPreview();
		if(!picture || picture->mid.empty())
			return false;
		auto made = makeSample("Hit", picture->mid, SampleRate);
		if(!std::holds_alternative<Sample>(made))
			return false;
		m_auditioned = std::make_unique<Sample>(std::move(std::get<Sample>(made)));
		sendAudition();
		return true;
	}

	void Processor::previewMachines(const std::vector<int>& _wanted)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		const auto count = m_machines.size();
		if(m_machineSounds.size() != count)
		{
			m_machineSounds.clear();
			m_machineSounds.resize(count);
			m_machineTried.assign(count, false);
		}
		const auto now = juce::Time::getMillisecondCounter();
		if(m_machineAsked >= 0)
		{
			// A machine silent at its defaults (the Sampler without a sample), or whose render failed (which keeps the
			// last picture: given up after 5 s), holds an empty sound: none to draw or play
			auto& sound = m_machineSounds[static_cast<size_t>(m_machineAsked)];
			const auto picture = m_machinePreview->picture();
			if(picture && picture->serial == m_machineSerial)
			{
				const bool heard = std::any_of(picture->mid.begin(), picture->mid.end(),
					[](const float _v) { return std::abs(_v) > HitPreview::Quiet; });
				auto made = makeSample("Machine", picture->mid, HitPreview::Rate);
				sound = heard && std::holds_alternative<Sample>(made)
					? std::make_unique<const Sample>(std::move(std::get<Sample>(made)))
						: std::make_unique<const Sample>();
			}
			else if(now - m_machineAskedAt < 5000)
				return;
			else
				sound = std::make_unique<const Sample>();
			m_machineAsked = -1;
		}
		for(const int m : _wanted)
		{
			if(m < 0 || static_cast<size_t>(m) >= count || m_machineTried[static_cast<size_t>(m)])
				continue;
			m_machineTried[static_cast<size_t>(m)] = true;
			if(!m_machinePreview)
				m_machinePreview = std::make_unique<HitPreview>(*m_library);
			HitPreview::Request request;
			request.track = 0;
			request.velocity = 127;
			request.prepare = [machine = m_machines[static_cast<size_t>(m)]](Engine& _e)
			{
				_e.setMachine(0, machine);
				for(int l = 0; l < 2; ++l)
					_e.setLfo(0, l, LfoSettings{});
				for(int s = 0; s < SendCount; ++s)
					_e.setSend(0, static_cast<Send>(s), 0);
			};
			m_machineSerial = m_machinePreview->request(std::move(request));
			m_machineAsked = m;
			m_machineAskedAt = now;
			return;
		}
	}

	const Sample* Processor::machinePreview(const int _machine) const
	{
		return _machine >= 0 && static_cast<size_t>(_machine) < m_machineSounds.size()
			? m_machineSounds[static_cast<size_t>(_machine)].get() : nullptr;
	}

	bool Processor::auditionMachine(const int _machine)
	{
		const auto* sound = machinePreview(_machine);
		if(!sound || sound->pcm.empty())
			return false;
		m_auditioned = std::make_unique<Sample>(*sound);
		sendAudition();
		return true;
	}

	bool Processor::loadKit(const int _slot)
	{
		jassert(juce::MessageManager::existsAndIsCurrentThread());
		followKits();
		const auto kit = readKit(_slot);
		if(!kit)
			return false;
		// As a state loads: no block meanwhile, the host reads the parameters again, none told as an edit
		suspendProcessing(true);
		readSound(*kit, false);
		m_stateSerial.fetch_add(1, std::memory_order_acq_rel);
		suspendProcessing(false);
		tellHostAll();
		m_kitSlot = _slot;
		rememberKit(kit.get());
		return true;
	}

	bool Processor::saveKit(const int _slot)
	{
		followKits();
		if(!KitBank::valid(_slot))
			return false;
		const auto& slot = m_kits->slot(_slot);
		juce::XmlElement kit(KitBank::Tag);
		kit.setAttribute("version", KitBank::Version);
		kit.setAttribute("name", slot.empty() ? "Kit " + juce::String(_slot + 1).paddedLeft('0', 2) : slot.name);
		writeSound(kit, false);
		if(!m_kits->write(_slot, kit))
			return false;
		m_kitSlot = _slot;
		rememberKit(&kit);
		m_kits->follow();
		prepareKits(uint64_t{1} << _slot);
		return true;
	}

	bool Processor::renameKit(const int _slot, const juce::String& _name)
	{
		followKits();
		auto kit = m_kits->read(_slot);
		if(!kit)
			return false;
		kit->setAttribute("name", _name);
		const bool written = m_kits->write(_slot, *kit);
		followKits();
		return written;
	}

	bool Processor::clearKit(const int _slot)
	{
		followKits();
		if(!KitBank::valid(_slot) || m_kits->slot(_slot).empty())
			return false;
		const bool cleared = m_kits->clear(_slot);
		followKits();
		return cleared;
	}

	bool Processor::kitDiffers() const
	{
		if(m_kitSlot < 0)
			return false;
		if(!m_kitHeld)
			return true;
		// A float parameter's value comes back from its plain value within a rounding
		for(size_t i = 0; i < m_kitValues.size(); ++i)
			if(m_kitParameter[i] && std::abs(getParameters()[static_cast<int>(i)]->getValue() - m_kitValues[i]) > 1e-5f)
				return true;
		// ... and the samples, a factory one by its slot alone: without the image it plays nothing, its reference stays
		for(size_t t = 0; t < m_samples.size(); ++t)
		{
			const auto* a = m_samples[t].get();
			const auto* b = m_kitSamples[t].get();
			if(m_sampleRefs[t] != m_kitRefs[t] || !a != !b || (a && (a->name != b->name || a->rate != b->rate || a->pcm != b->pcm)))
				return true;
		}
		return m_slices != m_kitSlices || rytmEnds() != m_kitRytmEnds;
	}

	juce::AudioProcessorEditor* Processor::createEditor()
	{
		return new Editor(*this);
	}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
	return new elektron::drums::Processor();
}
