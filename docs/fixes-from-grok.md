# Made by AI
# Fixes from Grok

These commits sit on `main` at `aec5595`. Each fix is its own commit. No patch conflicted.

## Fixes

1. **Crafting at an item's cap.** `craft` used to take the ingredients and then fail to give a result that did not fit under `most`. It now checks that first, and changes nothing if the result would not fit. Test: `gameplay_tests`, "crafting does not use up ingredients when the result does not fit".
2. **Docs.** `docs/making-a-game.md` now names the 2.5D style `side-view`, and the heading "Worlds of blocks and tiles" is no longer joined to the next paragraph. `accursed --check games/first-game` passed.
3. **Live reload.** A saved file is noticed by time, size, and a hash of the contents, so a rewrite that keeps the same time is not missed. Test: `project_tests`, "a saved file is noticed even when its time stays the same".

## Tests on this machine (Ubuntu 24.04, Xvfb)

| Build | Result |
| --- | --- |
| GCC 13, Release, `-Werror` | Built. `ctest`: 32 of 32 passed. |
| GCC 14, Release, `-Werror` | Did not finish. GCC 14 reports `-Wmaybe-uninitialized` in `engine/building/src/building_module.cpp` (`readBuilt`). The same warning happens on unpatched `aec5595`. |
| `modding_tests`, 10 solo runs, GCC 13 | 10 passed, 0 failed. |

The rendering check "the picture follows the window size" passed in this run. It had failed on an earlier headless Xvfb box before these changes.
