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

## C++ Code Style

Follow the Mixxx coding guidelines below; for anything they don't cover, follow the C++ Core
Guidelines. Match surrounding code. No cosmetic-only changes.

### Formatting

- `.clang-format` via pre-commit; 100 columns.
- Blank lines:
  - Around `if`/`for`, unless the variable declared just before is its iterator or condition.
  - Before `return`, unless the function has under four statements.
  - Between logical groups of statements.
- Always brace `if`/`else`/`for`/`while`/`switch` bodies.
- No assignment or `++` in conditions. No `goto`.

### Naming

- `CamelCase`: classes, enums, enumerators. `camelBack`: functions.
- Prefixes: `m_` member, `s_` static member, `p` pointer (`m_pConfig`), `k` `constexpr`
  (`kCamelCase`).
- `snake_case`: new CO and config keys.
- Descriptive, not `i`, `index`, `foo`.

### Functions

- Short, one task, at most two screenfuls; shorter the more complex or indented.
- Split complex ones into descriptively named helpers.
- Over 5-10 local variables: split.
- No fitting imperative name (e.g. `findSharpestPeriod`): split.

### Comments

- `//` only; full present-tense sentences that add to the code.
- `///` for classes and public methods in headers.
- `// TODO(name) ...` or `// TODO(XXX) ...`.
- No unexplained commented-out code, no license headers.

### Files and Classes

- Namespace `mixxx`, not nested; file-local helpers in an anonymous namespace.
- `#pragma once`. Prefer forward declarations; `QT_FORWARD_DECLARE_CLASS` for Qt types.
- Includes: own header, system, Qt, libraries, Mixxx (from `src/`, never relative);
  alphabetical, blank line between groups.
- Class order: public, signals, protected, private; each: types, methods and slots, variables.

### Ownership and Parameters

- No naked `new`/`delete`: `std::make_unique`, `std::make_shared`, or `make_parented` for
  parented QObjects (never `unique_ptr`).
- No ownership transfer: pass `const T&` or `T*`, don't store. Else smart pointer by value.
- Out-parameters: pointers, not non-const references; `gsl::not_null<T*>` if null is invalid,
  null-checked first. Don't modify through a local `T&` alias.
- No `const` on by-value parameters in declarations.
- Unused parameters: unnamed in the definition or `[[maybe_unused]]`, not `Q_UNUSED`.

### Language Features

- `DEBUG_ASSERT` for invariants; `VERIFY_OR_DEBUG_ASSERT(cond) { recover }` if release builds
  must handle the failure.
- `QStringLiteral`; non-ASCII as `\uXXXX`; concatenate with `+`.
- Use `nullptr`, `override` (no `virtual`, also on destructors), `enum class`, `constexpr`
  over `#define`, `static_assert`, range-based `for` (`const auto&`/`auto&&`) over `foreach`.
- `auto` only in function bodies to avoid repetition.
- Sparingly: lambdas, default member initializers, move constructors, rvalue references,
  `noexcept` (special members only), `[[nodiscard]]` (only if ignoring the result is a bug).

### C++ Core Guidelines

The most relevant ones, where not covered above:

- Interfaces: strongly typed; no non-const globals or singletons.
- Parameters: cheap types by value, others by `const&`. Prefer return values (struct for
  several) over out-parameters. Never return a pointer or reference to a local.
- Classes: `class` if there is an invariant, else `struct`. Rule of zero; else define or
  `=delete` all five special members. `explicit` single-argument constructors.
- Constructors establish the invariant; initialize members in declaration order. No virtual
  calls in constructors or destructors.
- Base class destructors: public virtual or protected non-virtual. Polymorphic classes are
  non-copyable.
- Minimize exposure: private data, no protected data, no trivial getter/setter pairs.
- `const` by default: variables, member functions, pointer and reference targets.
- Variables: smallest scope, declared at first use, always initialized.
- No magic numbers; no macros for constants or functions.
- Casts: avoid; never C-style or `const_cast`. No narrowing conversions, no mixed
  signed/unsigned arithmetic.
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
