// Lockstep Push: the Push companion's [js] (ticket 22 of .scratch/elektron-drums-v2), in a Max for Live MIDI effect in
// front of Lockstep on its track. It says hello to Lockstep by notes 124-127 that give the UDP port it listens on,
// learns Lockstep's port from the answer, then reads the pattern playing and the Track shown (/lockstep/view, the step
// playing in /lockstep/play) and writes trigs (/lockstep/trig), OSC on 127.0.0.1 through udpsend and udpreceive; the
// protocol is edDrumsPushLink.h's. Armed, it takes Push's pad matrix (Button_Matrix) and shows the Track's first 16
// steps on its top two rows; a pad on an empty step sets a trig at the pad's velocity, a short press on a trig removes
// it. Its third and fourth rows are the 16 Tracks (ticket 23): a pad shows its Track; with Push's Mute key held, or
// latched by a short press, it mutes or unmutes it instead. The encoders stay Live's, on Lockstep's relays; while a
// step pad is held, Lockstep makes a relay turned a Lock of the steps held (ticket 24). Its fifth row is the 8 banks
// A-H, its sixth and seventh the 16 patterns of the bank shown, a pad asking for its pattern as the editor does; the
// last pad of the eighth row turns Lockstep's LIVE on and off (ticket 25). In LIVE a Track's pad plays its Track by its
// note (36-51), which Lockstep records; otherwise it plays no note: Lockstep's sequencer does. One companion arms Push
// at a time, the last one armed.
//
// Inlets: "start" (live.thisdevice), "arm 0|1" (the Push key), OSC from udpreceive, "otherarmed id" (the global send).
// Outlets: 0 udpsend, 1 udpreceive, 2 MIDI bytes, 3 the global send, 4 the Push key, 5 the status line.
autowatch = 0;
inlets = 1;
outlets = 6;

var HelloMark = 76, FirstHelloNote = 124;
var ShortPress = 400;			// ms: a trig pressed and released sooner is removed
var PadSteps = 16;
// Push's default palette (Push 2's MIDI interface document): its fixed greys and colours
var Black = 0, White = 122, DarkGrey = 124, Blue = 125, Green = 126, Red = 127;
var FirstNote = 36, Banks = 8, BankPatterns = 16;

var me = Math.floor(Math.random() * 1000000000);
var started = false;
var myPort = 0, lockstepPort = 0, unanswered = 0;
var helloTask = null;
var view = null;				// [pattern, track, length, v1..v16]
var playStep = -1;
var armed = false;
var tracks = null;			// each Track: 2 muted, 1 with trigs, 0 none (/lockstep/tracks)
var patterns = null;		// [playing, asked or -1, live 0|1, each pattern: 1 with trigs] (/lockstep/patterns)
var bank = -1;				// the bank shown, -1 until Lockstep tells the pattern playing
var sounding = {};			// a Track's note played in LIVE, until its pad comes up
var surface = null, matrix = null, matrixId = 0, matrixObserver = null, layoutObserver = null;
var mute = null, muteId = 0, muteObserver = null;
var muteHeld = false, muteUsed = false, muteLatched = false;
var shown = [];				// the colour each pad shows, by row * 8 + column
var presses = {};			// a step held: {at, added}
var repaintTask = null, repaints = 0;

function noop() {}

function status(text)
{
	outlet(5, "set", text);
}

function start()
{
	if(started)
		return;
	started = true;
	newPort();
	helloTask = new Task(hello, this);
	helloTask.interval = 1000;
	helloTask.repeat();
}

// A port of our own for udpreceive; another one when Lockstep has not answered for a while (the port was taken)
function newPort()
{
	myPort = 50000 + Math.floor(Math.random() * 10000);
	unanswered = 0;
	outlet(1, "port", myPort);
}

// The hello, every second until Lockstep answers, then every two: a Lockstep reloaded answers from another port
function hello()
{
	if(++unanswered > 5)
	{
		lockstepPort = 0;
		status("waiting for Lockstep");
		newPort();
	}
	helloTask.interval = lockstepPort ? 2000 : 1000;
	var v = [HelloMark, 1 + (myPort >> 12 & 63), 1 + (myPort >> 6 & 63), 1 + (myPort & 63)];
	for(var i = 0; i < 4; ++i)
	{
		outlet(2, [0x90, FirstHelloNote + i, v[i]]);
		outlet(2, [0x80, FirstHelloNote + i, 0]);
	}
}

// OSC from Lockstep, its address the message's name
function anything()
{
	var a = arrayfromargs(arguments);
	if(messagename === "/lockstep/hello" && a.length === 1)
	{
		unanswered = 0;
		if(a[0] !== lockstepPort)
		{
			lockstepPort = a[0];
			outlet(0, "port", lockstepPort);
		}
		status("Lockstep on port " + lockstepPort);
	}
	else if(messagename === "/lockstep/view" && a.length === 3 + PadSteps)
	{
		view = a;
		repaint(false);
	}
	else if(messagename === "/lockstep/locked" && a.length === 3)
	{
		var held = presses[a[2]];
		if(held && held.pattern === a[0] && held.track === a[1])
			held.locked = true;
	}
	else if(messagename === "/lockstep/tracks" && a.length === 16)
	{
		tracks = a;
		repaint(false);
	}
	else if(messagename === "/lockstep/patterns" && a.length === 3 + Banks * BankPatterns)
	{
		patterns = a;
		if(bank < 0)
			bank = Math.floor(a[0] / BankPatterns);
		repaint(false);
	}
	else if(messagename === "/lockstep/play" && a.length === 1)
	{
		playStep = a[0];
		repaint(false);
	}
}

function arm(on)
{
	on = Number(on) !== 0;
	if(on === armed)
		return;
	armed = on;
	if(armed)
	{
		outlet(3, "otherarmed", me);
		grab();
	}
	else
		release();
}

// Another companion armed Push: this one gives it up, its key off
function otherarmed(id)
{
	if(Number(id) === me || !armed)
		return;
	armed = false;
	release();
	outlet(4, "set", 0);
}

function idOf(result)
{
	// LiveAPI.call returns ["id", n] for an object
	if(result instanceof Array)
		return Number(result[result.length - 1]);
	return Number(result);
}

// Push's surface: of those listing Button_Matrix, the second (two do, and the first does nothing: md-drums-seq issue 33)
function findSurface()
{
	var found = [];
	for(var i = 0; i < 20; ++i)
	{
		var cs = new LiveAPI(noop, "control_surfaces " + i);
		if(!cs || Number(cs.id) === 0)
			continue;
		var names = cs.call("get_control_names");
		if(names && names.toString().indexOf("Button_Matrix") >= 0)
			found.push(i);
	}
	return found.length ? found[found.length > 1 ? 1 : 0] : -1;
}

function grab()
{
	release();
	var index = findSurface();
	// No Push, or not up yet: the key goes off, which arming again retries
	if(index < 0)
	{
		armed = false;
		outlet(4, "set", 0);
		status("no Push");
		return;
	}
	surface = new LiveAPI(noop, "control_surfaces " + index);
	matrixId = idOf(surface.call("get_control", "Button_Matrix"));
	if(!matrixId)
	{
		surface = null;
		armed = false;
		outlet(4, "set", 0);
		status("no pad matrix");
		return;
	}
	surface.call("release_control", "id", matrixId);
	surface.call("grab_control", "id", matrixId);
	matrix = new LiveAPI(noop, "id " + matrixId);
	matrixObserver = new LiveAPI(pad, "id " + matrixId);
	matrixObserver.property = "value";
	// Live may paint the pads again when Push's layout changes: paint ours over it
	layoutObserver = new LiveAPI(function(args)
	{
		if(args && args[0] === "pad_layout")
			repaintSoon();
	}, "control_surfaces " + index);
	layoutObserver.property = "pad_layout";
	// Push's Mute key, for the Track pads; without it the pads only show Tracks
	muteId = idOf(surface.call("get_control", "Global_Mute_Button"));
	if(muteId)
	{
		surface.call("release_control", "id", muteId);
		surface.call("grab_control", "id", muteId);
		mute = new LiveAPI(noop, "id " + muteId);
		muteObserver = new LiveAPI(muteKey, "id " + muteId);
		muteObserver.property = "value";
	}
	status("Push armed" + (muteId ? "" : ", no Mute key") + (lockstepPort ? "" : ", waiting for Lockstep"));
	repaintSoon();
}

function release()
{
	if(repaintTask)
		repaintTask.cancel();
	if(matrixObserver)
		matrixObserver.property = "";
	if(layoutObserver)
		layoutObserver.property = "";
	if(muteObserver)
		muteObserver.property = "";
	matrixObserver = layoutObserver = muteObserver = null;
	if(surface && matrixId)
		surface.call("release_control", "id", matrixId);
	if(surface && muteId)
		surface.call("release_control", "id", muteId);
	surface = matrix = mute = null;
	matrixId = muteId = 0;
	muteHeld = muteUsed = muteLatched = false;
	shown = [];
	// The steps held let go, else Lockstep's relays would go on locking them
	for(var s in presses)
		if(lockstepPort)
			outlet(0, "/lockstep/hold", presses[s].pattern, presses[s].track, Number(s), 0);
	presses = {};
	for(var t in sounding)
		outlet(2, [0x80, FirstNote + Number(t), 0]);
	sounding = {};
	if(started)
		status(lockstepPort ? "Lockstep on port " + lockstepPort : "waiting for Lockstep");
}

function notifydeleted()
{
	release();
	if(helloTask)
		helloTask.cancel();
}

// A colour sent just after the grab may be lost: the whole matrix six times, 150 ms apart
function repaintSoon()
{
	if(repaintTask)
		repaintTask.cancel();
	repaints = 0;
	repaintTask = new Task(function()
	{
		repaint(true);
		if(++repaints >= 6)
			arguments.callee.task.cancel();
	}, this);
	repaintTask.interval = 150;
	repaintTask.repeat();
}

function stepColour(s)
{
	if(!view || s >= view[2])
		return Black;
	if(s === playStep)
		return White;
	var v = view[3 + s];
	if(!v)
		return DarkGrey;
	return v >= 64 ? Green : Blue;
}

// A Track's pad: the Track shown white, a Track muted dark, one with trigs green, else blue
function trackColour(t)
{
	if(!view || !tracks)
		return Black;
	if(t === view[1])
		return White;
	return tracks[t] === 2 ? DarkGrey : tracks[t] === 1 ? Green : Blue;
}

// A bank's pad: the bank shown white, the pattern playing's blue, else dark
function bankColour(b)
{
	if(!patterns)
		return Black;
	if(b === bank)
		return White;
	return Math.floor(patterns[0] / BankPatterns) === b ? Blue : DarkGrey;
}

// A pattern's pad in the bank shown: playing white, asked for green, with trigs blue, else dark
function patternColour(i)
{
	if(!patterns)
		return Black;
	var p = bank * BankPatterns + i;
	if(p === patterns[0])
		return White;
	if(p === patterns[1])
		return Green;
	return patterns[3 + p] ? Blue : DarkGrey;
}

// The eighth row: LIVE on its last pad, red while on
function controlColour(col)
{
	if(col !== 7 || !patterns)
		return Black;
	return patterns[2] ? Red : DarkGrey;
}

function colourOf(row, col)
{
	if(row < 2)
		return stepColour(row * 8 + col);
	if(row < 4)
		return trackColour((row - 2) * 8 + col);
	if(row === 4)
		return bankColour(col);
	if(row < 7)
		return patternColour((row - 5) * 8 + col);
	return controlColour(col);
}

function repaint(force)
{
	if(!matrix)
		return;
	for(var row = 0; row < 8; ++row)
		for(var col = 0; col < 8; ++col)
		{
			var c = colourOf(row, col);
			var k = row * 8 + col;
			if(!force && shown[k] === c)
				continue;
			shown[k] = c;
			matrix.call("send_value", col, row, c);
		}
	// The Mute key lit while the mode is latched
	var m = muteLatched ? 127 : 0;
	if(mute && (force || shown[64] !== m))
	{
		shown[64] = m;
		mute.call("send_value", m);
	}
}

// Push's Mute key: held, the Track pads mute; pressed and released without one, it latches the mode or leaves it
function muteKey(args)
{
	if(!args || args[0] !== "value" || args.length < 2)
		return;
	if(Number(args[1]) > 0)
	{
		muteHeld = true;
		muteUsed = false;
		return;
	}
	muteHeld = false;
	if(!muteUsed)
		muteLatched = !muteLatched;
	repaint(false);
}

// A Track's pad pressed: muted or unmuted in the Mute mode, played in LIVE (ticket 25), else shown
function trackPad(t, velocity)
{
	// Let go: the note it played, if any, ends
	if(!velocity)
	{
		if(sounding[t])
			outlet(2, [0x80, FirstNote + t, 0]);
		delete sounding[t];
		return;
	}
	if(muteHeld || muteLatched)
	{
		muteUsed = true;
		if(!tracks)
			return;
		var on = tracks[t] === 2 ? 0 : 1;
		outlet(0, "/lockstep/mute", t, on);
		tracks[t] = on ? 2 : 1;		// until Lockstep tells whether it has trigs
		repaint(false);
		return;
	}
	if(patterns && patterns[2])
	{
		sounding[t] = true;
		outlet(2, [0x90, FirstNote + t, velocity]);
		return;
	}
	outlet(0, "/lockstep/track", t);
}

// The bank, pattern and control rows: a bank shown, a pattern asked for, LIVE turned on or off
function lowerPad(row, col)
{
	if(!patterns)
		return;
	if(row === 4)
	{
		bank = col;
		repaint(false);
	}
	else if(row < 7)
		outlet(0, "/lockstep/pattern", bank * BankPatterns + (row - 5) * 8 + col);
	else if(col === 7)
		outlet(0, "/lockstep/live", patterns[2] ? 0 : 1);
}

// The matrix's value: velocity, column, row (row 0 at the top); velocity 0 when the pad comes up
function pad(args)
{
	if(!args || args[0] !== "value" || args.length < 4 || !view || !lockstepPort)
		return;
	var velocity = Number(args[1]), col = Number(args[2]), row = Number(args[3]);
	if(row === 2 || row === 3)
	{
		trackPad((row - 2) * 8 + col, velocity);
		return;
	}
	if(row > 3)
	{
		if(velocity > 0)
			lowerPad(row, col);
		return;
	}
	var s = row * 8 + col;
	if(s >= view[2])
		return;
	var pattern = view[0], track = view[1];
	if(velocity > 0)
	{
		var empty = !view[3 + s];
		presses[s] = {at: Date.now(), added: empty, locked: false, pattern: pattern, track: track};
		if(empty)
			setTrig(pattern, track, s, velocity);
		// Held, the relays Push turns lock it (ticket 24)
		outlet(0, "/lockstep/hold", pattern, track, s, 1);
		return;
	}
	var p = presses[s];
	delete presses[s];
	if(!p)
		return;
	outlet(0, "/lockstep/hold", p.pattern, p.track, s, 0);
	// A short press removes a trig it neither set nor locked
	if(!p.added && !p.locked && Date.now() - p.at < ShortPress)
		setTrig(p.pattern, p.track, s, 0);
}

// Shown at once, then as Lockstep tells it
function setTrig(pattern, track, s, velocity)
{
	outlet(0, "/lockstep/trig", pattern, track, s, velocity);
	if(view && view[0] === pattern && view[1] === track)
	{
		view[3 + s] = velocity;
		repaint(false);
	}
}
