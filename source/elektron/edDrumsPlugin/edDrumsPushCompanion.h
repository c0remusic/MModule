#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "edDrumsPushLink.h"

namespace elektron::drums
{
	class Sequencer;

	// The Push companion's protocol (the messages edDrumsPushLink.h lists), without its transport: what a companion
	// asks, checked and kept (its held steps), and what Lockstep shows it, sent where it changed. The Processor gives
	// it the messages PushLink took and what plays, does what it asks, and sends what it gives back. Message thread
	class PushCompanion
	{
	public:
		static constexpr int PadSteps = 16;
		static constexpr uint32_t HoldTimeout = 5000;	// ms: a companion silent past a few hellos let go of its holds

		// What Lockstep plays, read at each serve
		struct Now
		{
			const Sequencer* sequencer = nullptr;	// the edited one
			int pattern = 0;		// playing
			int asked = -1;			// asked for, -1 none
			int track = 0;			// shown
			int playing = -1;		// the step the Track shown plays, -1 stopped
			bool live = false;
			uint32_t ms = 0;		// now, the millisecond counter
		};

		// What it asked of Lockstep, in its order: trigs and mutes for the patterns, and the last Track, pattern and
		// LIVE it asked for (-1 none)
		struct Asks
		{
			std::vector<osc::Message> edits;	// /lockstep/trig and /lockstep/mute, in range
			int track = -1;
			int pattern = -1;
			int live = -1;
		};

		// A hello from _port, Lockstep listening on _ours: a new port is a companion reloaded, which holds nothing;
		// everything is shown again at the next send
		void hello(int _port, int _ours, uint32_t _ms, std::vector<osc::Message>& _out);
		// Its messages: each in range or ignored, a hold kept here, the rest asked
		Asks take(std::vector<osc::Message> _in);
		// A step held given a Lock (a relay turned): told at the next send
		void locked(int _pattern, int _track, int _step);
		// The holds let go past HoldTimeout, the steps locked, then what its pads show where it changed
		void send(const Now& _now, std::vector<osc::Message>& _out);

		// The steps held (pattern, Track, step), and whether one is of _track
		const std::vector<std::array<int, 3>>& holds() const { return m_holds; }
		bool holding(int _track) const;
		int port() const { return m_port; }

	private:
		int m_port = 0;
		uint32_t m_helloAt = 0;
		bool m_resend = false;
		std::vector<std::array<int, 3>> m_holds, m_locked;
		std::vector<int> m_view, m_tracks, m_patterns;
		int m_play = -2;
	};
}
