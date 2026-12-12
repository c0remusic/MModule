// Ticket 40 of the v2 map: the note TUNE (Machine 1) shows on a Machinedrum machine (tuneNote, from the voice's code)
// against its Hit: YIN's fundamental in the Hit's last window still within 40 dB of its loudest, the machine set so
// that the oscillator plays alone and from the start (Machines). tuneNote within MaxError of it, and -1 for machines
// it leaves out. Where the editor folds TUNE into PITCH, TUNE and NOTE play the same samples.
// By hand: --measure [ids], for every playable Machinedrum machine but the Sampler (or those named), the note at TUNE
// 0, 8, ... 120, 127 with its other values at their defaults; a machine is tonal where every TUNE gives a periodic
// window (aperiodicity under Tonal) and the notes rise with TUNE. --moments, the note along the Hit. --shifts, how
// far TUNE moves each machine's spectrum from TUNE 64. --length id, what TUNE changes of a machine's Hit.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <string>
#include <vector>

#include "edDrumsEngine.h"
#include "edDrumsTestSupport.h"
#include "edDrumsTunePitch.h"
#include "mdProtocol/mdmachines.h"

namespace
{
	using namespace elektron::drums;
	using namespace elektron::drums::test;

	constexpr int Length = 44100;
	constexpr int Window = 2048, MaxLag = 2000, MinLag = 8, Hop = 512;
	constexpr double Tonal = 0.2;
	// Rising: by at most MaxStep semitones a knot (TRX-CB's two tones swap past 3), MinSpan at least over TUNE's range
	// (a ROM machine's tail, its sample over, reads one pitch at every TUNE)
	constexpr double MaxStep = 3, MinSpan = 3;
	// The test's bound, in semitones
	constexpr double MaxError = 0.2;
	constexpr int Knots = 17;	// TUNE 0, 8, ... 120, then 127

	constexpr int knot(const int _k) { return _k == Knots - 1 ? 127 : _k * 8; }

	struct Pitch
	{
		double hz = 0;
		double aperiodic = 1;	// YIN's normalised difference at the lag chosen: 0 periodic, 1 noise
	};

	// YIN (de Cheveigné and Kawahara, 2002) over _x[_at, _at + Window + MaxLag)
	Pitch yin(const std::vector<float>& _x, const int _at)
	{
		std::vector<double> d(MaxLag + 1, 0.0);
		for(int tau = 1; tau <= MaxLag; ++tau)
		{
			double s = 0;
			for(int n = 0; n < Window; ++n)
			{
				const double e = _x[static_cast<size_t>(_at + n)] - _x[static_cast<size_t>(_at + n + tau)];
				s += e * e;
			}
			d[static_cast<size_t>(tau)] = s;
		}
		std::vector<double> c(MaxLag + 1, 1.0);
		double sum = 0;
		for(int tau = 1; tau <= MaxLag; ++tau)
		{
			sum += d[static_cast<size_t>(tau)];
			c[static_cast<size_t>(tau)] = sum > 0 ? d[static_cast<size_t>(tau)] * tau / sum : 1.0;
		}
		int best = -1;
		for(int tau = MinLag; tau < MaxLag; ++tau)
		{
			if(c[static_cast<size_t>(tau)] >= 0.2)
				continue;
			while(tau + 1 < MaxLag && c[static_cast<size_t>(tau + 1)] < c[static_cast<size_t>(tau)])
				++tau;
			best = tau;
			break;
		}
		if(best < 0)
		{
			best = MinLag;
			for(int tau = MinLag; tau < MaxLag; ++tau)
				if(c[static_cast<size_t>(tau)] < c[static_cast<size_t>(best)])
					best = tau;
		}
		const double a = c[static_cast<size_t>(best - 1)], b = c[static_cast<size_t>(best)],
			e = c[static_cast<size_t>(best + 1)];
		const double den = a - 2 * b + e;
		const double shift = den != 0 ? 0.5 * (a - e) / den : 0;
		return {SampleRate / (best + shift), b};
	}

	// Machine n + 1 set to a value, beside TUNE
	using Settings = std::vector<std::pair<int, uint8_t>>;

	// TUNE at Machine _slot + 1, the Track's NOTE at _note
	std::vector<float> hit(const Library& _library, const Machine& _machine, const int _tune,
		const Settings& _also = {}, const int _slot = 0, const int _note = 60)
	{
		Engine e(_library);
		e.setMasterOn(false);
		e.setMachine(0, _machine);
		e.setLevel(0, 127);
		e.setNote(0, _note);
		e.setParameter(0, _slot, static_cast<uint8_t>(_tune));
		for(const auto& [index, value] : _also)
			e.setParameter(0, index, value);
		// A quarter of a second for the OS's smoothing to bring the Track's words to TUNE before the Hit
		Take before(Length / 4);
		before.render(e, 0, Length / 4);
		Take take(Length);
		e.noteOn(0, 127);
		take.render(e, 0, Length);
		return take.channel(0);
	}

	// The pitch of the Hit's last window within 40 dB of its loudest, Hop apart from HitDelay on
	Pitch settled(const std::vector<float>& _x)
	{
		const int last = static_cast<int>(_x.size()) - Window - MaxLag - 1;
		std::vector<double> rms;
		for(int at = Engine::HitDelay; at <= last; at += Hop)
		{
			double s = 0;
			for(int n = 0; n < Window; ++n)
				s += static_cast<double>(_x[static_cast<size_t>(at + n)]) * _x[static_cast<size_t>(at + n)];
			rms.push_back(std::sqrt(s / Window));
		}
		const double loudest = *std::max_element(rms.begin(), rms.end());
		if(loudest <= 0)
			return {};
		size_t pick = 0;
		for(size_t i = 0; i < rms.size(); ++i)
			if(rms[i] >= loudest * 0.01)
				pick = i;
		return yin(_x, Engine::HitDelay + static_cast<int>(pick) * Hop);
	}

	double noteOf(const double _hz) { return 69 + 12 * std::log2(_hz / 440); }

	// In place, radix 2, _re and _im of a power of two
	void fft(std::vector<double>& _re, std::vector<double>& _im)
	{
		const size_t n = _re.size();
		for(size_t i = 1, j = 0; i < n; ++i)
		{
			size_t bit = n >> 1;
			for(; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if(i < j)
			{
				std::swap(_re[i], _re[j]);
				std::swap(_im[i], _im[j]);
			}
		}
		for(size_t len = 2; len <= n; len <<= 1)
		{
			const double a = -2 * 3.14159265358979323846 / static_cast<double>(len);
			for(size_t i = 0; i < n; i += len)
				for(size_t k = 0; k < len / 2; ++k)
				{
					const double c = std::cos(a * static_cast<double>(k)), s = std::sin(a * static_cast<double>(k));
					const size_t u = i + k, v = i + k + len / 2;
					const double tr = _re[v] * c - _im[v] * s, ti = _re[v] * s + _im[v] * c;
					_re[v] = _re[u] - tr;
					_im[v] = _im[u] - ti;
					_re[u] += tr;
					_im[u] += ti;
				}
		}
	}

	// The Hit's first 186 ms as a log-magnitude spectrum on a scale of tenths of a semitone, 40 Hz to 16 kHz
	constexpr int Fft = 8192, Tenths = 1040;	// 104 semitones from 40 Hz
	std::vector<double> logSpectrum(const std::vector<float>& _x)
	{
		std::vector<double> re(Fft), im(Fft, 0.0);
		for(int n = 0; n < Fft; ++n)
			re[static_cast<size_t>(n)] = _x[static_cast<size_t>(Engine::HitDelay + n)]
				* (0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * n / Fft));
		fft(re, im);
		std::vector<double> s(Tenths);
		for(int t = 0; t < Tenths; ++t)
		{
			const double hz = 40 * std::pow(2.0, t / 120.0), bin = hz * Fft / SampleRate;
			const auto b = static_cast<size_t>(bin);
			const double f = bin - static_cast<double>(b);
			const double m0 = std::hypot(re[b], im[b]), m1 = std::hypot(re[b + 1], im[b + 1]);
			s[static_cast<size_t>(t)] = std::log(1e-9 + m0 + f * (m1 - m0));
		}
		const double mean = std::accumulate(s.begin(), s.end(), 0.0) / Tenths;
		for(auto& v : s)
			v -= mean;
		return s;
	}

	// How many semitones _b lies above _a, the shift that correlates their spectra best within +-_range, and that
	// correlation (1: the same spectrum moved)
	std::pair<double, double> shiftOf(const std::vector<double>& _a, const std::vector<double>& _b, const int _range)
	{
		double best = -2;
		int at = 0;
		for(int d = -_range * 10; d <= _range * 10; ++d)
		{
			double ab = 0, aa = 0, bb = 0;
			for(int t = std::max(0, -d); t < Tenths && t + d < Tenths; ++t)
			{
				const double a = _a[static_cast<size_t>(t)], b = _b[static_cast<size_t>(t + d)];
				ab += a * b;
				aa += a * a;
				bb += b * b;
			}
			const double r = ab / std::sqrt(aa * bb + 1e-30);
			if(r > best)
			{
				best = r;
				at = d;
			}
		}
		return {at / 10.0, best};
	}

	// The ms to a Hit's last sample within 60 dB of its peak
	double lengthMs(const std::vector<float>& _x)
	{
		float peak = 0;
		for(const float s : _x)
			peak = std::max(peak, std::abs(s));
		size_t last = 0;
		for(size_t n = 0; n < _x.size(); ++n)
			if(std::abs(_x[n]) >= peak * 0.001f)
				last = n;
		return static_cast<double>(last) * 1000 / SampleRate;
	}

	std::string nameOf(const uint8_t _id)
	{
		const auto* info = md::machines::find(md::MachineModel::Machinedrum, _id);
		return info ? std::string(info->name) : "MD " + std::to_string(_id);
	}

	// What the Hit is measured with so that its pitch is the oscillator's from the start: no sweep, no second tone, no
	// modulator, no noise (Machine n + 1 by index); and how far under tuneNote YIN finds it: EFM-CB's two carriers,
	// 379 / 256 apart, share a period an octave under the lower
	struct Measured
	{
		uint8_t machine;
		Settings settings;
		double below = 0;
	};
	const Measured Machines[]{
		{16, {{2, 0}, {6, 0}}},				// TRX-BD: no sweep (SWEEP), no sine an octave under (its seventh)
		{17, {{4, 0}, {5, 0}}},				// TRX-SD: no noise, tone A alone
		{18, {{2, 0}}},						// TRX-XT: no sweep
		{20, {}},							// TRX-RS
		{26, {}},							// TRX-CL: its second sine quieter
		{27, {{2, 0}}},						// TRX-XC: no sweep
		{32, {{2, 16}, {4, 0}}},			// EFM-BD: no pitch envelope (16 starts it at 0), no modulator
		{33, {{4, 0}}},						// EFM-SD: no modulator
		{34, {{2, 16}, {4, 0}}},			// EFM-XT, as EFM-BD
		{35, {{4, 0}}},						// EFM-CP: no modulator
		{37, {{4, 0}}, 12},					// EFM-CB
	};

	// tuneNote against the note measured, -1 where it shows none. The failures
	int check(const Library& _library)
	{
		int failures = 0;
		for(const auto& m : Machines)
		{
			for(const int tune : {0, 37, 64, 101, 127})
			{
				const auto p = settled(hit(_library, {Family::Machinedrum, m.machine}, tune, m.settings));
				const double measured = noteOf(p.hz), shown = tuneNote(m.machine, tune);
				const bool ok = p.aperiodic < Tonal && std::abs(measured + m.below - shown) <= MaxError;
				failures += ok ? 0 : 1;
				std::printf("%s %s TUNE %d: %.2f measured%s, %.2f shown\n", ok ? "PASS" : "FAIL",
					nameOf(m.machine).c_str(), tune, measured, m.below ? " (an octave under)" : "", shown);
			}
		}
		// A machine left out has no note: GND-NS (noise), TRX-CB (two tones that swap), P-I-BD (modes the flash image
		// tunes), ROM-01 (a sample)
		for(const uint8_t id : {2, 21, 64, 128})
		{
			const bool ok = tuneNote(id, 64) < 0;
			failures += ok ? 0 : 1;
			std::printf("%s %s shows no note\n", ok ? "PASS" : "FAIL", nameOf(id).c_str());
		}
		// A machine that plays a sample, at its defaults, plays it once: higher, shorter. With STRT and RTRG at 64 it
		// replayed its middle 32 times a second, every TUNE lasting the whole second
		for(const uint8_t id : {128, 140, 49})
		{
			const Machine m{Family::Machinedrum, id};
			const double low = lengthMs(hit(_library, m, 0)), mid = lengthMs(hit(_library, m, 64)),
				high = lengthMs(hit(_library, m, 127));
			const bool ok = high < mid && mid < low && mid < 900;
			failures += ok ? 0 : 1;
			std::printf("%s %s lasts %.0f, %.0f, %.0f ms at TUNE 0, 64, 127\n", ok ? "PASS" : "FAIL",
				nameOf(id).c_str(), low, mid, high);
		}
		// Where the editor hides TUNE and PITCH tunes alone (tuneFold, edDrumsEditorTrack.cpp), TUNE and NOTE are one
		// pitch: TUNE d values from its reference plays the samples NOTE d x semitones from 60 plays. The Syntakt
		// analog kicks, a value a semitone, but FM KICK (2), whose modulator follows NOTE alone; SOPHIE's TUNE,
		// Machine 2, half of one
		struct Fold
		{
			Machine machine;
			int slot;
			double semitones;
			const char* name;
		};
		std::vector<Fold> folds;
		for(const uint8_t id : {0, 1, 3, 4, 5, 6})
			folds.push_back({{Family::SyntaktAnalog, id}, 0, 1.0, "analog kick"});
		folds.push_back({{Family::Sophie, 0}, 1, 0.5, "SOPHIE"});
		for(const auto& f : folds)
		{
			for(const int d : {-24, 24})
			{
				const int st = static_cast<int>(d * f.semitones);
				const auto byTune = hit(_library, f.machine, 64 + d, {}, f.slot, 60);
				const auto byNote = hit(_library, f.machine, 64, {}, f.slot, 60 + st);
				double signal = 0, error = 0;
				for(size_t n = 0; n < byTune.size(); ++n)
				{
					signal += static_cast<double>(byTune[n]) * byTune[n];
					error += static_cast<double>(byTune[n] - byNote[n]) * (byTune[n] - byNote[n]);
				}
				const double db = 10 * std::log10((error + 1e-30) / (signal + 1e-30));
				const bool ok = signal > 0 && db <= -60;
				failures += ok ? 0 : 1;
				std::printf("%s %s %d, TUNE %d against NOTE %d: the difference at %.1f dB of the Hit\n",
					ok ? "PASS" : "FAIL", f.name, f.machine.id, 64 + d, 60 + st, db);
			}
		}
		return failures;
	}
}

int main(const int _argc, char** _argv)
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	const auto flash = Library::findFlashImage({});
	if(flash.empty())
	{
		std::printf("SKIP: no Machinedrum flash image\n");
		return 77;
	}
	const Library library(flash);
	// By hand, the note along the Hit of each machine tuneNote names: 10, 30, 60, 100 and 200 ms after it sounds, then
	// the note its last loud window reads
	if(_argc >= 2 && std::string(_argv[1]) == "--moments")
	{
		for(const auto& m : test::machines())
		{
			if(m.family != Family::Machinedrum || !playable(m) || m == Sampler || tuneNote(m.id, 64) < 0)
				continue;
			for(const int tune : {0, 64, 127})
			{
				const auto x = hit(library, m, tune);
				std::printf("%-7s TUNE %3d:", nameOf(m.id).c_str(), tune);
				for(const int ms : {10, 30, 60, 100, 200})
				{
					const auto p = yin(x, Engine::HitDelay + ms * 441 / 10);
					std::printf(" %3d ms %6.1f%s", ms, noteOf(p.hz), p.aperiodic < Tonal ? " " : "?");
				}
				std::printf(" | settled %6.1f\n", noteOf(settled(x).hz));
			}
		}
		return 0;
	}
	// By hand, for the machine named: at TUNE 0, 64 and 127, the ms to the Hit's last sample within 60 dB of its peak,
	// and how far each Hit's samples lie from TUNE 64's
	if(_argc >= 3 && std::string(_argv[1]) == "--length")
	{
		const Machine m{Family::Machinedrum, static_cast<uint8_t>(std::atoi(_argv[2]))};
		// Then index=value, Machine n + 1 set beside TUNE
		Settings also;
		for(int a = 3; a < _argc; ++a)
		{
			const std::string s(_argv[a]);
			const auto eq = s.find('=');
			also.emplace_back(std::atoi(s.substr(0, eq).c_str()),
				static_cast<uint8_t>(std::atoi(s.substr(eq + 1).c_str())));
		}
		const auto middle = hit(library, m, 64, also);
		for(const int tune : {0, 64, 127})
		{
			const auto x = hit(library, m, tune, also);
			float peak = 0;
			double diff = 0;
			for(size_t n = 0; n < x.size(); ++n)
			{
				peak = std::max(peak, std::abs(x[n]));
				diff = std::max(diff, static_cast<double>(std::abs(x[n] - middle[n])));
			}
			std::printf("%s TUNE %3d: %.0f ms, peak %.3f, at most %.3f from TUNE 64\n", nameOf(m.id).c_str(), tune,
				lengthMs(x), peak, diff);
		}
		return 0;
	}
	// By hand, how far TUNE moves each machine's spectrum from TUNE 64, in semitones, and how alike the spectra are
	// once moved; then tuneNote's own distance from 64 where it has one
	if(_argc >= 2 && std::string(_argv[1]) == "--shifts")
	{
		for(const auto& m : test::machines())
		{
			if(m.family != Family::Machinedrum || !playable(m) || m == Sampler)
				continue;
			const auto middle = logSpectrum(hit(library, m, 64));
			std::printf("%3d %-7s", m.id, nameOf(m.id).c_str());
			for(const int tune : {0, 16, 32, 48, 80, 96, 112, 127})
			{
				const auto [semitones, r] = shiftOf(middle, logSpectrum(hit(library, m, tune)), 36);
				std::printf(" %+6.1f/%.2f", semitones, r);
			}
			if(tuneNote(m.id, 64) >= 0)
			{
				std::printf(" | tuneNote");
				for(const int tune : {0, 16, 32, 48, 80, 96, 112, 127})
					std::printf(" %+6.1f", tuneNote(m.id, tune) - tuneNote(m.id, 64));
			}
			std::printf("\n");
		}
		return 0;
	}
	if(_argc < 2 || std::string(_argv[1]) != "--measure")
	{
		const int failures = check(library);
		std::printf(failures ? "FAILED: %d failure(s)\n" : "PASSED: %d failure(s)\n", failures);
		return failures ? 1 : 0;
	}
	std::vector<Machine> machines;
	for(int i = 2; i < _argc; ++i)
		machines.push_back({Family::Machinedrum, static_cast<uint8_t>(std::atoi(_argv[i]))});
	if(machines.empty())
		for(const auto& m : test::machines())
			if(m.family == Family::Machinedrum && playable(m) && !(m == Sampler))
				machines.push_back(m);
	for(const auto& m : machines)
	{
		std::printf("%3d %-7s", m.id, nameOf(m.id).c_str());
		std::array<double, Knots> notes{};
		bool periodic = true, rising = true;
		for(int k = 0; k < Knots; ++k)
		{
			const auto p = settled(hit(library, m, knot(k)));
			notes[static_cast<size_t>(k)] = p.hz > 0 ? noteOf(p.hz) : 0;
			periodic = periodic && p.hz > 0 && p.aperiodic < Tonal;
			const double step = k ? notes[static_cast<size_t>(k)] - notes[static_cast<size_t>(k - 1)] : 0;
			rising = rising && step >= -0.1 && step <= MaxStep;
			std::printf(" %5.1f%s", notes[static_cast<size_t>(k)], p.aperiodic < Tonal ? " " : "?");
		}
		rising = rising && notes[Knots - 1] - notes[0] >= MinSpan;
		std::printf(" %s\n", periodic && rising ? "TONAL" : periodic ? "periodic, not rising" : "");
	}
	return 0;
}
