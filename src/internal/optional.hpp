/*
 * bit7z - A C++ static library to interface with the 7-zip shared libraries.
 * Copyright (c) Riccardo Ostani - All Rights Reserved.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef OPTIONAL_HPP
#define OPTIONAL_HPP

#include <new>
#include <utility>
#include <type_traits>

#include "biterror.hpp"
#include "bitexception.hpp"
#include "bittypes.hpp"
#include "internal/cpp17.hpp"

namespace bit7z {
template< typename T >
using is_nothrow_optional_move_assignable = cpp17::bool_constant<
    std::is_nothrow_move_assignable<T>::value &&
    std::is_nothrow_move_constructible<T>::value
>;

struct nullopt_t {
    constexpr explicit nullopt_t( int /*unused*/ ) noexcept {}
};

static constexpr nullopt_t nullopt{ 0 };

constexpr struct empty_init_t {} empty_init{}; // NOSONAR

constexpr struct in_place_t {} in_place{}; // NOSONAR

template< typename T, bool = std::is_trivially_destructible< T >::value >
union OptionalStorage { // NOLINT(*-special-member-functions) //-V2514
    byte_t mEmptyByte;
    T mValue;

    explicit constexpr OptionalStorage( empty_init_t /* unused */ ) noexcept : mEmptyByte{} {}

    template< typename... Args >
    explicit constexpr OptionalStorage( Args&&... args ) : mValue( std::forward< Args >( args )... ) {} // NOSONAR

    // Using the default destructor to make OptionalStorage trivially-destructible (as the type T).
    ~OptionalStorage() noexcept = default;
};

template< typename T >
union OptionalStorage< T, false > { // NOLINT(*-special-member-functions) //-V2514
    byte_t mEmptyByte;
    T mValue;

    explicit constexpr OptionalStorage( empty_init_t /* unused */ ) noexcept : mEmptyByte{} {}

    template< typename... Args >
    explicit constexpr OptionalStorage( Args&&... args ) : mValue( std::forward< Args >( args )... ) {} // NOSONAR

    // Non-trivially-destructible types need the destructor body; OptionalStorage will not be trivially-destructible.
    // Note: we do nothing in the destructor, as the destruction of an eventual value in the storage is performed
    // by OptionalBase's destructor (which performs it based on whether the Optional is engaged or not).
    ~OptionalStorage() noexcept {} // NOSONAR
};

// Base class holding the engaged flag and storage, providing conditional destruction.
// Both members live here so the destructor can access them directly without any cast,
// allowing the compiler to track the "engaged ↔ mValue initialized" invariant.
template< typename T, bool = std::is_trivially_destructible< T >::value >
struct OptionalBase { // NOLINT(*-special-member-functions) NOSONAR
    protected:
        bool mEngaged; // NOLINT(*-non-private-member-variables-in-classes)
        OptionalStorage< T > mStorage; // NOLINT(*-non-private-member-variables-in-classes)

    public:
        constexpr OptionalBase() noexcept : mEngaged{ false }, mStorage{ empty_init } {}

        template< typename... Args >
        constexpr explicit OptionalBase( in_place_t /*tag*/, Args&&... args )
            : mEngaged{ true }, mStorage{ std::forward< Args >( args )... } {}

        // Trivially destructible T: use default destructor.
        ~OptionalBase() = default;
};

template< typename T >
struct OptionalBase< T, false > { // NOLINT(*-special-member-functions) NOSONAR
    protected:
        bool mEngaged; // NOLINT(*-non-private-member-variables-in-classes)
        OptionalStorage< T > mStorage; // NOLINT(*-non-private-member-variables-in-classes)

    public:
        constexpr OptionalBase() noexcept : mEngaged{ false }, mStorage{ empty_init } {}

        template< typename... Args >
        constexpr explicit OptionalBase( in_place_t /*tag*/, Args&&... args )
            : mEngaged{ true }, mStorage{ std::forward< Args >( args )... } {}

        // Non-trivially destructible T: destroy the stored value if engaged.
        // Direct member access (no cast) lets the compiler track the invariant.
        ~OptionalBase() noexcept {
            if ( mEngaged ) {
                mStorage.mValue.~T(); // NOSONAR
            }
        }
};

// (Incomplete/stripped-down) implementation of std::optional for older compilers.
// It will be replaced with std::optional once the library will be fully written in C++17.
template< typename T >
class Optional final : OptionalBase< T > {
        using Base = OptionalBase< T >;
        using Base::mEngaged;
        using Base::mStorage;

    public:
        using value_type = T;

        constexpr Optional() noexcept : Base{} {}

        //NOLINTNEXTLINE(*-explicit-conversions)
        /* implicit */ constexpr Optional( nullopt_t /* unused */ ) noexcept : Base{} {} // NOSONAR

        /* implicit */ Optional( const Optional& other ) : Base{} {
            if ( other.mEngaged ) {
                new( data() ) T( *other );
                mEngaged = true;
            }
        }

        /* implicit */ Optional( Optional&& other ) // NOSONAR
            noexcept( std::is_nothrow_move_constructible< T >::value )
            : Base{} {
            if ( other.mEngaged ) {
                new( data() ) T( std::move( *other ) );
                mEngaged = true;
            }
        }

        //NOLINTNEXTLINE(*-explicit-conversions)
        /* implicit */ constexpr Optional( const T& value ) : Base{ in_place, value } {} // NOSONAR

        //NOLINTNEXTLINE(*-explicit-conversions)
        /* implicit */ constexpr Optional( T&& value ) : Base{ in_place, std::move( value ) } {} // NOSONAR

        template< class... Args >
        constexpr explicit Optional( in_place_t tag, Args&&... args )
            : Base{ tag, std::forward< Args >( args )... } {}

        ~Optional() = default;

        auto operator=( nullopt_t /*unused*/ ) noexcept -> Optional& {
            reset();
            return *this;
        }

        auto operator=( const Optional& other ) -> Optional& {
            if ( this != &other ) {
                if ( !other.mEngaged ) {
                    reset();
                } else if ( mEngaged ) {
                    stored_value() = *other;
                } else {
                    new( data() ) T( *other );
                    mEngaged = true;
                }
            }
            return *this;
        }

        auto operator=(
            Optional&& other
        ) noexcept( is_nothrow_optional_move_assignable< T >::value ) -> Optional& { // NOSONAR
            if ( this != &other ) {
                if ( !other.mEngaged ) {
                    reset();
                } else if ( mEngaged ) {
                    stored_value() = std::move( *other );
                } else {
                    new( data() ) T( std::move( *other ) );
                    mEngaged = true;
                }
            }
            return *this;
        }

        auto operator=( const T& value ) -> Optional& {
            if ( !mEngaged ) {
                new( data() ) T( value );
                mEngaged = true;
            } else {
                stored_value() = value;
            }
            return *this;
        }

        auto operator=( T&& value ) -> Optional& {
            if ( !mEngaged ) {
                new( data() ) T( std::move( value ) );
                mEngaged = true;
            } else {
                stored_value() = std::move( value );
            }
            return *this;
        }

        BIT7Z_CPP14_CONSTEXPR auto operator*() & noexcept -> T& {
            return stored_value();
        }

        constexpr auto operator*() const & noexcept -> const T& {
            return stored_value();
        }

        BIT7Z_CPP14_CONSTEXPR auto operator->() & noexcept -> T* {
            return data();
        }

        constexpr auto operator->() const & noexcept -> const T* {
            return data();
        }

        explicit constexpr operator bool() const noexcept {
            return mEngaged;
        }

        BIT7Z_NODISCARD
        constexpr auto has_value() const noexcept -> bool {
            return mEngaged;
        }

        BIT7Z_NODISCARD
        BIT7Z_CPP14_CONSTEXPR auto value() & -> T& {
            if ( !mEngaged ) {
                throw BitException{ "Bad Optional access", BitError::Fail };
            }
            return stored_value();
        }

        // Note: there are tricks to make this function constexpr also with C++11,
        // but they would make the code less clear, and we are targeting C++14 anyway.
        BIT7Z_NODISCARD
        BIT7Z_CPP14_CONSTEXPR auto value() const & -> const T& {
            if ( !mEngaged ) {
                throw BitException{ "Bad Optional access", BitError::Fail };
            }
            return stored_value();
        }

        void reset() noexcept {
            if ( mEngaged ) {
                // MSVC doesn't like using stored_value() here...
                mStorage.mValue.~T(); // NOSONAR
                mEngaged = false;
            }
        }

        template< typename... Args >
        auto emplace( Args&&... args ) -> T& {
            reset();
            new( data() ) T( std::forward< Args >( args )... );
            mEngaged = true;
            return stored_value();
        }

    private:
        BIT7Z_NODISCARD
        BIT7Z_CPP14_CONSTEXPR auto data() & noexcept -> T* {
            return &mStorage.mValue;
        }

        BIT7Z_NODISCARD
        constexpr auto data() const & noexcept -> const T* {
            return &mStorage.mValue;
        }

        BIT7Z_NODISCARD
        BIT7Z_CPP14_CONSTEXPR auto stored_value() & noexcept -> T& {
            return mStorage.mValue;
        }

        BIT7Z_NODISCARD
        constexpr auto stored_value() const & noexcept -> const T& {
            return mStorage.mValue;
        }
};

} // namespace bit7z

#endif //OPTIONAL_HPP
