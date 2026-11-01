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
        return {};
    }
    buffer_t value{ std::move( mQueue.front() ) };
    mQueue.pop_front();
    mMemoryUsage -= value.size();
    mFullCondition.notify_one();
    return value;
}

void BufferQueue::cancel() noexcept {
    const std::lock_guard< std::mutex > lock( mMutex );
    mCancelled = true;
    mQueue.clear();
    mMemoryUsage = 0;
    mFullCondition.notify_all();
}

auto BufferQueue::push( buffer_t&& item ) -> bool {
    std::unique_lock< std::mutex > lock( mMutex );
    mFullCondition.wait(
        lock,
        [ this, &item ]() -> bool {
            // Also let a lone item through when the queue is empty, even if it alone exceeds
            // mMaxMemoryUsage: otherwise, with nothing queued for pop() to ever shrink
            // mMemoryUsage, the wait condition below would never become satisfiable again.
            // Likewise, a cancelled consumer won't pop anything anymore, so there is no room to wait for.
            return mCancelled || mQueue.empty() || mMemoryUsage + item.size() < mMaxMemoryUsage;
        }
    );
    if ( mCancelled ) {
        return false;
    }
    mMemoryUsage += item.size();
    mQueue.push_back( std::move( item ) );
    mEmptyCondition.notify_one();
    return true;
}

void BufferQueue::notifyFinished() {
    const std::lock_guard< std::mutex > lock( mMutex );
    mFinished = true;
    mEmptyCondition.notify_one();
}

auto BufferQueue::isCancelled() const noexcept -> bool {
    return mCancelled;
}

auto BufferQueue::empty() const -> bool {
    const std::lock_guard< std::mutex > lock( mMutex );
    return mQueue.empty();
}

} // namespace bit7z
