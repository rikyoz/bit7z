/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef BUFFERQUEUE_HPP
#define BUFFERQUEUE_HPP

#include "bittypes.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>

namespace bit7z {

/**
 * @brief A single-producer/single-consumer queue of buffers, with a limit on the memory that the buffers use.
 *
 * The producer extracts an item from an archive, on a different thread. An archive reader reads this item through
 * the consumer, which is a stream (see CSynchronizedInStream). If necessary, pop() and push() wait for the other
 * thread. The consumer can also cancel the queue to stop the producer (see cancel).
 */
class BufferQueue final {
    public:
        explicit BufferQueue( std::uint64_t maxMemoryUsage );

        BufferQueue( const BufferQueue& ) = delete;

        BufferQueue( BufferQueue&& other ) = delete;

        auto operator=( const BufferQueue& ) -> BufferQueue& = delete;

        auto operator=( BufferQueue&& ) -> BufferQueue& = delete;

        ~BufferQueue() = default;

        /**
         * @brief Removes the first buffer from the queue, in FIFO order. If the queue is empty, pop() waits for
         *        a buffer.
         *
         * @return the first buffer, or an empty buffer at the end of the data. The producer does not push empty
         *         buffers (see CSynchronizedOutStream::Write).
         */
        auto pop() -> buffer_t;

        /**
         * @brief After this call, push() always returns false. If a push() call already waits for space, it returns
         *        false immediately.
         *
         * It discards the queued data, because the consumer will not pop more buffers.
         */
        void cancel() noexcept;

        /**
         * @brief Adds a buffer to the queue. If the queue is full, push() waits for space.
         *
         * @param item the buffer to add.
         *
         * @return true, or false if the consumer canceled the queue (see cancel). If false, push() does not add
         *         the buffer.
         */
        BIT7Z_NODISCARD auto push( buffer_t&& item ) -> bool;

        /**
         * @brief Marks the end of the data.
         */
        void notifyFinished();

        /**
         * @return true if the consumer canceled the queue (see cancel).
         */
        BIT7Z_NODISCARD auto isCanceled() const noexcept -> bool;

        /**
         * @return true if the queue contains no buffers.
         */
        auto empty() const -> bool;

    private:
        std::deque< buffer_t > mQueue;
        mutable std::mutex mMutex;
        std::condition_variable mEmptyCondition;
        std::condition_variable mFullCondition;
        // Note: mMutex protects this value. The value is the total size of the queued buffers. Because all these
        // buffers are in memory at the same time, a size_t can contain the value.
        std::size_t mMemoryUsage;
        std::uint64_t mMaxMemoryUsage;
        // Note: change this value only while mMutex is locked. If not, push() can start to wait after the change,
        // and wait forever. The value is atomic, so that isCanceled() does not lock mMutex.
        std::atomic_bool mCanceled{ false };
        // Note: mMutex protects the members below.
        bool mFinished{ false };
};

} // namespace bit7z

#endif //BUFFERQUEUE_HPP
