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

Short form of the [Coding Guidelines](https://github.com/mixxxdj/mixxx/wiki/Coding-Guidelines);
otherwise follow the [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines).
Match surrounding code. No cosmetic-only changes.

### Formatting

- `.clang-format` via pre-commit: 4 spaces, 8 for continuation lines, ~80 columns.
- Blank lines:
  - Around `if` and `for`, unless the variable declared directly before is the loop iterator
    or checked in the `if`.
  - Before `return`, unless the function has fewer than three lines.
  - Between logical groups of statements.
- Always brace `if`, `else`, `for`, `while`, `switch` bodies.
- No assignment or `++` in conditions. No `goto`.

### Naming

- `CamelCase`: classes, enums, enumerators. `camelBack`: functions.
- Prefixes: `m_` members, `s_` static members, `p` pointers (`m_pConfig`), `k` `constexpr`
  constants (`kCamelCase`).
- `snake_case`: new CO and config keys.
- Descriptive names, not `i`, `index`, `foo`.

### Functions

Based on the [Linux kernel coding style](https://www.kernel.org/doc/html/latest/process/coding-style.html#functions):

- Short, one task, at most two screenfuls.
- The more complex or indented, the shorter. Only simple ones (e.g. one long `switch`) may be
  longer.
- Split complex functions into descriptively named helpers.
- At most 5-10 local variables, else split.
- No fitting imperative name (e.g. `findSharpestPeriod`)? Split.

### Comments

- `//` only; complete present-tense sentences that add to the code.
- `///` for classes and public methods in headers.
- `// TODO(name) ...` or `// TODO(XXX) ...`.
- No unexplained commented-out code. No copyright or license headers.

### Files and Classes

- Namespace `mixxx`, not nested; file-local helpers in an anonymous namespace.
- `#pragma once`. Prefer forward declarations; `QT_FORWARD_DECLARE_CLASS` for Qt types.
- Includes: own header, system, Qt, libraries, Mixxx (from `src/`, never relative);
  alphabetical, blank line between groups.
- Class order: public, signals, protected, private; each: types and constants, methods and
  slots, variables. Access specifiers indented 2 spaces.

### Ownership and Parameters

- No naked `new`/`delete`: `std::make_unique`, `std::make_shared`, or `make_parented` for
  parented QObjects (never `unique_ptr` for those).
- Without ownership transfer pass `const T&` or `T*` and don't store them; otherwise pass
  smart pointers by value.
- Out-parameters: pointers, not non-const references; `gsl::not_null<T*>` if null is invalid,
  null-checked before construction. Don't modify through a local `T&` alias.
- No `const` on by-value parameters in declarations.
- Unused parameters: unnamed in the definition or `[[maybe_unused]]`, not `Q_UNUSED`.

### Language Features

- `util/assert.h`: `DEBUG_ASSERT` for invariants; `VERIFY_OR_DEBUG_ASSERT(cond) { recover }`
  if release builds must handle the failure.
- `QStringLiteral`; non-ASCII as `\uXXXX`; concatenate with `+`.
- Use `nullptr`, `override` (no `virtual`, also on destructors), `enum class`, `constexpr`
  over `#define`, `static_assert`, range-based `for` (`const auto&` or `auto&&`) over `foreach`.
- `auto` only in function bodies to avoid repetition, never in signatures.
- Sparingly: lambdas, default member initializers, move constructors, rvalue references,
  `noexcept` (special members only), `[[nodiscard]]` (only if ignoring the result is a bug).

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
