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
#include <cstddef>
#include <condition_variable>
#include <deque>
#include <mutex>

namespace bit7z {

class BufferQueue final {
    public:
        explicit BufferQueue( std::uint64_t maxMemoryUsage );

        BufferQueue( const BufferQueue& ) = delete;

        BufferQueue( BufferQueue&& other ) = delete;

        auto operator=( const BufferQueue& ) -> BufferQueue& = delete;

        auto operator=( BufferQueue&& ) -> BufferQueue& = delete;

        ~BufferQueue() = default;

        auto pop() -> buffer_t;

        // Makes push() give up, waking it if it waits for room, and discards the data queued so far: the consumer won't
        // pop anything anymore.
        void cancel() noexcept;

        // Pushes the given buffer, waiting for room if needed; returns false, pushing nothing, if the consumer
        // canceled (see cancel).
        BIT7Z_NODISCARD auto push( buffer_t&& item ) -> bool;

        void notifyFinished();

        BIT7Z_NODISCARD auto isCanceled() const noexcept -> bool;

        auto empty() const -> bool;

    private:
        std::deque< buffer_t > mQueue;
        mutable std::mutex mMutex;
        std::condition_variable mEmptyCondition;
        std::condition_variable mFullCondition;
        // Note: guarded by mMutex; it only counts the queued buffers, all in memory at once, so it fits in a size_t.
        std::size_t mMemoryUsage;
        std::uint64_t mMaxMemoryUsage;
        // Note: set under mMutex, so that push() can't miss the wake-up; atomic, so that isCanceled() locks nothing.
        std::atomic_bool mCanceled{ false };
        // Note: mMutex protects the members below.
        bool mFinished{ false };
};

} // namespace bit7z

#endif //BUFFERQUEUE_HPP
