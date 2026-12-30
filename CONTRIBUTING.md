# Contributing to Harpoon MP

Help is welcome: code, rules, scenarios, database records, tests and bug reports.

1. For anything larger than a fix, [open an issue](https://github.com/snigrott/harpoon-mp/issues) first.
2. Follow the [development workflow](docs/DEVELOPMENT_WORKFLOW.md): a branch of your own from `version-2.7`, and a pull request back into it. [Building](docs/BUILDING.md) says how to build and test.
3. Read [AGENTS.md](AGENTS.md) for where things belong. A change to a rule changes its page in [`rules/`](rules/README.md) too.

## License of what you contribute

The game is free to play, change and share for any noncommercial purpose, under the [PolyForm Noncommercial License 1.0.0](LICENSE.md).
By opening a pull request you agree that your contribution is under the same license, and you confirm that you wrote it or may pass it on. You keep your copyright.

## Data and other people's work

- **Say where it comes from.** A database record names its pages in `references` or `source`; a rule page links them. Mark what you estimated.
- **Then run** `python3 tools/sources.py --write`. It brings the lists in [SOURCES.md](SOURCES.md) up to date. A test fails if you forget.
- A new data set, picture, sound or library gets a row in the tables of SOURCES.md, with its license and how to fetch it again.
- Do not add code under the GPL, material that may not be shared, or tables, page images and text copied from the Admiralty Trilogy books or another game.
