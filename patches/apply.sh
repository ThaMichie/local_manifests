#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Applies the Pixel C changes to the shared repositories that have no fork of their own.
#   .repo/local_manifests/patches/apply.sh            apply (run from the top of the tree)
#   .repo/local_manifests/patches/apply.sh --check    only compare each repository with the list
# series.txt has one line per repository: path, base commit, number of patches, tree id of the
# result. A repository at its base gets its patches; one that already has the result is left
# alone; anything else stops the script before that repository is touched.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
check=0
case ${1:-} in '') ;; --check) check=1 ;; *) echo "usage: $0 [--check]" >&2; exit 2 ;; esac
[ -d .repo ] && [ -s "$here/series.txt" ] || { echo "run this from the top of the source tree" >&2; exit 2; }
rc=0 seen=0
# the second test: a last line without a newline is a line too
while read -r path base count tree || [ -n "$path" ]; do
  case $path in ''|'#'*) continue ;; esac
  seen=$((seen + 1))
  [[ $path != /* && $path != *..* && $base =~ ^[0-9a-f]{40}$ && $count =~ ^[0-9]+$ && $tree =~ ^[0-9a-f]{40}$ ]] ||
    { echo "bad line for '$path' in series.txt" >&2; exit 1; }
  now=$(git -C "$path" rev-parse -q --verify 'HEAD^{tree}') || { echo "MISSING  $path: not in this source tree"; exit 1; }
  if [ "$now" = "$tree" ]; then echo "OK       $path"; continue; fi
  if [ "$check" = 1 ]; then echo "NOT YET  $path"; rc=1; continue; fi
  [ "$(git -C "$path" rev-parse HEAD)" = "$base" ] ||
    { echo "STOP     $path is not at $base: sync to the release's manifest first"; exit 1; }
  [ -z "$(git -C "$path" status --porcelain)" ] || { echo "STOP     $path has local changes"; exit 1; }
  patches=("$here/$path"/*.patch)
  [ "${#patches[@]}" = "$count" ] && [ -f "${patches[0]}" ] ||
    { echo "STOP     $path: expected $count patch(es) in $here/$path"; exit 1; }
  if ! git -C "$path" -c user.name=builder -c user.email=builder@localhost -c core.autocrlf=false \
       am -q --committer-date-is-author-date "${patches[@]}" </dev/null; then
    git -C "$path" am --abort || true
    echo "STOP     $path: a patch does not apply; the repository is back at its base"; exit 1
  fi
  now=$(git -C "$path" rev-parse 'HEAD^{tree}')
  [ "$now" = "$tree" ] || { echo "STOP     $path: the result is $now, not $tree"; exit 1; }
  echo "APPLIED  $path ($count)"
done < "$here/series.txt"
[ "$seen" -gt 0 ] || { echo "STOP     no repository in $here/series.txt"; exit 1; }
exit "$rc"
