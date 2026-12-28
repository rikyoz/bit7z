// This is an open source non-commercial project. Dear PVS-Studio, please check it.
// PVS-Studio Static Code Analyzer for C, C++ and C#: http://www.viva64.com

/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "bufferqueue.hpp"

#include <algorithm>
#include <utility> // For std::move

namespace bit7z {

BufferQueue::BufferQueue( std::uint64_t maxMemoryUsage ) : mMemoryUsage{ 0 }, mMaxMemoryUsage{ maxMemoryUsage } {}

auto BufferQueue::pop() -> buffer_t {
    std::unique_lock< std::mutex > lock( mMutex );
    mEmptyCondition.wait(
        lock,
        [ this ]() -> bool {
            return !mQueue.empty() || mFinished;
        }
    );
    if ( mQueue.empty() && mFinished ) {
        mEndReached = true;
        return {};
    }
    buffer_t value{ std::move( mQueue.front() ) };
    mQueue.pop_front();
    mMemoryUsage -= value.size();
    mFullCondition.notify_one();
    return value;
}

void BufferQueue::drain() {
    std::unique_lock< std::mutex > lock( mMutex );
    // Note: if the consumer canceled the queue, the queue stays canceled, so that push() continues to return false.
    if ( mConsumerState == ConsumerState::Reading ) {
        mConsumerState = ConsumerState::Discarding;
    }
    mQueue.clear();
    mMemoryUsage = 0;
    mFullCondition.notify_all();
    mEmptyCondition.wait(
        lock,
        [ this ]() -> bool {
            return mFinished;
        }
    );
    mEndReached = true;
}

void BufferQueue::cancel() noexcept {
    const std::lock_guard< std::mutex > lock( mMutex );
    mConsumerState = ConsumerState::Canceled;
    mQueue.clear();
    mMemoryUsage = 0;
    mFullCondition.notify_all();
}

auto BufferQueue::reachedError() const -> std::exception_ptr {
    const std::lock_guard< std::mutex > lock( mMutex );
    if ( !mEndReached ) {
        return {};
    }
    return mError;
}

auto BufferQueue::push( buffer_t&& item ) -> bool {
    std::unique_lock< std::mutex > lock( mMutex );
    mFullCondition.wait(
        lock,
        [ this, &item ]() -> bool {
            // Do not wait if one of these conditions is true:
            // - The consumer canceled or drains the queue. The consumer will not pop more buffers to make space.
            // - The queue is empty. The last condition is always false for a buffer with a size of mMaxMemoryUsage
            //   or more. Without this condition, push() waits forever for this buffer.
            // - The queue has space for the buffer.
            return mConsumerState != ConsumerState::Reading ||
                   mQueue.empty() ||
                   mMemoryUsage + item.size() < mMaxMemoryUsage;
        }
    );
    if ( mConsumerState == ConsumerState::Canceled ) {
        return false;
    }
    if ( mConsumerState == ConsumerState::Discarding ) {
        return true;
    }
    mMemoryUsage += item.size();
    mQueue.push_back( std::move( item ) );
    mEmptyCondition.notify_one();
    return true;
}

void BufferQueue::notifyFinished( std::exception_ptr error ) {
    const std::lock_guard< std::mutex > lock( mMutex );
    mError = std::move( error ); // NOSONAR
    mFinished = true;
    mEmptyCondition.notify_one();
}

auto BufferQueue::isCanceled() const noexcept -> bool {
    return mConsumerState == ConsumerState::Canceled;
}

auto BufferQueue::isDiscarding() const noexcept -> bool {
    return mConsumerState == ConsumerState::Discarding;
}

auto BufferQueue::empty() const -> bool {
    const std::lock_guard< std::mutex > lock( mMutex );
    return mQueue.empty();
}

} // namespace bit7z
