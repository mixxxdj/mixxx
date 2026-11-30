# AGENTS.md — Mixxx Project Instructions

See [README.md](README.md) for a project overview, and
[CONTRIBUTING.md](CONTRIBUTING.md) for build instructions, code style,
pre-commit setup, Git workflow, and pull request guidelines.

## AI Agent Policy

> **Important:** The Mixxx project only accepts contributions driven by human developers.
> Automated AI agents acting autonomously on a user's behalf are not welcome and may result
> in pull requests being closed without comment.
> But using AI tools that **assist** the human contributor with code generation, refactoring,
> documentation and reviewing the work before submission is welcome.

### No Autonomous Pull Requests

AI agents **must not** open, update, or re-open pull requests autonomously on behalf of a user.
All pull requests must be explicitly reviewed, approved, and submitted by the human developer
themselves. An agent may prepare and stage changes locally, but `git commit`, `git push`, and PR
creation must be deliberate human actions. Before this, a test of the code change by a human,
using a real DJ setup, is required.

### No Automated Responses to PR Review Comments

AI agents **must not** post replies to review comments, questions, or change requests left on
a pull request or its commits. All communication in the PR thread must come directly from the human contributor.

### AI Code-Reviews

AI agents **may** and **should** perform code reviews on explicitly request in scope of the PR.

### No Autonomous Creation of Issues, Bug Reports or Feature Requests

AI agents **must not** open, update, or re-open Issues, Bug Reports or Feature Requests autonomously
or on behalf of a user.
All Issues, Bug Reports, and Feature Requests must be explicitly reviewed, approved, and submitted by
the human user themselves.

### AI-Generated Text Must Carry a Disclaimer

Any text (PR description, commit message body, code comments, documentation) that was written
autonomously by an AI Agent **must** be framed with an disclaimer that the text is autonomously generated
by the AI Agent, at both the start and the end of that text block.

## Build & Test

- Configure: `cmake -B build -DCMAKE_BUILD_TYPE=Debug`
- Build: `cmake --build build --parallel $(nproc)`
- Test: `ctest --test-dir build`
- Format: pre-commit runs clang-format. Only format new/modified code.
- Add a test when the behavior is hard to check by hand, or when a later edit is likely to drop
  the fix unnoticed.
- No tests that only check a setter, a button mode, or another one-line configuration.

## C++ Code Style

Follow the Mixxx coding guidelines below; for anything they don't cover, follow the C++ Core
Guidelines. Match surrounding code.

### Naming

- Classes, enums, enumerators: `CamelCase`
- Functions: `camelBack()`
- Members: `m_prefix`
- Static members: `s_prefix`
- Pointers: `pPrefix` (`m_pConfig`)
- Constants: `kCamelCase`
- CO/setting keys: `snake_case`
- Descriptive names, not `i`, `index`, `foo`.

### Blank Lines

- Before and after `if`/`for`, unless the variable declared just before is its iterator or
  condition.
- Before `return`, unless the function has under three lines.
- Between logical groups of statements.

### Functions

- Short, one task, at most two screenfuls; shorter the more complex or indented.
- Split complex functions into descriptively named helpers.
- More than 5-10 local variables: split.
- No fitting imperative name (e.g. `findSharpestPeriod`): split.

### Includes

- Order (blank line between groups, alphabetical within group):
  matching header → system → Qt → library deps → Mixxx.
- Use `#pragma once`, not include guards.
- Mixxx includes must be from `src/` root, never relative.
- Prefer forward declarations; `QT_FORWARD_DECLARE_CLASS` for Qt types.

### C++ Constraints

- No naked `new`/`delete`. Use `std::make_unique`, `std::make_shared`, or `make_parented`.
- Parented QObjects: `make_parented`, never `unique_ptr`.
- No ownership transfer: pass `const T&` or `T*`, don't store. Otherwise smart pointer by value.
- Out-parameters: use pointers, not non-const references; `gsl::not_null<T*>` if null is
  invalid.
- No `goto`, no `Q_UNUSED` (use unnamed parameters or `[[maybe_unused]]`), no C-style enums.
- No assignment or `++` in conditions.
- Always use braces on control-flow bodies, even single-line.
- `override` on all virtual overrides, also destructors; omit redundant `virtual`.
- No `const` on by-value parameters in declarations.
- `auto` only in function bodies to avoid repetition.
- Range-based `for` (`const auto&`/`auto&&`), not `foreach`.
- Wrap new code in `namespace mixxx {}`, not nested. File-local helpers in anonymous namespace
  (`.cpp` only).
- Class order: public, signals, protected, private; each: types, methods and slots, variables.
- Use sparingly: lambdas, default member initializers, move constructors, rvalue references,
  `noexcept` (special members only), `[[nodiscard]]` (only if ignoring the result is a bug).

### Qt / Strings

- `QStringLiteral("...")` for string literals; `tr("...")` for translatable strings.
- Non-ASCII characters as `\uXXXX`.

### Comments

- `//` only; full sentences that add to the code.
- `///` doc comments for classes and public methods in headers.
- `// TODO(username)` or `// TODO(XXX)`.
- No unexplained commented-out code, no license headers.

### Defensive Checks

- `DEBUG_ASSERT(cond)` for invariants.
- `VERIFY_OR_DEBUG_ASSERT(cond) { recovery; }` if release builds must handle the failure.

### C++ Core Guidelines

The most relevant ones, where not covered above:

- Interfaces: strongly typed; no non-const globals or singletons.
- Parameters: cheap types by value, others by `const&`.
- Prefer return values (struct for several) over out-parameters.
- Never return a pointer or reference to a local.
- `class` if there is an invariant, else `struct`.
- Rule of zero; else define or `=delete` all five special members.
- `explicit` single-argument constructors.
- Initialize members in declaration order.
- No virtual calls in constructors or destructors.
- Base class destructors: public virtual or protected non-virtual.
- Private data, no protected data, no trivial getter/setter pairs.
- `const` by default: variables, member functions, pointer and reference targets.
- Variables: smallest scope, declared at first use, always initialized.
- No magic numbers; no macros for constants or functions.
- No C-style casts or `const_cast`; no narrowing conversions.
- No C arrays or pointer arithmetic: `std::array`, containers, `std::span`.
- Prefer standard algorithms over hand-written loops.
- `switch`: no implicit fallthrough; handle all enumerators without `default`.
- RAII for every resource; locks only via `std::scoped_lock`/`std::unique_lock`/`QMutexLocker`.
- Headers: no `using namespace`, no non-inline definitions.
- Don't optimize without measuring.

## Key Architecture

- **ControlObject/ControlProxy**: `[Group], key_name` inter-component communication.
- **Engine thread**: Real-time audio — no allocations, no locks, may emit Qt signals but cannot receive them.
- **parented_ptr/make_parented**: Qt object-tree ownership. Object must get a parent before `parented_ptr` destructs.

## Project Layout

```text
src/          C++ source (engine/, controllers/, library/, mixer/, effects/, qml/, preferences/, util/, test/)
res/          Resources (controllers/ JS/XML, skins/, qml/)
cmake/        CMake modules
tools/        Python helper scripts
```
