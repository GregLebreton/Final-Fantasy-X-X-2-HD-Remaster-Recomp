# Contributing

Bug reports, fixes and testing are welcome.

## The one rule: nothing from the game

This project only works because it ships no part of the game. Never commit, attach to an issue or pull
request, or upload anywhere:

- anything in `gen/` or `build/` (converted code, built libraries, APKs)
- files from the game folder or made from it: the exes, DLLs, `.vbf` files, `magicFiles`, movies, saves, and
  memory or texture dumps

`.gitignore` keeps the build folders out, but check `git status` before you commit. Screenshots of the game
running are fine in issues.

## Where things live

- `tools/`: the converters, the on-device build (`ondevice_build.py`, `native/`) and the checks on your copy of the game
- `runtime/host/`: what the game runs on: graphics, sound, input, movies, and the data for the bottom screen
- `android/`: the app: start screen, options and the bottom-screen pages
- `patches/`: changes to pcrecomp
- `docs/`: how it works, and what has been measured

Keep pull requests to one change and say what you tested on. By sending a pull request you agree to license your
change under the MIT License, like the rest of the project.
