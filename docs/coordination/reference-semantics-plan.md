# Reference semantics in the typeclass libraries

<!-- SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception -->

Plan, 2026-11-20. Branch `reference-semantics`, from `d22b799`. Long-running:
it is expected to take pulls from beman.expected while that library is still
changing.

The aim is that every library here is correct for a context that holds a
reference, `optional<T&>` and `expected<T&, E>`, and says in its paper what it
does with one. The instances exist for both the `std` types and the beman
types. Inside the libraries the beman types are the ones used, so that the
reference model is exercised by the code itself and not only by tests written
for it (Steve, 2026-11-20).

## The model

A `T&` template argument asks for reference semantics. It does not ask the
wrapper to contain a `T&`: the wrapper stores a `T*` and presents it as a
reference. The principles the rest of this plan leans on:

- **Storage** is a pointer. Nothing constructs a `T` through the wrapper.
- **Binding** is as a reference binds, and never to a temporary. The
  dangling overloads are deleted, not constrained away.
- **Assignment** rebinds, in every state.
- **Const and value category are shallow.** `*o` is `T&` for a `const`
  wrapper and for an rvalue one. Deep `const` is `optional<const T&>`.
- **Conversion to an owning wrapper copies** the referent, even from an
  rvalue.
- **Value-returning observers return values**, and `transform` wraps what the
  callable returns, a reference included.
- **Comparison** is of referents.
- **`value_type` is `T`.** It is what generic code names to hold on to a
  value, and what it materializes must own its storage. The reference is
  `decltype(*x)`.

The statement of the model is `docs/reference-semantics.md` in beman.expected.
It is not upstream yet; it will arrive under `vendor/expected/docs/` with a
later pull. `optional<T&>` in beman.optional is the reviewed design and the
default where the two libraries differ. The properties the instances depend
on are asserted in
[`reference_model.test.cpp`](../../tests/beman/transpose/reference_model.test.cpp).

## What was found

Measured on this branch, GCC 16 at C++26 unless a row says otherwise.

**The question is already live for the std types.** libstdc++ 16 and
libc++ 23 ship `std::optional<T&>` at C++26. The instances are keyed on
`std::optional<V>` by pattern and match it with `V = int&`, unconstrained. So
P3200's proposed instance for `optional` already has behavior on
`optional<T&>`, and nobody chose it. All of it is pinned in
[`reference_current_state.test.cpp`](../../tests/beman/transpose/reference_current_state.test.cpp):

| What | Today | Question |
| ---- | ----- | -------- |
| `invoke(f, lvalue optional<int&>)` | `f` gets `const int&` | [reference-operand-constness](../transpose/decisions.md#reference-operand-constness) |
| `invoke(f, rvalue optional<int&>)` | `f` gets `int&` | same |
| `fmap`, `bind` on `optional<int&>` | `f` gets `int&` | same |
| `f` returns `int&` | result is `optional<int>`; member `transform` gives `optional<int&>` | [reference-result-wrapping](../transpose/decisions.md#reference-result-wrapping) |
| `applicative<optional<int&>>.pure(lvalue)` | `optional<int>`, while `zero()` is `optional<int&>` | [reference-context-pure](../transpose/decisions.md#reference-context-pure) |
| element of `optional<int&>` | `int`, from `value_type`; `carrier_value` reads the template argument instead | [reference-element-reading](../transpose/decisions.md#reference-element-reading) |
| `alt(optional<int&>, optional<int&>)` | no viable overload | [reference-disjunction-join](../transpose/decisions.md#reference-disjunction-join) |
| `alt(optional<int&>, int&)` | no viable overload; a hard error before [soft-failure](#soft-failure) | same |
| `eliminate` with arms returning `int&` | `int`; `std::visit` gives `int&` | [reference-result-wrapping](../transpose/decisions.md#reference-result-wrapping) |
| `transpose(vector<optional<int&>>)`, `traverse` into `optional<int&>` | not callable | [reference-traversal-result](../transpose/decisions.md#reference-traversal-result) |

**The beman types have no instances.** Not `applicative`, `functor`, `monad`
or `alternative`, and `beman::expected::expected` is not a graded context.
Every trait the instances are built from names the std template:
[context-family-keying](../transpose/decisions.md#context-family-keying).

**Where the headers depend on the std types.** From an audit of
`include/beman/**`, by kind:

| Kind | Where |
| ---- | ----- |
| Instances and the traits under them | `transpose/optional.hpp`, `transpose/expected.hpp`, `transpose/error_set.hpp` (`is_expected_v`, `grade_of`, every `rebind_grade`), `transpose/alternative.hpp` (`is_failure_carrier`) |
| Public signatures, transpose | `first_monoid`, `find_first`, `error_set_of::witness()`, `recover`, `collapse`, `fallible`, `zip_list::repeated`, the `monad<expected>` `bind` parameter |
| Public signatures, fingertree | `view_l`, `view_r`, `search`, `split`, `at`, `min`, `max`, `pop_min`, `pop_max`, `optional_min_monoid`, `optional_max_monoid` |
| Public signatures, tree_algorithms | `child_slot<A>::type`, which is the type of every layer's child members; `view_l`, `view_r` on the fringe tree |
| Internal only | accumulators in `expected.hpp`, `error_set.hpp`, `tree_typeclasses.hpp` and the adapters; the witness slots of `error_set_of`; `zip_list`'s length helpers |
| Conformance probes | `traversable_impl` and `traversable_object` probe with `applicative<std::optional<...>>`; `find_first_probe_witness` |

The tests carry about 1,200 uses of the std types, 1,091 of them in
`tests/beman/transpose`.

**Assumptions in the instances that a reference breaks or bends.** All of them
are in `optional.hpp` and `expected.hpp`: `remove_cvref_t` on a callable's
result before it is wrapped; `contained_ref_t` adding `const`;
`const std::optional<A>&` parameters with the element spelled `const A&`;
`value_type` and `error_type` read as the held types; `std::move(*x)` on an
error or an accumulator, which is access-then-move and is the form the model
forbids for a wrapper that may hold a reference; default construction of a
result, which `expected<T&, E>` does not have.

**Toolchains.** The vendored headers and both new tests compile on GCC 13 to
17 and Clang 19 to 23, at C++23 and C++26, on libstdc++ and libc++. GCC 12
cannot compile beman.expected. Clang 19 at C++23 reports 28 warnings from
beman.expected for `= delete` with a message. MSVC and AppleClang are not
available here: [vendored-toolchain-floor](#vendored-toolchain-floor).

## Stages

In reading order. The number is not the identity; refer to a stage by its
slug.

### Stage 1 — [vendoring](#vendoring) {#vendoring}

Done. beman.optional and beman.expected are git subtrees under `vendor/`,
built by their own `CMakeLists.txt`, linked into `beman.transpose`, and
installed as their own packages. See [vendoring.md](../vendoring.md).

### Stage 2 — [model-pin](#model-pin) {#model-pin}

Done. `reference_model.test.cpp` asserts the properties of the model the
instances will rely on, against the vendored headers. A pull that changes the
model fails there.

### Stage 3 — [current-state](#current-state) {#current-state}

Done. `reference_current_state.test.cpp` records what the instances do with a
reference today, one block per open question, under the rule in
[golden-vs-scheduled-assertions](../transpose/decisions.md#golden-vs-scheduled-assertions).
It is not golden. A stage that answers a question flips its block first.

### Stage 4 — [soft-failure](#soft-failure) {#soft-failure}

Done; it needed no ruling. `alt(optional<T&>, T&)` was a hard error from
inside `std::variant`, so a probe that asked whether the call could be made
was itself ill-formed. `detail::joins_into` in `alternative.hpp` now asks
first whether the join can be formed, and the call does not match. Both
disjunctions, over `optional` and over `expected`, go through that concept.
The assertion that can now be written is in the current-state file.

`eliminate` was checked for the same shape and does not have it: it decays
its arms before joining them, which is its own entry in the table above.

### Stage 5 — [beman-instances](#beman-instances) {#beman-instances}

Needs [context-family-keying](../transpose/decisions.md#context-family-keying).
Instances of everything `optional.hpp` and `expected.hpp` register, for the
beman families, over contexts that own their values. No behavior for
references is decided here: where a reference reaches an instance, it does
what the std instance does today, and the current-state file says what that
is.

The two families are the first two of an open set: a wrapper the library
has never heard of comes in the same way, by an adaptation its programmer
supplies, and never by a conversion (Steve, 2026-11-21; there will be none
between the beman and std wrappers either). So what this stage builds is the
extension point, and the beman and std instances are its first two uses.

The instance tests run over both families. They are 1,091 uses of the std
types today; the tests become templates over the family, or typed test cases,
before the second family is added, so that the second family is a list entry
and not a second copy of the suite.

Done when: every instance test passes for both families; the goldens are
unchanged for std; the wording regenerates to the same fragments, or the
difference is the one the keying ruling predicted; the beman block of the
current-state file is gone.

### Stage 6 — [reference-rulings](#reference-rulings) {#reference-rulings}

Needs the six questions in the table above, plus
[reference-error-grade](../transpose/decisions.md#reference-error-grade). Each
is answered separately and lands separately: flip its block in the
current-state file, change the instances, regenerate the wording, and say in
P3200 what the instance does. `expected<T&, E>` and `unexpected<E&>` are
covered through the beman family only, since the standard has neither.

The order that minimizes rework:
[reference-element-reading](../transpose/decisions.md#reference-element-reading)
first, since the conformance concepts start from it; then
[reference-operand-constness](../transpose/decisions.md#reference-operand-constness)
and [reference-result-wrapping](../transpose/decisions.md#reference-result-wrapping),
which between them fix every signature; then
[reference-context-pure](../transpose/decisions.md#reference-context-pure),
which depends on the wrapping answer; then the join, the traversal and the
grade, each of which is local.

Done when: the current-state file is deleted; the law suite runs over
`optional<T&>` and `expected<T&, E>` with referents whose identity is checked,
not only their value; no `std::move(*x)` remains on a wrapper that can hold a
reference.

### Stage 7 — [internal-family](#internal-family) {#internal-family}

Needs [library-made-context](../transpose/decisions.md#library-made-context)
for the public signatures; the internal uses need nothing. Every `optional`
and `expected` the libraries make for their own purposes is the beman one.

### Stage 8 — [consumers](#consumers) {#consumers}

Needs [lookup-result-reference](#lookup-result-reference) and
[child-slot-family](#child-slot-family). fingertree and tree_algorithms take
up the reference model where it pays: lookups that return a reference instead
of a copy, and child slots that hold a reference instead of a pointer.

### Stage 9 — [upstream](#upstream) {#upstream}

Runs alongside the others. Send the carried CMake change to both upstreams.
Report to beman.expected what this work finds in it; so far the `= delete`
message warnings on Clang 19 at C++23, and GCC 12. `expected<T&, E>::value_type`
as `T&` needs no report: it is a known error with a fix in progress upstream
([vendored-defects](#vendored-defects)). What it does to a reader of
`value_type` here is still worth sending, as evidence for why it is wrong.
Pull from both, and keep `reference_model.test.cpp` current with what the
instances actually rely on.

## Questions

The questions about what an instance does are in
[`docs/transpose/decisions.md`](../transpose/decisions.md), which governs
that library, and are linked from the table and the stages above. The
questions below cross libraries or concern the vendoring itself. Same shape,
same rule: a slug names the question, and answering it graduates the entry in
place.

### vendored-package-install

**Question:** Should installing this repository install beman.optional and
beman.expected?
**Status:** OPEN 2026-11-20
**Note:** It does now. Each vendored project calls its own
`beman_install_library`, so `cmake --install` writes
`lib/cmake/beman.optional`, `lib/cmake/beman.expected` and their headers
beside the libraries of this repository, and `beman.transpose`'s package
configuration calls `find_dependency` on both. That is correct in a prefix
that has nothing else. It collides with the real packages in a prefix that
has them, and the vcpkg port (`port/`) would install files that the
`beman-optional` port owns. The installed copy is also whatever commit is
vendored, under the upstream's own version number.
**Log:**
- 2026-11-20 — Raised by stage [vendoring](#vendoring). *Proposed
  resolution:* an option, `BEMAN_TYPECLASS_USE_VENDORED`, default on. Off
  means `find_package(beman.optional)` and `find_package(beman.expected)`
  and nothing installed for them; the port and any packager set it off.
  Deferred until beman.expected has a release that has the model this branch
  needs, because until then there is nothing for `find_package` to find. Not
  a ruling.

### vendored-toolchain-floor

**Question:** Which compilers must the libraries build on once their headers
include the vendored ones, and what happens on a compiler a vendored library
does not support?
**Status:** OPEN 2026-11-20
**Note:** `beman.transpose` documents GCC 14 and Clang 19 as its floor and
tests MSVC and AppleClang at C++23. Measured here: the vendored headers
compile on GCC 13 to 17 and Clang 19 to 23, which covers the documented
floor. Three things are outside it. GCC 12 cannot compile beman.expected:
`unexpected.hpp` has no definition of `reference_constructs_from_temporary_v`
where the library lacks the trait and the compiler lacks the builtin. Clang 19
at C++23 warns on every `= delete("...")` in beman.expected: the library
guards the construct on `__cpp_deleted_function`, which Clang 19 defines at
C++23 while still calling the construct a C++2c extension. The vendored
targets are added as `SYSTEM`, so the warnings are not reported against this
repository's code. And beman.expected's own CI has no MSVC row,
while this repository's has two.
**Log:**
- 2026-11-20 — Raised by stage [vendoring](#vendoring). Nothing in
  `include/beman/**` includes a vendored header yet, so CI is unaffected
  until stage [beman-instances](#beman-instances). *Proposed
  resolution:* the floor stays where it is; find out what MSVC does by
  pushing the branch and reading CI, before stage beman-instances depends on
  the answer; fix what it finds in beman.expected, upstream. Not a ruling.

### model-disagreement

**Question:** Where beman.optional and beman.expected disagree about the
model, which does an instance assume?
**Status:** OPEN 2026-11-20
**Note:** The model's own notes list where the two differ: tagged
construction of the value, binding to the contents of an owning wrapper,
whether a dangling conversion is deleted or constrained away, the assignment
overloads, and deleted overloads beyond the dangling case. The notes hold that `optional` is the default and that most of the
differences are not justified, and beman.expected has work in progress to
align with it. An instance written against today's `expected` would have to
be written twice.
**Log:**
- 2026-11-20 — Raised while writing the plan. *Proposed resolution:* the
  instances assume the `optional` policy for both, use only what the two
  already agree on, and where they need more the fix goes to beman.expected
  and arrives by a pull. `reference_model.test.cpp` asserts only agreed
  properties, plus the `value_type` disagreement, stated as one, so that the
  pull that removes it is noticed. Not a ruling.
- 2026-11-20 — Correction (Steve): `value_type` is not one of the
  disagreements. `expected<T&, E>::value_type` as `T&` is an error in
  beman.expected, being fixed there, and the first draft of this entry was
  wrong to list it as a difference between two models. It is removed from
  the Note and tracked under [vendored-defects](#vendored-defects).
  `reference_model.test.cpp` no longer asserts it. The correction is about
  that one member. It is the outcome the proposed resolution expects, an
  error fixed in beman.expected and taken by a pull, but the question
  stays open for the differences still in the Note.

### vendored-defects

Not a question: the known errors in the vendored trees that this work has
met, each with where its fix stands. A defect is not a design fork, so
nothing here is decided by an instance and nothing here is worked around in
the instances without saying so in this list. Remove an entry when the pull
that fixes it lands.

- **`expected<T&, E>::value_type` is `T&`; it is `T`** (Steve, 2026-11-20).
  Fixed upstream by "Make `expected<T&, E>::value_type` `T`, as
  `optional<T&>`'s is", on beman.expected's `ref-value-type` branch, not yet
  merged. The fix also restates the `or_else` Mandates, which compared
  `value_type` and so could no longer tell `expected<T, X>` from
  `expected<T&, X>`. Recorded, with what it does to a reader of
  `value_type`, in the vendored-defect block of
  [`reference_current_state.test.cpp`](../../tests/beman/transpose/reference_current_state.test.cpp);
  the pull that brings the fix fails that block. Bears on
  [reference-element-reading](../transpose/decisions.md#reference-element-reading).

### lookup-result-reference

**Question:** Should a lookup in a persistent structure return a reference to
the element it found?
**Status:** OPEN 2026-11-20
**Note:** fingertree's `at`, `search`, `min` and `max` return
`std::optional<T>`: a copy of an element out of a structure whose point is
that elements are shared and never copied. `optional<const T&>` is the type
the lookups were waiting for. The container already hands out references
where it has no failure to report: `front`, `back`, `head_ref` and `last_ref`
return `const T&` into the leaf, with a precondition in place of an empty
state. The nodes of a persistent tree are immutable
and live as long as any version that shares them, so a reference into an
lvalue tree is as stable as the tree. A reference into a temporary tree is
not, and the model has the rule for that: an owning wrapper propagates its
value category, so the lvalue overload returns `optional<const T&>` and the
rvalue overload returns `optional<T>` or is deleted. `view_l`, `view_r`,
`split`, `pop_min` and `pop_max` return new trees along with the element and
are a different case. These are the container's public signatures, so the
surface is Paper C's.
**Log:**
- 2026-11-20 — Raised by the audit. *Proposed resolution:* yes for `at`,
  `search`, `min` and `max`, with the rvalue overload returning by value;
  no change to the operations that return a tree. A change to Paper C's
  surface, so Steve's call. Not a ruling.

### child-slot-family

**Question:** What is a child slot that refers to an existing node: an
`optional` of a pointer, or an `optional` of a reference?
**Status:** OPEN 2026-11-20
**Note:** `child_slot<A>::type` is `std::optional<A>` for every complete `A`.
The projections that walk an existing tree use `A = const BinaryTree<T>*`, so
a child is an `optional<const BinaryTree<T>*>`: two empty states, `nullopt`
and an engaged null, of which only one is ever used. `optional<const
BinaryTree<T>&>` is the same pointer with one empty state.
`child_slot.hpp` is in tree_algorithms' explicit tier, which may not include
beman.transpose; taking beman.optional there means linking it directly.
**Log:**
- 2026-11-20 — Raised by the audit. *Proposed resolution:* leave
  `child_slot` over `A` as it is, change the projections to a reference `A`,
  and let `make_slot` bind instead of construct for it, which the model
  requires anyway since nothing is constructed through a reference wrapper.
  Whether the explicit tier may depend on beman.optional is a Paper D
  independence question and is Steve's call. Not a ruling.
