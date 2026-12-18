# va_arena (vendored)

`va_arena.h` is the single-header arena allocator from
[va_c_libs](https://github.com/Avicted/va_c_libs), copied unchanged from commit `7d4bfa7`
(3.2.0 plus two commits). It is licensed under **MPL-2.0** (the text is in `LICENSE` here),
not under the GPL-3.0-only that covers the rest of this repository. MPL-2.0 allows the combination;
the file keeps its own license and its own header.

Do not edit it here: change it upstream and copy it again. `src/arena.c` is the only file that
defines `VA_ARENA_IMPLEMENTATION`. The directory is added with `-isystem`, and the pre-commit hooks
skip it, so its style and warnings are upstream's concern.

To update: `cp ../va_c_libs/include/va_arena.h vendor/va_arena/` and change the commit above.
