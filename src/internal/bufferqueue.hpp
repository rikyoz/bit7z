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
#include <exception>
#include <mutex>

namespace bit7z {

/**
 * @brief A single-producer/single-consumer queue of buffers, with a limit on the memory that the buffers use.
 *
 * The producer extracts an item from an archive, on a different thread. An archive reader reads this item through
 * the consumer, which is a stream (see CSynchronizedInStream). If necessary, pop() and push() wait for the other
 * thread. The queue also sends the exception from the producer to the consumer (see reachedError). The consumer can
 * cancel the queue to stop the producer (see cancel).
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
         * @brief Discards the queued data and the data that the producer pushes after this call. Then drain() waits
         *        for the end of the data. It is not necessary for the producer to copy the data that it pushes
         *        (see isDiscarding).
         *
         * @note Call drain() only if notifyFinished() was called, or if a producer will call it. If not, drain() waits
         *       forever.
         */
        void drain();

        /**
         * @brief After this call, push() always returns false. If a push() call already waits for space, it returns
         *        false immediately.
         *
         * It discards the queued data, because the consumer will not pop more buffers.
         */
        void cancel() noexcept;

        /**
         * @return null until pop() or drain() reaches the end of the data. After this, the exception from the producer
         *         (see notifyFinished), or null if there is no exception. This value does not change.
         */
        BIT7Z_NODISCARD auto reachedError() const -> std::exception_ptr;

        /**
         * @brief Adds a buffer to the queue. If the queue is full, push() waits for space.
         *
         * @param item the buffer to add.
         *
         * @return true, or false if the consumer canceled the queue (see cancel). If false, push() does not add
         *         the buffer. If the consumer drains the queue (see drain), push() discards the buffer.
         */
        BIT7Z_NODISCARD auto push( buffer_t&& item ) -> bool;

        /**
         * @brief Marks the end of the data.
         *
         * @param error the exception from the producer, or null if there is no exception (see reachedError).
         */
        void notifyFinished( std::exception_ptr error = nullptr );

        /**
         * @return true if the consumer canceled the queue (see cancel).
         */
        BIT7Z_NODISCARD auto isCanceled() const noexcept -> bool;

        /**
         * @return true if the consumer drains the queue (see drain). In this condition, the queue discards all
         *         the data that the producer pushes.
         */
        BIT7Z_NODISCARD auto isDiscarding() const noexcept -> bool;

        /**
         * @return true if the queue contains no buffers.
         */
        auto empty() const -> bool;

    private:
        /**
         * @brief What the consumer does with the rest of the data. The state changes in one direction only: from
         *        Reading to Discarding (see drain) or to Canceled (see cancel), and from Discarding to Canceled.
         *        drain() does not change the state from Canceled to Discarding.
         */
        enum struct ConsumerState : std::uint8_t {
            Reading,
            Discarding,
            Canceled
        };

        std::deque< buffer_t > mQueue;
        mutable std::mutex mMutex;
        std::condition_variable mEmptyCondition;
        std::condition_variable mFullCondition;
        // Note: mMutex protects this value. The value is the total size of the queued buffers. Because all these
        // buffers are in memory at the same time, a size_t can contain the value.
        std::size_t mMemoryUsage;
        std::uint64_t mMaxMemoryUsage;
        // Note: change this value only while mMutex is locked. If not, push() can start to wait after the change,
        // and wait forever. The value is atomic, so that isCanceled() and isDiscarding() do not lock mMutex.
        std::atomic< ConsumerState > mConsumerState{ ConsumerState::Reading };
        // Note: mMutex protects the members below.
        std::exception_ptr mError;
        bool mFinished{ false };
        bool mEndReached{ false };
};

} // namespace bit7z

#endif //BUFFERQUEUE_HPP
