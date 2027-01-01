#!/usr/bin/env bash
# Keeps the newest $KEEP (default 5) Releases tagged v<version>-r* (version = project(VERSION) in CMakeLists.txt, or
# $VERSION) and deletes the older ones with their tags. The Release marked latest is never deleted. DRY_RUN=1 only
# prints what would go; RELEASES_JSON=<file> reads the list from that file (gh release list --json
# tagName,createdAt,isLatest) instead of asking GitHub.
set -euo pipefail
cd "$(dirname "$0")/.."
keep="${KEEP:-5}"
version="${VERSION:-$(sed -nE 's/^project\(hx-mitemite VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt)}"
[ -n "${version}" ] || { echo "prune-releases: no version" >&2; exit 1; }
if [ -n "${RELEASES_JSON:-}" ]; then list="$(cat "${RELEASES_JSON}")"
else list="$(gh release list --limit 1000 --json tagName,createdAt,isLatest)"; fi
old="$(jq -r --arg re "^v${version//./\\.}-r[0-9]" --argjson keep "${keep}" '
  [.[] | select(.tagName | test($re))] | sort_by(.createdAt) | reverse | .[$keep:][]
  | select(.isLatest | not) | .tagName' <<<"${list}")"
[ -n "${old}" ] || { echo "prune-releases: nothing older than the newest ${keep}"; exit 0; }
while read -r tag; do
  echo "prune-releases: delete ${tag}"
  [ -n "${DRY_RUN:-}" ] || gh release delete "${tag}" --yes --cleanup-tag
done <<<"${old}"
