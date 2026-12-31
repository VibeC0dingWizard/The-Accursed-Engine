# Made by AI
# Fixes from Grok

These commits sit on `claude/project-thread-y3aue1` at `70ae7b8`. The branch was first made from `cc778f9`, then rebased onto `70ae7b8` after that commit landed. The rebase was clean. `makers.hpp` had changed upstream, and the unused-binding removal still applied. Each fix is its own commit. The sapling fix was left out, because `92621ea` already made saplings grow into the whole tree.

## Fixes

1. **Crafting at an item's cap.** `craft` used to take the ingredients and then fail to give a result that did not fit under `most`. It now checks that first, following this branch's group rules, and changes nothing if the result would not fit. Timed station recipes are left alone. Test: `gameplay_tests`, "crafting does not use up ingredients when the result does not fit".
2. **GCC 13 and GCC 14 warnings.** `-Werror` stopped the build in `town_files.cpp`, `caves.hpp`, `makers.hpp`, `labor_module.cpp`, and `builders_module.cpp`. Those warnings are gone.
3. **Docs.** `docs/making-a-game.md` now names the 2.5D style `side-view`, and the heading "Worlds of blocks and tiles" is no longer joined to the next paragraph. `accursed --check games/first-game` passed.
4. **OpenGL clearness.** The OpenGL shader wrote alpha `1` after computing `solid`. It now writes `solid`, matching Direct3D. Tests: the existing transparency checks, and `rendering_tests`, "a clear shape lets what is behind it show through".
5. **Live reload.** A saved file is noticed by time, size, and a hash of the contents, so a rewrite that keeps the same time is not missed. Test: `project_tests`, "a saved file is noticed even when its time stays the same".

## Tests on this machine (Ubuntu 24.04, Xvfb)

| Build | Result |
| --- | --- |
| GCC 14, Release, `-Werror` | Built. `ctest`: 87 of 87 passed, including the new `houses_tests`. |
| GCC 13, Release, `-Werror` | Did not finish. GCC 13 hits an internal compiler error in `engine/fishing/src/fishing_module.cpp` (`draw`, around the `setLook` call). The same crash happens on unpatched `cc778f9`. Every other file compiled, including the warning fixes. |
| `modding_tests`, 10 solo runs, GCC 14 | 10 passed, 0 failed. |

The rendering check "the picture follows the window size" passed in this run. It had failed on an earlier headless Xvfb box before these changes.
