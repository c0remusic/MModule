// The hand-offs of edDrumsHandoff.h (ticket 30 of .scratch/elektron-drums-v1), each under stress on two threads: a
// writer posting, publishing or replacing as fast as it can, a reader taking and reading. What the reader reads is
// whole and in order, never freed under it (a value freed is overwritten first, which the reader would see), and the
// writer holds a bounded number in the end
#include "edDrumsHandoff.h"

#include <chrono>
#include <cstdio>
#include <thread>

using namespace elektron::drums::handoff;

namespace
{
	int failures = 0;

	void check(const bool _ok, const char* _what)
	{
		std::printf("%s %s\n", _ok ? "PASS" : "FAIL", _what);
		if(!_ok)
			++failures;
	}

	constexpr uint32_t Freed = 0xdeadbeef;
	constexpr auto Run = std::chrono::milliseconds(1500);

	// A value whose words all say its id, overwritten as it is freed
	struct Value
	{
		uint32_t id = 0;
		std::vector<uint32_t> words;
		Value() = default;
		explicit Value(const uint32_t _id) : id(_id), words(64 + _id % 64, _id) {}
		Value(Value&&) = default;
		Value& operator=(Value&&) = default;
		~Value()
		{
			id = Freed;
			std::fill(words.begin(), words.end(), Freed);
		}
		bool whole() const
		{
			return id != Freed && std::all_of(words.begin(), words.end(),
				[this](const uint32_t _w) { return _w == id; });
		}
	};

	template<Hold H>
	void mailbox(const char* _name)
	{
		Mailbox<Value, H> box;
		std::atomic<bool> stop{false};
		std::atomic<uint32_t> lastTaken{0};
		bool whole = true, ordered = true;
		uint64_t taken = 0;
		std::thread reader([&]
		{
			const Value* held = nullptr;
			uint32_t last = 0;
			while(!stop.load(std::memory_order_acquire) || held == nullptr || last < 1)
			{
				box.take([&](const Value& _v)
				{
					whole = whole && _v.whole();
					ordered = ordered && _v.id > last;
					last = _v.id;
					++taken;
					held = &_v;
				});
				// UntilReplaced: the one taken is the reader's until the next one; read it again meanwhile
				if(H == Hold::UntilReplaced && held)
					whole = whole && held->whole();
				lastTaken.store(last, std::memory_order_release);
				if(stop.load(std::memory_order_acquire) && last >= 1)
				{
					// The last one posted, taken
					box.take([&](const Value& _v)
					{
						whole = whole && _v.whole();
						last = _v.id;
						lastTaken.store(last, std::memory_order_release);
					});
					break;
				}
			}
		});
		uint32_t posted = 0;
		const auto until = std::chrono::steady_clock::now() + Run;
		while(std::chrono::steady_clock::now() < until)
		{
			box.post(Value(++posted));
			box.prune();
		}
		stop.store(true, std::memory_order_release);
		reader.join();
		box.prune();
		std::printf("  %s: %u posted, %llu taken, %zu held at the end\n", _name, posted,
			static_cast<unsigned long long>(taken), box.held());
		check(whole && ordered && lastTaken.load() == posted && box.held() <= 1 && taken > 100,
			_name);
	}

	void tripleBuffer()
	{
		std::array<std::unique_ptr<Value>, 3> items{std::make_unique<Value>(0), std::make_unique<Value>(0),
			std::make_unique<Value>(0)};
		TripleBuffer<Value> buffer(std::move(items));
		std::atomic<bool> stop{false};
		bool whole = true, ordered = true;
		uint32_t last = 0;
		uint64_t moves = 0;
		std::thread reader([&]
		{
			for(;;)
			{
				const bool stopping = stop.load(std::memory_order_acquire);
				if(buffer.fresh())
				{
					buffer.move();
					++moves;
				}
				const auto& v = buffer.reading();
				whole = whole && v.id != Freed && std::all_of(v.words.begin(), v.words.end(),
					[&v](const uint32_t _w) { return _w == v.id; });
				ordered = ordered && v.id >= last;
				last = v.id;
				if(stopping)
					break;
			}
		});
		uint32_t published = 0;
		const auto until = std::chrono::steady_clock::now() + Run;
		while(std::chrono::steady_clock::now() < until)
		{
			buffer.spare() = Value(++published);
			buffer.publish();
		}
		stop.store(true, std::memory_order_release);
		reader.join();
		std::printf("  the triple buffer: %u published, %llu moves, the reader at %u in the end\n", published,
			static_cast<unsigned long long>(moves), last);
		check(whole && ordered && last == published && moves > 100,
			"the triple buffer: each read whole, in order, the last published read last");
	}

	void retirement()
	{
		Retirement<Value> retired;
		std::atomic<Value*> current{nullptr};
		auto owned = std::make_unique<Value>(1);
		current.store(owned.get(), std::memory_order_release);
		std::atomic<bool> stop{false};
		bool whole = true;
		uint64_t blocks = 0;
		std::thread reader([&]
		{
			while(!stop.load(std::memory_order_acquire))
			{
				// A block: the one stored read several times, then the block ends
				const auto* v = current.load(std::memory_order_acquire);
				for(int i = 0; i < 8; ++i)
					whole = whole && v->whole();
				retired.blockDone();
				++blocks;
			}
		});
		uint32_t replaced = 1;
		size_t most = 0;
		const auto until = std::chrono::steady_clock::now() + Run;
		while(std::chrono::steady_clock::now() < until)
		{
			auto next = std::make_unique<Value>(++replaced);
			current.store(next.get(), std::memory_order_release);
			retired.retire(std::move(owned));
			owned = std::move(next);
			retired.prune(retired.blocks());
			most = std::max(most, retired.held());
		}
		stop.store(true, std::memory_order_release);
		reader.join();
		retired.blockDone();
		retired.prune(retired.blocks());
		std::printf("  the retirement: %u replaced over %llu blocks, %zu held at most, %zu in the end\n", replaced,
			static_cast<unsigned long long>(blocks), most, retired.held());
		check(whole && retired.held() == 0 && blocks > 100,
			"the retirement: what a block reads never freed under it, all freed once blocks have ended");
	}
}

int main()
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	mailbox<Hold::WhileTaking>("a mailbox copied as taken: each taken whole, in order, the last posted taken last");
	mailbox<Hold::UntilReplaced>(
		"a mailbox read until replaced: the one held whole until the next, the last taken last");
	tripleBuffer();
	retirement();
	std::printf(failures ? "FAILED: %d failure(s)\n" : "PASSED: %d failure(s)\n", failures);
	return failures ? 1 : 0;
}
