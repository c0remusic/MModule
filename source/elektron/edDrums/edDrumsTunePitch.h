#pragma once

#include <cstdint>

namespace elektron::drums
{
	// The note a Machinedrum machine settles on at TUNE (Machine 1) _tune: MIDI notes with their fraction, 60 middle C
	// (ticket 40 of the v2 map). From the voice's code, not heard: the frequency of the oscillator that carries its
	// pitch once any sweep has ended, which edDrumsTunePitchTest measures on the Hit. -1 for a machine with no pitch of
	// its own to show (noise, a cymbal, a sample) or none derived: P-I-BD and -SD tune modes the flash image sets
	double tuneNote(uint8_t _machine, int _tune);
}
