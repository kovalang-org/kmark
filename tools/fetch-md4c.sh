#!/usr/bin/env bash
# Fetch md4c into upstream/ (ignored by git) at the commit this port follows, and build its program as md4c does.
# Needs git, cmake, make and a C compiler. Running it again only does what is missing.
#   upstream/md4c/build/md2html/md2html   the program tools/conformance and tools/differential compare with
set -euo pipefail
cd "$(dirname "$0")/.."
md4c=f9e5eb232b95b737373ae706648cb75bd259ed1a

# Not a plain `git -C` test: without a repository of its own there, git would answer for this one.
if [ "$(git -C upstream/md4c rev-parse --show-toplevel 2>/dev/null)" != "$(pwd -P)/upstream/md4c" ]; then
  git clone -q https://github.com/mity/md4c upstream/md4c
fi
git -C upstream/md4c cat-file -e "$md4c^{commit}" 2>/dev/null || git -C upstream/md4c fetch -q origin "$md4c"
git -C upstream/md4c checkout -q --detach "$md4c"
git -C upstream/md4c log -1 --format='upstream/md4c at %h (%cs) %s'

cmake -S upstream/md4c -B upstream/md4c/build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build upstream/md4c/build
