// Lockstep's costs outside the voices, by hand (not in the gate): what a measure before and after a change of the
// editor or the Processor compares. Prints the private memory an instance and its editor take, the time an editor
// takes to open, the layouts and the time a frame costs on each page at rest and while the host plays, what a scroll
// of Browse costs, and what a block costs with the transport stopped and playing. Blocks of 256 at 44.1 kHz; the data
// folder its own, the instance started as a new one is (the factory's Kits and patterns).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi")
#pragma comment(lib, "winmm")
#endif

#include "edDrumsEditor.h"
#include "edDrumsHitPreview.h"

namespace
{
	using namespace elektron::drums;
	using Clock = std::chrono::steady_clock;

	constexpr int Block = 256;
	constexpr double Rate = 44100;

	double privateMb()
	{
#ifdef _WIN32
		PROCESS_MEMORY_COUNTERS_EX counters{};
		GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
			sizeof(counters));
		return static_cast<double>(counters.PrivateUsage) / (1024.0 * 1024.0);
#else
		return 0.0;
#endif
	}

	double usSince(const Clock::time_point _start)
	{
		return std::chrono::duration<double, std::micro>(Clock::now() - _start).count();
	}

	class Transport final : public juce::AudioPlayHead
	{
	public:
		juce::Optional<PositionInfo> getPosition() const override
		{
			PositionInfo info;
			info.setBpm(120);
			info.setIsPlaying(playing);
			info.setPpqPosition(quarters);
			return info;
		}
		bool playing = false;
		double quarters = 0;
	};

	struct Host
	{
		Processor processor;
		Transport transport;
		juce::AudioBuffer<float> buffer;
		juce::MidiBuffer midi;

		Host()
		{
			processor.setRateAndBufferSizeDetails(Rate, Block);
			processor.prepareToPlay(Rate, Block);
			processor.setPlayHead(&transport);
			buffer.setSize(processor.getTotalNumOutputChannels(), Block);
		}
		~Host() { processor.setPlayHead(nullptr); }

		void block()
		{
			midi.clear();
			processor.processBlock(buffer, midi);
			if(transport.playing)
				transport.quarters += Block / Rate * 2.0;
		}
	};

	// The editor's _area painted whole into an image in memory. JUCE 9 makes an Image a Direct2D bitmap on Windows,
	// which a paint copies whole between the GPU and memory (7 ms a paint, whatever its clip): the window draws on its
	// own surface (windowFrames), and what is measured here is the editor's paint on the software renderer, as JUCE 7
	// had it
	juce::Image memoryImage(const int _w, const int _h)
	{
		return juce::Image(juce::Image::ARGB, _w, _h, true, juce::SoftwareImageType());
	}

	void paintInMemory(Editor& _editor, const juce::Rectangle<int> _area)
	{
		auto image = memoryImage(_area.getWidth(), _area.getHeight());
		juce::Graphics g(image);
		g.setOrigin(-_area.getPosition());
		g.reduceClipRegion(_area);
		_editor.paintEntireComponent(g, true);
	}

	// The calling thread's processor time so far, in microseconds: the message thread's, where the window paints on
	// either renderer (the Processor's previews render on threads of their own)
	double threadUs()
	{
#ifdef _WIN32
		FILETIME created, exited, kernel, user;
		GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user);
		const auto us = [](const FILETIME& _t)
		{
			return static_cast<double>((static_cast<uint64_t>(_t.dwHighDateTime) << 32) | _t.dwLowDateTime) / 10;
		};
		return us(kernel) + us(user);
#else
		return 0.0;
#endif
	}

	const char* pageName(const Editor::Page _page)
	{
		static const char* const Names[]{"Sound", "Seq", "Master", "FX", "Kits", "Browse"};
		return Names[static_cast<int>(_page)];
	}

	// What a block costs: the least of 5 runs' means, and the worst block of all
	void blocks(Host& _host, const char* _what)
	{
		double least = 1e9, worst = 0;
		for(int run = 0; run < 5; ++run)
		{
			double sum = 0;
			for(int i = 0; i < 1000; ++i)
			{
				const auto start = Clock::now();
				_host.block();
				const double us = usSince(start);
				sum += us;
				worst = std::max(worst, us);
			}
			least = std::min(least, sum / 1000);
		}
		std::printf("block, %s: %.1f us a block of 256 (%.2f %% of its %.0f us), worst %.0f us\n", _what, least,
			100 * least / (Block / Rate * 1e6), Block / Rate * 1e6, worst);
	}

	// A frame each block for _seconds of audio, 172 a second as a 165 Hz display gives them: the layouts built, what a
	// frame costs, what drawing what it repaints costs, and the share of the message thread's core both take
	void frames(Host& _host, Editor& _editor, const double _seconds, const char* _what)
	{
		const int layouts = _editor.layouts();
		const int total = static_cast<int>(_seconds * Rate / Block);
		double sum = 0, worst = 0, painted = 0, paintWorst = 0;
		int count = 0, repainted = 0;
		// What the frame repainted, drawn as the window draws it: its areas clipped, in one paint
		auto image = memoryImage(_editor.getWidth(), _editor.getHeight());
		for(int b = 0; b < total; ++b)
		{
			_host.block();
			const auto start = Clock::now();
			_editor.tick(Block / Rate);
			const double us = usSince(start);
			sum += us;
			worst = std::max(worst, us);
			++count;
			if(_editor.repainted() == 0)
				continue;
			++repainted;
			const auto paintStart = Clock::now();
			{
				juce::Graphics g(image);
				g.reduceClipRegion(_editor.repaintedPixels());
				_editor.paintEntireComponent(g, true);
			}
			const double paintUs = usSince(paintStart);
			painted += paintUs;
			paintWorst = std::max(paintWorst, paintUs);
		}
		std::printf("frames, %s: %d layouts in %d frames, %d repainting; %.1f us a frame, worst %.0f us; "
			"drawn %.1f us a frame repainting, worst %.0f us; %.1f %% of a core\n", _what, _editor.layouts() - layouts,
			count, repainted, sum / count, worst, repainted ? painted / repainted : 0.0, paintWorst,
			(sum + painted) / (_seconds * 1e6) * 100);
	}

	// The window's messages handled, its paints among them (a renderer may paint at the display's vblank, not at once)
	void pumpMessages()
	{
#ifdef _WIN32
		MSG msg;
		while(PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
#endif
	}

	// The same frames in a window on the display, paced to real time (a frame a block, 172 a second), its paints on the
	// renderer _engine names (JUCE 9 on Windows: "Software Renderer", GDI, or "Direct2D"): what the message thread
	// spends on the frames and their paints, the blocks set apart, a frame and as a share of a core at 172 a second
	void windowFrames(Host& _host, Editor& _editor, const double _seconds, const juce::String& _engine,
		const char* _what)
	{
		auto* peer = _editor.getPeer();
		const int engine = peer ? peer->getAvailableRenderingEngines().indexOf(_engine) : -1;
		if(engine < 0)
		{
			std::printf("window, %s: no %s renderer\n", _what, _engine.toRawUTF8());
			return;
		}
		peer->setCurrentRenderingEngine(engine);
		_editor.repaint();
		peer->performAnyPendingRepaintsNow();
		pumpMessages();
		const int total = static_cast<int>(_seconds * Rate / Block);
		const auto period = std::chrono::duration<double>(Block / Rate);
		double blocks = 0;
		int repainted = 0;
		const double cpuStart = threadUs();
		const auto start = Clock::now();
		for(int b = 0; b < total; ++b)
		{
			const auto blockStart = Clock::now();
			_host.block();
			blocks += usSince(blockStart);
			_editor.tick(Block / Rate);
			repainted += _editor.repainted() != 0 ? 1 : 0;
			peer->performAnyPendingRepaintsNow();
			// Until the next frame's time, the window's messages handled as they come
			const auto next = start + std::chrono::duration_cast<Clock::duration>(period * (b + 1));
			do
			{
				pumpMessages();
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			} while(Clock::now() < next);
		}
		const double wall = usSince(start), cpu = threadUs() - cpuStart - blocks;
		std::printf("window, %s on %s: %d frames repainting of %d in %.2f s; %.1f us of the message thread a frame, "
			"%.1f %% of a core at 172 a second\n", _what, _engine.toRawUTF8(), repainted, total, wall / 1e6,
			cpu / total, cpu / total * (Rate / Block) / 1e4);
	}

	juce::MouseEvent mouse(juce::Component& _c, const juce::Point<int> _at)
	{
		const auto now = juce::Time::getCurrentTime();
		return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), _at.toFloat(),
			juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &_c, &_c, now, _at.toFloat(), now, 0, false);
	}

	void run()
	{
		const double start = privateMb();
		{
			// What the sampled data an instance reads at load costs, the flash image's if there is one
			const auto opening = Clock::now();
			const auto image = Library::findFlashImage({});
			const auto library = image.empty() ? std::make_unique<Library>() : std::make_unique<Library>(image);
			std::printf("library: %.1f MB, read in %.1f ms (%s)\n", privateMb() - start, usSince(opening) / 1000,
				image.empty() ? "no flash image" : "the flash image");
			// A preview's engine, made fresh for each render (HitPreview), and a Hit rendered on it
			const auto built = Clock::now();
			for(int i = 0; i < 10; ++i)
				Engine engine(*library);
			const double build = usSince(built) / 10000;
			const auto rendered = Clock::now();
			for(int i = 0; i < 10; ++i)
			{
				Engine engine(*library);
				HitPreview::render(engine, 0);
			}
			std::printf("a preview: %.2f ms to make its engine, %.2f ms with a Hit of Track 1 rendered\n", build,
				usSince(rendered) / 10000);
			const double before = privateMb();
			{
				Engine engine(*library);
				std::printf("an engine: %.1f MB\n", privateMb() - before);
			}
		}
		{
			// The sequencer: what a copy holds, and what an edit's copy for the audio thread costs (publishSequencer)
			Host edited;
			const auto& from = edited.processor.sequencer();
			const double before = privateMb();
			auto copy = std::make_unique<Sequencer>();
			const auto copied = Clock::now();
			for(int i = 0; i < 20; ++i)
				copy->copyEdits(from);
			std::printf("a sequencer: %.1f MB a copy with the factory's patterns, %.2f ms an edit's copy\n",
				privateMb() - before, usSince(copied) / 20000);
		}
		auto host = std::make_unique<Host>();
		const double withProcessor = privateMb();
		std::printf("memory: %.1f MB at the start, an instance %.1f MB\n", start, withProcessor - start);

		const auto opening = Clock::now();
		auto editor = std::make_unique<Editor>(host->processor);
		const double constructed = usSince(opening) / 1000;
		editor->tick();
		paintInMemory(*editor, editor->getLocalBounds());
		const double drawn = usSince(opening) / 1000;
		const double withEditor = privateMb();
		std::printf("editor: open %.1f ms (constructed %.1f, first frame drawn %.1f), %.1f MB\n", drawn, constructed,
			drawn - constructed, withEditor - withProcessor);
		// The whole window drawn again, as a layout repaints it: the most a display's frame asks of the paint
		{
			double sum = 0, worst = 0;
			const int count = 20;
			for(int i = 0; i < count; ++i)
			{
				const auto t = Clock::now();
				paintInMemory(*editor, editor->getLocalBounds());
				const double us = usSince(t);
				sum += us;
				worst = std::max(worst, us);
			}
			std::printf("the whole window drawn (%dx%d): %.2f ms, worst %.2f ms\n", editor->getWidth(),
				editor->getHeight(), sum / count / 1000, worst / 1000);
		}
		{
			Host second;
			const double secondProcessor = privateMb();
			Editor secondEditor(second.processor);
			secondEditor.tick();
			paintInMemory(secondEditor, secondEditor.getLocalBounds());
			std::printf("a second instance: %.1f MB, its editor %.1f MB\n", secondProcessor - withEditor,
				privateMb() - secondProcessor);
		}

		using P = Editor::Page;
		for(const auto page : {P::Sound, P::Seq, P::Master, P::Fx, P::Kits, P::Browse})
		{
			editor->showPage(page);
			editor->tick();
			frames(*host, *editor, 4, (juce::String(pageName(page)) + " at rest").toRawUTF8());
		}
		host->transport.playing = true;
		for(const auto page : {P::Sound, P::Seq, P::Master, P::Fx, P::Kits, P::Browse})
		{
			editor->showPage(page);
			if(page == P::Seq)
				editor->showSeqTab(0);
			editor->tick();
			frames(*host, *editor, 8, (juce::String(pageName(page)) + " playing").toRawUTF8());
		}
		// The same pages playing in a window on the display, on each renderer; first the loop alone, Sound stopped (no
		// repaint), what the others' share of a core holds besides their paints. Waits of 1 ms between frames
#ifdef _WIN32
		timeBeginPeriod(1);
#endif
		editor->addToDesktop(juce::ComponentPeer::windowHasTitleBar);
		editor->setVisible(true);
		for(const auto& engine : {juce::String("Software Renderer"), juce::String("Direct2D")})
		{
			host->transport.playing = false;
			editor->showPage(P::Sound);
			editor->tick();
			windowFrames(*host, *editor, 4, engine, "the loop alone (Sound stopped)");
			host->transport.playing = true;
			for(const auto page : {P::Sound, P::Master, P::Browse})
			{
				editor->showPage(page);
				editor->tick();
				windowFrames(*host, *editor, 4, engine, pageName(page));
			}
		}
		editor->removeFromDesktop();
#ifdef _WIN32
		timeEndPeriod(1);
#endif
		host->transport.playing = false;

		// Browse's machines scrolled down and back: a wheel's step and the frame after it
		editor->showPage(P::Browse);
		editor->showBrowseLibrary(3);
		editor->tick();
		{
			const int layouts = editor->layouts();
			double sum = 0, worst = 0, laid = 0;
			const int steps = 60;
			for(int i = 0; i < steps; ++i)
			{
				juce::MouseWheelDetails wheel{};
				wheel.deltaY = i < steps / 2 ? -1.0f : 1.0f;
				const auto t = Clock::now();
				editor->mouseWheelMove(mouse(*editor, {900, 500}), wheel);
				editor->tick();
				laid += usSince(t);
				// What the wheel repaints
				paintInMemory(*editor, editor->browsePage().rowsArea());
				const double us = usSince(t);
				sum += us;
				worst = std::max(worst, us);
			}
			std::printf("Browse's machines, a wheel's step drawn: %.2f ms (laid out %.2f), worst %.2f ms, "
				"%d layouts in %d steps\n", sum / steps / 1000, laid / steps / 1000, worst / 1000,
				editor->layouts() - layouts, steps);
		}
		editor->showPage(P::Sound);
		editor.reset();

		blocks(*host, "stopped, no editor");
		host->transport.playing = true;
		blocks(*host, "playing the factory's pattern, no editor");
	}
}

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("edDrumsPerfBenchData");
	root.deleteRecursively();
	_putenv_s("GEARMULATOR_DATA_ROOT", root.getFullPathName().toRawUTF8());
	const juce::ScopedJuceInitialiser_GUI juce;
	run();
	return 0;
}
