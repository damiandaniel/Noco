# Contributing

## Setup

Requirements: the build dependencies listed in `README.md`, plus `shellcheck`, `Xvfb`, `xdotool`, `xwininfo` and `xprop` for the checks.

```
make
make lint
make test
```

`CC=clang` selects the compiler. `make lint` runs `shellcheck` and a full build with `-Werror`. `make test` builds `noco-wm` with AddressSanitizer and runs `tests/wm.sh` against a virtual X server on display `:99` (`NOCO_TEST_DISPLAY` changes it). The tests use an empty home directory and never touch your session or configuration. Run `make` again afterwards: `make test` removes its sanitizer build.

## Rules

- Every behavior change to the window manager needs a case in `tests/wm.sh`. A bug fix needs a case that fails without the fix.
- `make lint test` must pass with no warnings.
- **No new dependencies.** The dependencies in `README.md` are the complete list. Noco has no compositor and stays that way.
- Comments explain why the code does something, never what it does. No commented-out code.
- Everything that comes from outside is untrusted: X properties and events from other clients, D-Bus messages, files, and the configuration. Read 32-bit properties with `noco_get_property32`, which checks type and format. Bound sizes and counts before allocating. Check every allocation.
- Configuration values are validated and clamped in `shell/src/config.c`. A bad value must not be able to produce a zero-sized window or a division by zero.
- Programs are started with `noco_spawn`. Never build a command line from a window title, a file name or any other external string.
- Code is C11, four spaces per indent, `snake_case` names. Code shared by several programs lives in `shell/` and its functions start with `noco_`.
- Compiled binaries are never committed.

## Adding a configuration option

1. Add the field to `NocoConfig` in `shell/include/config.h` and its default to `set_defaults` in `shell/src/config.c`.
2. Read it in `noco_config_load` with `get_int`, `get_double`, `get_color` or `get_string`, giving a safe range.
3. Document it in `config/noco.conf` and `README.md`, and add a line to `CHANGELOG.md`.

## Responsible use of AI

This project follows the position Debian adopted in its 2026 general resolution "Responsible Use of Generative AI" (https://www.debian.org/vote/2026/vote_002), with one addition on training, below.

- AI tools are neither required nor forbidden. Every contribution is held to the same standards of correctness, tests, maintainability and license compliance, however it was produced.
- You are responsible for everything you submit. Read, test, and understand AI-assisted output before submitting it, and be ready to explain and defend it. Submitting unreviewed generated output is not acceptable.
- Disclosure of AI assistance is encouraged but not required. A commit trailer such as `Assisted-by:` works.
- The legal status of generated output is unsettled. Consider where output may come from and do not submit material whose licensing you cannot reasonably justify. Everything contributed is under the license in `LICENSE`.
- Do not send non-public material to third-party AI services: embargoed security reports, private communications, credentials, keys.
- Bulk or automated changes, such as mass pull requests or automated issue filing, need prior discussion in an issue and a human who oversees the process and answers for its output.
- Maintainers may close submissions that show no sign of human review.

### No AI training

We, the maintainers of Noco, would be happy if this repository's content (source, documentation, issues, pull requests, discussions) wasn't used to train or fine-tune machine learning models. We would be happy if Contributors didn't use tools or services that retain code from this project for model training.

The project stays under the GNU General Public License version 3 in `LICENSE`, which grants these rights regardless. This request is therefore not binding.

## Branches, commits and pull requests

- Never commit directly to the default branch. Every change lives on its own topic branch and goes through a pull request.
- One topic per branch and per pull request. Name branches `feature/<topic>`, `fix/<topic>`, `docs/<topic>`, `ci/<topic>` or `refactor/<topic>`.
- Branch from the current default branch. Keep pull requests small enough to review in one sitting.
- One logical change per commit, imperative subject line, under 72 characters.
- Fill in every section of the pull request template. A good description explains why the change is needed, how it works, what was tested and what was not, and what is left for later. "None" is a valid answer for a section, an empty section is not.

## Bugs

Security problems are not reported in public issues. See `SECURITY.md`.

Open an issue at https://github.com/damiandaniel/Noco/issues. Include the component, the steps to reproduce, anything it printed to standard error, the relevant part of `noco.conf`, the distribution and release, the versions of GLib and GTK (`pkg-config --modversion glib-2.0 gtk+-3.0`), and the X server.
