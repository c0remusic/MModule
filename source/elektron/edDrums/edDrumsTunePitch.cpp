#include "edDrumsTunePitch.h"

#include <algorithm>
#include <cmath>

namespace elektron::drums
{
	namespace
	{
		constexpr double Rate = 44100;

		// The OS's 7-bit-mantissa pitch, as md::voice's coefficients take it (mdVoiceCoefficients.cpp, pitched): the
		// octave's table at _x's low 7 bits, 2048 2^(i / 127.5), shifted by its upper bits and _octaves
		double pitched(const uint32_t _x, const int _octaves)
		{
			const auto word = static_cast<uint32_t>(std::llround(2048.0 * std::pow(2.0, (_x & 0x7f) / 127.5)));
			return static_cast<double>(word << ((_x >> 7) + static_cast<uint32_t>(_octaves)));
		}

		// A sine whose step is acc(_word) >> _shift over a period of 2^39 (mdVoiceTrx.h, sines; mdVoiceEfm.h, fmStep)
		double sine(const double _word, const int _shift) { return _word * Rate / std::ldexp(1.0, 15 + _shift); }

		// ... fed back (mdVoiceTrx.h, sinesFedBack): the step's low word becomes the sine word read, 2^23 on average,
		// so the step is its high word plus a half
		double fedBack(const uint32_t _high) { return (_high + 0.5) * Rate / 32768.0; }

		// The Hz of the oscillator that carries the pitch once any sweep has ended, -1 for none
		double steadyHz(const uint8_t _machine, const int _tune)
		{
			const uint32_t p0 = static_cast<uint32_t>(_tune) << 7;	// the Track's word once smoothed (Smoother)
			const auto word = [](const double _w) { return static_cast<uint32_t>(_w); };
			// Each machine's word as its coefficients set it, its step as its render takes it (mdVoiceTrx*.cpp,
			// mdVoiceEfm*.cpp): TRX-SD's tone A, the louder; TRX-CL's first sine, the louder; an EFM machine's carrier;
			// EFM-CB's lower one, the other 379 / 256 above
			switch(_machine)
			{
			case 16: return sine(word(pitched((p0 >> 6) + 0x40, 0)) >> 1, 6);	// TRX-BD
			case 17: return sine((p0 >> 2) + 0x1000, 5);						// TRX-SD
			case 18: return fedBack(word(pitched((p0 >> 6) + 0x60, 0)) >> 6);	// TRX-XT
			case 20: return sine((p0 >> 2) + 0x1000, 5);						// TRX-RS
			case 26: return fedBack(((p0 * 0xcccd >> 18) + 0x578) >> 1);		// TRX-CL
			case 27: return fedBack(word(pitched(p0 >> 6, 1)) >> 6);			// TRX-XC
			case 32: return sine(pitched((p0 >> 5) + 0x20, 1), 8);				// EFM-BD
			case 33: return sine(pitched((p0 * 5 >> 8) + 0x40, 3), 8);			// EFM-SD
			case 34: return sine(pitched(p0 >> 6, 2), 8);						// EFM-XT
			case 35: return sine(pitched((p0 * 0xb >> 8) + 0x40, 3), 8);		// EFM-CP
			case 37: return sine(pitched(p0 * 5 >> 8, 4), 8);					// EFM-CB
			default: return -1;
			}
		}
	}

	double tuneNote(const uint8_t _machine, const int _tune)
	{
		const double hz = steadyHz(_machine, std::clamp(_tune, 0, 127));
		return hz > 0 ? 69 + 12 * std::log2(hz / 440) : -1;
	}
}
