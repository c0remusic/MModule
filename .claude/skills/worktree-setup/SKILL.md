---
name: worktree-setup
description: Make a fresh MModule worktree (.claude/worktrees/*) buildable offline - check out its submodules from repositories already on this disk, then configure temp/cmake_vs22. Use when a worktree has empty source/JUCE, source/dsp56300 or no temp/cmake_vs22, before its first build or gate, or when the user asks to set a worktree up.
---

# worktree-setup

A new worktree starts without its submodules and without a build directory. `setup.ps1` fills both, offline.

## Steps

1. Check that it is needed: `source/JUCE/CMakeLists.txt` missing, or `temp/cmake_vs22/CMakeCache.txt` missing. If
   both exist, say so and stop.
2. Run, from the worktree, in the background (the configure takes a few minutes):

   ```powershell
   pwsh -NoProfile -File .claude\skills\worktree-setup\setup.ps1
   ```

   `-SkipConfigure` checks out the submodules only. `-Worktree <dir>` sets up another worktree.
3. Read its last lines. It names, for each submodule, the local repository it came from, and ends on `ready:` or
   on the reason it stopped.
   - "no local repository for: X": the main checkout has never fetched X. Tell the user; do not fetch from the
     network unasked.
   - `git submodule status` showing `-` before every submodule after a success is expected: the URLs were given
     on the command line, not written to `.git/config`.
4. Do not start a build or a gate while it runs. The gate configures `temp/cmake_lockstep` itself the first time.

## What it does

- Every submodule and theirs (dsp56300's asmjit, freetype's dlg: CMake needs asmjit), each from the first local
  repository that holds the commit its parent pins. A submodule commit made in one worktree lives only in that
  worktree's `.git/worktrees/<name>/modules`, as does source/JUCE9 today: the script looks there too.
- `core.longpaths`: JUCE's iOS example assets pass Windows' 260 characters under a deep path.

## What it does not do

- Fetch: a commit no local repository holds stops it, named.
- The ROMs and data (`GEARMULATOR_MD_FIRMWARE_BIN`, the Syntakt files): the gate finds them where CLAUDE.md says.
