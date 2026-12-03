// The Push companion's protocol (edDrumsPushCompanion.h) without a socket or a Processor: a hello answered and every
// view sent again; a companion's writes each in range or ignored, the last Track, pattern and LIVE asked; a step held
// kept until let go, a reloaded companion or a silence past HoldTimeout; a step locked told once; a view sent only
// where it changed
#include "edDrumsPushCompanion.h"

#include <cstdio>
#include <string>

#include "edDrumsSequencer.h"

using namespace elektron::drums;

namespace
{
	int failures = 0;

	void check(const bool _ok, const char* _what)
	{
		std::printf("%s %s\n", _ok ? "PASS" : "FAIL", _what);
		if(!_ok)
			++failures;
	}

	int count(const std::vector<osc::Message>& _out, const std::string& _address)
	{
		int n = 0;
		for(const auto& m : _out)
			n += m.address == _address ? 1 : 0;
		return n;
	}

	const osc::Message* find(const std::vector<osc::Message>& _out, const std::string& _address)
	{
		for(const auto& m : _out)
			if(m.address == _address)
				return &m;
		return nullptr;
	}
}

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	Sequencer seq;
	seq.editPattern(2).setTrig(5, 0, true, 90);
	PushCompanion c;
	PushCompanion::Now now;
	now.sequencer = &seq;
	now.pattern = 2;
	now.track = 5;
	now.ms = 1000;

	std::vector<osc::Message> out;
	c.hello(9001, 9100, now.ms, out);
	c.send(now, out);
	const auto* hello = find(out, "/lockstep/hello");
	const auto* view = find(out, "/lockstep/view");
	check(hello && hello->args == std::vector<int>{9100} && count(out, "/lockstep/tracks") == 1
		&& count(out, "/lockstep/patterns") == 1 && count(out, "/lockstep/play") == 1 && view && view->args.size() == 19
		&& view->args[0] == 2 && view->args[1] == 5 && view->args[3] == 90, "a hello answered, every view sent");

	out.clear();
	c.send(now, out);
	check(out.empty(), "nothing changed, nothing sent");

	const auto asks = c.take({{"/lockstep/trig", {2, 5, 1, 100}}, {"/lockstep/trig", {2, 16, 1, 100}},
		{"/lockstep/mute", {3, 1}}, {"/lockstep/mute", {3, 2}}, {"/lockstep/track", {7}}, {"/lockstep/track", {99}},
		{"/lockstep/pattern", {4}}, {"/lockstep/live", {1}}, {"/lockstep/nothing", {1}}});
	check(asks.edits.size() == 2 && asks.edits[0].address == "/lockstep/trig"
		&& asks.edits[1].address == "/lockstep/mute"
		&& asks.track == 7 && asks.pattern == 4 && asks.live == 1, "writes in range asked, the others ignored");

	c.take({{"/lockstep/hold", {2, 5, 3, 1}}, {"/lockstep/hold", {2, 5, 3, 1}}, {"/lockstep/hold", {2, 6, 0, 1}}});
	check(c.holds().size() == 2 && c.holding(5) && c.holding(6) && !c.holding(7), "steps held, each once");
	c.take({{"/lockstep/hold", {2, 6, 0, 0}}});
	check(c.holds().size() == 1 && !c.holding(6), "a step let go");

	c.locked(2, 5, 3);
	c.locked(2, 5, 3);
	out.clear();
	c.send(now, out);
	check(count(out, "/lockstep/locked") == 1, "a step locked told once");
	out.clear();
	c.send(now, out);
	check(count(out, "/lockstep/locked") == 0, "... and not again");

	seq.editPattern(2).setTrig(5, 1, true, 70);
	out.clear();
	c.send(now, out);
	view = find(out, "/lockstep/view");
	check(view && view->args[4] == 70 && count(out, "/lockstep/tracks") == 0, "a step changed: its view alone sent");

	now.playing = 3;
	out.clear();
	c.send(now, out);
	const auto* play = find(out, "/lockstep/play");
	const bool shown = play && play->args == std::vector<int>{3};
	now.playing = 20;
	out.clear();
	c.send(now, out);
	play = find(out, "/lockstep/play");
	check(shown && play && play->args == std::vector<int>{-1}, "the step playing shown, one past the 16 as none");

	c.hello(9002, 9100, now.ms, out);
	check(c.holds().empty(), "a reloaded companion holds nothing");
	c.take({{"/lockstep/hold", {2, 5, 3, 1}}});
	now.ms += PushCompanion::HoldTimeout + 1;
	out.clear();
	c.send(now, out);
	check(c.holds().empty(), "a companion silent past the timeout let go of its holds");

	std::printf(failures ? "FAILED: %d failure(s)\n" : "PASSED: %d failure(s)\n", failures);
	return failures ? 1 : 0;
}
