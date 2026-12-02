# Contributing to Muxxx

Thank you for your interest in contributing to Muxxx. Muxxx is a community fork of Mixxx,
the free and open-source DJ application. It is written in C++ and Qt, with JavaScript for
controller mappings and QML for parts of the user interface.

This document describes the technical workflow: how to build, how to format and test your
changes, and how to submit them. For the rules on using AI tools, read AGENTS.md first.

Before you start a larger change, please open an issue or discuss it with the maintainers, so
that work does not get duplicated or rejected late.

Muxxx is mainly tested on Linux. If you work on Windows or macOS, please tell us what you
tested and what you could not test.

For differences to upstream Mixxx, see MUXXX_CHANGES.md.


Contents

1. Getting started
2. Building
3. Tests
4. Pre-commit setup
5. Code style
6. Git workflow
7. Pull requests
8. Review and merging
9. Further reading


1. Getting started

1. Fork the repository on GitHub, then clone your fork:

       git clone https://github.com/<your-username>/muxxx.git
       cd muxxx

2. Add the upstream repository, so you can pull changes that are not in your fork:

       git remote add upstream <URL of the main Muxxx repository>

3. Create a branch for your work. Use one branch per feature or bug fix:

       git checkout -b my-feature

4. Make your changes on that branch, then open a pull request against main.


2. Building

Muxxx needs a number of libraries to build. On Debian and Ubuntu, the script
tools/debian_buildenv.sh installs them. On other distributions, install the equivalent
packages yourself. The list of dependencies is in the CMake files and in the build
environment scripts under tools/.

Configure and build in a separate build directory:

    cmake -S . -B build
    cmake --build build --parallel $(nproc)

After a successful build, the executable is build/muxxx. You can run it directly from there.
To create a package, run cpack inside the build directory.

Building an AppImage is described in tools/appimage_buildenv.sh.

Android is not a target of Muxxx. Do not add Android build code, packaging or CI jobs.


3. Tests

Run the test suite from the build directory:

    ctest

Or run the test binary directly, which is useful with a debugger:

    build/muxxx-test


4. Pre-commit setup

We use pre-commit to check formatting and style before a commit is created. This saves review
time, because style issues are caught on your machine.

Install pre-commit, then set it up in your local clone:

    pip install pre-commit
    cd muxxx
    pre-commit install
    pre-commit install -t pre-push

If a hook gets in the way of a specific commit, you can skip a single hook:

    SKIP=clang-format git commit

Do not use git commit --no-verify, because that skips all hooks.


5. Code style

Formatting for C++ is defined in the file .clang-format in the project root. Only format the
code you change. Do not reformat unrelated code in the same commit. Put formatting changes in
separate commits from logic changes.

C++ conventions in short:

- Four spaces for indentation, never tabs.
- Lines should not exceed 100 characters.
- Classes use CamelCase, methods use camelBack, member variables use the prefix m_.
- Use braces for all control flow bodies.
- Use #pragma once in headers.
- Do not use naked new and delete. Use std::make_unique, std::make_shared or make_parented.
- Wrap new code in the namespace muxxx. Use anonymous namespaces for helpers that are local
  to a .cpp file.
- Use QStringLiteral for fixed strings and tr() for strings that are shown to the user.
- Mark overrides with override.

The complete C++ style guide is on the upstream Mixxx wiki:
https://github.com/mixxxdj/mixxx/wiki/Coding-Guidelines

JavaScript for controller mappings lives in res/controllers/ and is checked with ESLint.
QML in res/qml/ and src/qml/ is checked with qmlformat and qmllint.


6. Git workflow

One branch per feature or bug fix. Keep branches small and focused.

Every commit must build. This matters for review and for git bisect.

Keep commits small. Separate refactoring commits from logic commits. A pure refactoring commit
goes first, then the commit with the logic change.

Write commit messages in the imperative mood, for example "Fix crash when the library is
empty". The first line should be short. Wrap the body at 72 characters, and explain why the
change is needed, not only what it does.

Use git commit --fixup for changes that should be squashed before merging, and only squash when
a reviewer asks you to.

Prefer merging over rebasing on branches that have an open pull request. Rebasing makes it
hard for the reviewer to see what changed since the last review. If you rebase, tell the
reviewer.

Do not commit IDE files, build directories, or other local artifacts.


7. Pull requests

Keep pull requests focused. Do not mix unrelated formatting, configuration or refactoring into
them.

Target the main branch.

If your change affects the user interface, add before and after screenshots to the pull
request.

The change must be tested by a human on a real DJ setup, or at least on a real system with
audio and controllers where that is relevant. Say in the description what you tested and how.

CI must pass before a pull request can be merged.

Every pull request description must be written by you. Read what you submit, and make sure you
can explain every change in it.


8. Review and merging

Reviewers will look at correctness, style, commit messages and the description of the change.
Please reply to review comments yourself. AI agents must not answer review comments on your
behalf.

Please review other people's pull requests when you can. You can build a branch, test it and
give feedback on how it behaves, even if you are not familiar with the code.

A pull request is merged by a maintainer after review and passing CI. Do not merge your own
pull requests.


9. Further reading

For background on the design of Mixxx, which Muxxx
builds on, see the upstream wiki at https://github.com/mixxxdj/mixxx/wiki and the Mixxx
manual at https://manual.mixxx.org/.
