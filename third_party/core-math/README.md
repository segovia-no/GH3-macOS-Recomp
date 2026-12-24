# CORE-MATH (vendored subset)

Correctly rounded math functions (MIT), used by SwARc's runtime for the x64
CRT's math imports. See `cmake/coremath.cmake` in SwARc.

- Upstream: <https://gitlab.inria.fr/core-math/core-math> (project id 35719)
- Commit: `74fcd1094a316164c94481f40f5c9658439bee63` (the `GIT_TAG` SwARc pins)
- License: MIT, `LICENSE` (copyright CERN, Inria and the CORE-MATH authors; each
  source file carries its own notice)

## What is here, and why only this

Only the files SwARc compiles: the 17 functions in `COREMATH_FUNCTIONS`
(`src/binary32/{acos,asin,atan,atan2,cos,log,log2,log10,pow,sin,tan}` and
`src/binary64/{atan,cos,exp,log,pow,sin}`, one `.c` each) plus the four
headers that `binary64/pow` and `binary64/log` include (`dint.h`, `pow.h`,
`qint.h`). 21 files, about 650 KB.

The full upstream repository is large (a shallow `git fetch --depth 1` of
that commit is well over 130 MB: binary16/32/64/128 sources and
build files, of which the build uses none besides the files above), and
`gitlab.inria.fr` closes long transfers. On a slow connection the `git clone`
that `FetchContent` runs failed three times in a row (`curl 56`, `curl 92`,
`early EOF`), and so did a shallow fetch and the tarball of the commit, near
the end, after 30 minutes. A build that depends on that clone then fails
before it starts. These files were instead downloaded one by one from the
GitLab API (`/api/v4/projects/35719/repository/files/<path>/raw?ref=<commit>`),
which is a few small requests.

`scripts/setup/fetch_swarc.sh` passes this folder to SwARc's CMake as
`FETCHCONTENT_SOURCE_DIR_COREMATH` (override the path with `COREMATH_DIR`), so
the clone is skipped.

## Limits

- The files were not compared with a full clone (no git object hashes were
  checked); they come from the official host over HTTPS at the pinned commit,
  and they compile into `libcoremath.a`.
- If SwARc's `COREMATH_FUNCTIONS` list changes, or `GIT_TAG` moves, this
  folder has to be updated to match: add the new function's `.c` (and any
  header it includes) from the same commit, or delete this folder to go back
  to the full clone.
- The GH3 Builder kit (`packaging/builder/make_kit.sh`) fetches CORE-MATH
  itself in its own build and does not use this folder.
