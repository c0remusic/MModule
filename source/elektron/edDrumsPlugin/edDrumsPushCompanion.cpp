#include "edDrumsPushCompanion.h"

#include <algorithm>

#include "edDrumsSequencer.h"

namespace elektron::drums
{
	void PushCompanion::hello(const int _port, const int _ours, const uint32_t _ms, std::vector<osc::Message>& _out)
	{
		if(_port != m_port)
			m_holds.clear();
		m_port = _port;
		m_helloAt = _ms;
		_out.push_back({"/lockstep/hello", {_ours}});
		m_resend = true;
	}

	PushCompanion::Asks PushCompanion::take(std::vector<osc::Message> _in)
	{
		const auto inRange = [](const int _v, const int _end) { return _v >= 0 && _v < _end; };
		Asks asks;
		for(auto& m : _in)
		{
			const auto& a = m.args;
			// A trig set or removed on a step of a pattern, a Track muted or not (ticket 23)
			if(m.address == "/lockstep/trig" && a.size() == 4 && inRange(a[0], SeqPatterns) && inRange(a[1], SeqTracks)
				&& inRange(a[2], SeqSteps) && inRange(a[3], 128))
				asks.edits.push_back(std::move(m));
			else if(m.address == "/lockstep/mute" && a.size() == 2 && inRange(a[0], SeqTracks) && inRange(a[1], 2))
				asks.edits.push_back(std::move(m));
			// The Track shown, as the editor shows one
			else if(m.address == "/lockstep/track" && a.size() == 1 && inRange(a[0], SeqTracks))
				asks.track = a[0];
			// A pattern asked for (ticket 25), as the editor asks
			else if(m.address == "/lockstep/pattern" && a.size() == 1 && inRange(a[0], SeqPatterns))
				asks.pattern = a[0];
			else if(m.address == "/lockstep/live" && a.size() == 1 && inRange(a[0], 2))
				asks.live = a[0];
			// A step held or let go (ticket 24): while one is held, the relays turned lock it
			else if(m.address == "/lockstep/hold" && a.size() == 4 && inRange(a[0], SeqPatterns)
				&& inRange(a[1], SeqTracks) && inRange(a[2], SeqSteps) && inRange(a[3], 2))
			{
				const std::array<int, 3> h{a[0], a[1], a[2]};
				const auto at = std::find(m_holds.begin(), m_holds.end(), h);
				if(a[3] && at == m_holds.end())
					m_holds.push_back(h);
				else if(!a[3] && at != m_holds.end())
					m_holds.erase(at);
			}
		}
		return asks;
	}

	void PushCompanion::locked(const int _pattern, const int _track, const int _step)
	{
		const std::array<int, 3> s{_pattern, _track, _step};
		if(std::find(m_locked.begin(), m_locked.end(), s) == m_locked.end())
			m_locked.push_back(s);
	}

	bool PushCompanion::holding(const int _track) const
	{
		return std::any_of(m_holds.begin(), m_holds.end(), [&](const std::array<int,
			3>& _h) { return _h[1] == _track; });
	}

	void PushCompanion::send(const Now& _now, std::vector<osc::Message>& _out)
	{
		// A companion silent past a few of its hellos (every 2 s) let go of what it held, whatever was lost on the way
		if(_now.ms - m_helloAt > HoldTimeout)
			m_holds.clear();
		// The steps a relay locked, so that a short press there keeps its trig
		for(const auto& [pattern, track, step] : m_locked)
			_out.push_back({"/lockstep/locked", {pattern, track, step}});
		m_locked.clear();
		if(!_now.sequencer)
			return;
		const auto& seq = *_now.sequencer;
		const bool resend = m_resend;
		m_resend = false;

		// What its pads show, sent when it changes
		const auto& p = seq.pattern(_now.pattern);
		// Each Track: 2 muted, 1 with a trig in its length in the pattern playing, else 0
		std::vector<int> tracks;
		for(int t = 0; t < SeqTracks; ++t)
		{
			bool trigs = false;
			for(int s = 0; s < p.trackLength[static_cast<size_t>(t)] && !trigs; ++s)
				trigs = p.step(t, s).trig;
			tracks.push_back(seq.mute(t) ? 2 : trigs ? 1 : 0);
		}
		if(resend || tracks != m_tracks)
		{
			_out.push_back({"/lockstep/tracks", tracks});
			m_tracks = std::move(tracks);
		}
		// The pattern playing, the one asked for (-1 none), LIVE on or not, then each pattern: 1 with a trig, else 0
		std::vector<int> patterns{_now.pattern, _now.asked, _now.live ? 1 : 0};
		for(int i = 0; i < SeqPatterns; ++i)
		{
			const auto& q = seq.pattern(i);
			bool trigs = false;
			for(int t = 0; t < SeqTracks && !trigs; ++t)
				for(int s = 0; s < q.trackLength[static_cast<size_t>(t)] && !trigs; ++s)
					trigs = q.step(t, s).trig;
			patterns.push_back(trigs ? 1 : 0);
		}
		if(resend || patterns != m_patterns)
		{
			_out.push_back({"/lockstep/patterns", patterns});
			m_patterns = std::move(patterns);
		}
		std::vector<int> view{_now.pattern, _now.track, p.trackLength[static_cast<size_t>(_now.track)]};
		for(int s = 0; s < PadSteps; ++s)
		{
			const auto& step = p.step(_now.track, s);
			view.push_back(step.trig ? step.velocity : 0);
		}
		if(resend || view != m_view)
		{
			_out.push_back({"/lockstep/view", view});
			m_view = std::move(view);
		}
		const int play = _now.playing >= PadSteps ? -1 : _now.playing;
		if(resend || play != m_play)
		{
			_out.push_back({"/lockstep/play", {play}});
			m_play = play;
		}
	}
}
