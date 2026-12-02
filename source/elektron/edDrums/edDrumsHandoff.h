#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// What the message thread hands the audio thread without a lock (ticket 30 of .scratch/elektron-drums-v1): each a
// writer thread and a reader thread, the reader never allocating, freeing nor waiting. The Processor's samples, slices
// and audition go through a Mailbox, its sequencer through a TripleBuffer, its Kits read ahead through a Retirement.
// Without JUCE
namespace elektron::drums::handoff
{
	// What a mail's reader does with it: copies what it needs as it takes it (the writer frees it once taken), or reads
	// it in place until it takes a later one (the writer frees it once a later one is taken)
	enum class Hold { WhileTaking, UntilReplaced };

	// The latest wins: the writer posts a T, which replaces one posted and not yet taken; the reader takes the latest.
	// The writer frees what the reader is done with, at its next post and at prune
	template<typename T, Hold H>
	class Mailbox
	{
	public:
		Mailbox() = default;
		Mailbox(const Mailbox&) = delete;
		Mailbox& operator=(const Mailbox&) = delete;

		// Writer: _value posted; what it replaces, never taken, goes at once
		void post(T _value)
		{
			auto letter = std::make_unique<Letter>(Letter{std::move(_value), ++m_serial});
			auto* sent = letter.get();
			m_flight.push_back(std::move(letter));
			if(const auto* old = m_box.exchange(sent, std::memory_order_acq_rel))
				m_flight.erase(std::find_if(m_flight.begin(), m_flight.end(),
					[old](const auto& _l) { return _l.get() == old; }));
			prune();
		}

		// Writer: frees what the reader is done with
		void prune()
		{
			const uint32_t done = m_done.load(std::memory_order_acquire);
			m_flight.erase(std::remove_if(m_flight.begin(), m_flight.end(), [done](const auto& _l)
			{
				return H == Hold::WhileTaking ? _l->serial <= done : _l->serial < done;
			}), m_flight.end());
		}

		// Writer: the letters it holds, for tests
		size_t held() const { return m_flight.size(); }

		// Reader: _use given the latest posted since it last took, if one was; whether one was. The writer frees it no
		// sooner than _use has returned (WhileTaking), or than the reader takes a later one (UntilReplaced: a pointer
		// _use keeps stays good until then)
		template<typename F>
		bool take(F&& _use)
		{
			if(!m_box.load(std::memory_order_acquire))
				return false;
			auto* letter = m_box.exchange(nullptr, std::memory_order_acq_rel);
			if(!letter)
				return false;
			_use(letter->value);
			m_done.store(letter->serial, std::memory_order_release);
			return true;
		}

	private:
		struct Letter
		{
			T value;
			uint32_t serial;
		};
		std::atomic<Letter*> m_box{nullptr};
		std::atomic<uint32_t> m_done{0};
		std::vector<std::unique_ptr<Letter>> m_flight;		// the writer's: every letter the reader may still read
		uint32_t m_serial = 0;
	};

	// A snapshot published: the writer fills its spare and publishes it, the reader moves to the latest published.
	// Three T change hands; the reader keeps the one it reads until it moves, and not one instant longer: the one it
	// leaves may be the writer's spare at its next publish, so what the reader carries over it copies out before it
	// moves
	template<typename T>
	class TripleBuffer
	{
	public:
		explicit TripleBuffer(std::array<std::unique_ptr<T>, 3> _items) : m_items(std::move(_items)) {}
		TripleBuffer(const TripleBuffer&) = delete;
		TripleBuffer& operator=(const TripleBuffer&) = delete;

		// Writer: the one it fills, then publishes, which gives it another to fill
		T& spare() { return *m_items[static_cast<size_t>(m_spare)]; }
		void publish()
		{
			m_spare = m_middle.exchange(m_spare | Fresh, std::memory_order_acq_rel) & 3;
		}

		// Reader: whether one was published since it last moved; moves to it; the one it reads
		bool fresh() const { return m_middle.load(std::memory_order_acquire) & Fresh; }
		void move()
		{
			if(fresh())
				m_reading = m_middle.exchange(m_reading, std::memory_order_acq_rel) & 3;
		}
		T& reading() { return *m_items[static_cast<size_t>(m_reading)]; }

	private:
		static constexpr int Fresh = 4;
		std::array<std::unique_ptr<T>, 3> m_items;
		int m_reading = 0, m_spare = 1;		// the reader's, the writer's
		std::atomic<int> m_middle{2};
	};

	// What the writer replaced while the reader may still read it within a block: freed once a block has ended since
	template<typename T>
	class Retirement
	{
	public:
		// Reader: a block ended; it reads what the writer replaces only after, in the next block. Sequentially
		// consistent, as the writer's count: the writer's store of a replacement and its read of the count must not
		// pass each other, nor the reader's count and its read of what is stored (a store then a load, which even x86
		// reorders)
		void blockDone()
		{
			m_blocks.fetch_add(1, std::memory_order_seq_cst);
			std::atomic_thread_fence(std::memory_order_seq_cst);
		}

		// Writer: _old replaced, after its replacement was stored where the reader looks; freed once a block ends
		void retire(std::unique_ptr<T> _old)
		{
			if(!_old)
				return;
			std::atomic_thread_fence(std::memory_order_seq_cst);
			m_retired.emplace_back(std::move(_old), m_blocks.load(std::memory_order_seq_cst));
		}
		// Writer: the blocks ended, then frees those a block had ended since at _done. The count read before the writer
		// takes what a block may have handed back of one (the Processor's Kit switched), so that it is not freed first
		uint64_t blocks() const { return m_blocks.load(std::memory_order_acquire); }
		void prune(const uint64_t _done)
		{
			m_retired.erase(std::remove_if(m_retired.begin(), m_retired.end(),
				[_done](const auto& _r) { return _done > _r.second; }), m_retired.end());
		}
		size_t held() const { return m_retired.size(); }

	private:
		std::vector<std::pair<std::unique_ptr<T>, uint64_t>> m_retired;
		std::atomic<uint64_t> m_blocks{0};
	};
}
