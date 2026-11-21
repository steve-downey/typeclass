// tests/beman/transpose/reference_model.test.cpp                      -*-C++-*-
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

// The reference-semantics model the instances are written against, pinned.
//
// beman.optional and beman.expected are vendored (docs/vendoring.md) and
// beman.expected is still moving. Each assertion here is a property of
// `optional<T&>` or `expected<T&, E>` that an instance in this library relies
// on, stated against the vendored headers as a consumer of beman::transpose
// reaches them. A pull from upstream that changes the model fails here, in
// terms of the model, before it fails somewhere inside an instance.
//
// The properties are the ones docs/coordination/reference-semantics-plan.md
// names: a reference alternative is a pointer; construction binds and never
// to a temporary; assignment rebinds; const and value category are shallow;
// converting to an owning wrapper copies.

#include <beman/expected/expected.hpp>
#include <beman/optional/optional.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <type_traits>
#include <utility>

namespace {

namespace bo = beman::optional;
namespace be = beman::expected;

// -- Storage: a pointer ------------------------------------------------------

static_assert(sizeof(bo::optional<int &>) == sizeof(int *));
static_assert(std::is_trivially_copyable_v<bo::optional<int &>>);
static_assert(std::is_trivially_copyable_v<be::expected<int &, int>>);

// An empty state exists for optional and not for expected.
static_assert(std::is_default_constructible_v<bo::optional<int &>>);
static_assert(!std::is_default_constructible_v<be::expected<int &, int>>);

// -- Binding: as a reference binds, and never to a temporary -----------------

static_assert(std::is_constructible_v<bo::optional<int &>, int &>);
static_assert(std::is_constructible_v<bo::optional<const int &>, int &>);
static_assert(!std::is_constructible_v<bo::optional<int &>, int>);
static_assert(!std::is_constructible_v<bo::optional<const int &>, int>);

static_assert(std::is_constructible_v<be::expected<int &, int>, int &>);
static_assert(!std::is_constructible_v<be::expected<int &, int>, int>);
static_assert(!std::is_constructible_v<be::expected<const int &, int>, int>);

// -- Const and value category: shallow for a reference, deep for a value ----

static_assert(std::is_same_v<
              decltype(*std::declval<const bo::optional<int &> &>()), int &>);
static_assert(
    std::is_same_v<decltype(*std::declval<bo::optional<int &> &&>()), int &>);
static_assert(
    std::is_same_v<decltype(*std::declval<const be::expected<int &, int> &>()),
                   int &>);
static_assert(std::is_same_v<
              decltype(*std::declval<be::expected<int &, int> &&>()), int &>);
static_assert(
    std::is_same_v<
        decltype(std::declval<be::expected<int, int &> &&>().error()), int &>);

static_assert(
    std::is_same_v<decltype(*std::declval<const bo::optional<int> &>()),
                   const int &>);
static_assert(
    std::is_same_v<decltype(*std::declval<bo::optional<int> &&>()), int &&>);

// -- Member types ------------------------------------------------------------
//
// `value_type` is what generic code names when it holds on to a value: a
// local, a member, a container element. For a wrapper over T& it is T, so
// that what such code materializes owns its storage. The reference is
// `decltype(*x)`.
//
// The vendored beman.expected still gives expected<T&, E>::value_type as T&.
// That is an error in beman.expected, not a second model, and is fixed
// upstream in a change not yet merged. Until the pull that brings it, what
// the error does here is recorded in reference_current_state.test.cpp, and
// the assertion for `expected` that belongs beside this one is there.

static_assert(std::is_same_v<bo::optional<int &>::value_type, int>);
static_assert(std::is_same_v<be::expected<int, int &>::error_type, int &>);

// -- Value-returning observers return values ---------------------------------

static_assert(std::is_same_v<
              decltype(std::declval<bo::optional<const int &> &>().value_or(1)),
              int>);

// -- transform keeps a reference result --------------------------------------

constexpr auto identity_reference = [](int &value) -> int & { return value; };

static_assert(std::is_same_v<decltype(std::declval<bo::optional<int &> &>()
                                          .transform(identity_reference)),
                             bo::optional<int &>>);
static_assert(std::is_same_v<decltype(std::declval<bo::optional<int> &>()
                                          .transform(identity_reference)),
                             bo::optional<int &>>);
static_assert(std::is_same_v<decltype(std::declval<be::expected<int &, int> &>()
                                          .transform(identity_reference)),
                             be::expected<int &, int>>);

// -- Assignment rebinds, in every state --------------------------------------

constexpr auto assignment_rebinds() -> bool {
    int first = 1;
    int second = 2;

    bo::optional<int &> maybe{first};
    maybe = second;

    be::expected<int &, int> result{first};
    result = second;

    return first == 1 && &*maybe == &second && &*result == &second;
}
static_assert(assignment_rebinds());

} // namespace

TEST_CASE("converting a reference wrapper to an owning one copies the referent",
          "[reference_model]") {
    std::string referent = "bar";

    be::expected<std::string &, int> bound{referent};
    be::expected<std::string, int> owned{std::move(bound)};

    bo::optional<std::string &> maybe_bound{referent};
    bo::optional<std::string> maybe_owned{std::move(maybe_bound)};

    CHECK(referent == "bar");
    CHECK(*owned == "bar");
    CHECK(*maybe_owned == "bar");
}

TEST_CASE("assignment rebinds and leaves the old referent alone",
          "[reference_model]") {
    std::string first = "first";
    std::string second = "second";

    bo::optional<std::string &> maybe{first};
    maybe = second;
    CHECK(first == "first");
    CHECK(&*maybe == &second);

    be::expected<std::string &, int> result{first};
    result = second;
    CHECK(first == "first");
    CHECK(&*result == &second);
}
