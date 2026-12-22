# Contributing

Bug reports, printer driver captures and pull requests are welcome.

- Open an issue first for anything bigger than a small fix.
- Fork the repository, work on a branch and open a pull request against `main`. One topic per pull request.
- Run `build.bat test` (Windows) or `make test` (Linux) before you push. Add a check to `src/tests/print_test.c` when you add or change a command.
- Commit messages follow [Conventional Commits](https://www.conventionalcommits.org): `feat(printer): add PDF417`. Run `git config core.hooksPath .githooks` once to have them checked.
- UI text lives in `src/language/`, one line per text: add it to `en.h` and `vi.h`, then use it as `T(ClearAll)`. To add a language, copy `en.h`, translate it and list it in `language.c`.
- Code comments are in English.
- Every pull request needs a review from the code owner before it is merged. Unsolicited promotion and mass-generated pull requests are closed without review.

By contributing you agree that your work is released under the [license of this project](LICENSE.md).
