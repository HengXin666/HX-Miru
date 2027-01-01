#!/usr/bin/env bash
# packaging/prune-releases.sh on a made-up Release list (DRY_RUN): the newest 5 v<version>-r* by creation time stay,
# a branch prerelease counts like the rest, the Release marked latest stays even when it is older, other versions and
# tags stay, and a list within the limit deletes nothing
set -euo pipefail
PRUNE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/prune-releases.sh"
d="$(mktemp -d)"; trap 'rm -rf -- "${d}"' EXIT
r() { printf '{"tagName":"%s","createdAt":"2027-01-01T%s:00:00Z","isLatest":%s}' "$1" "$2" "${3:-false}"; }
printf '[%s]\n' "$(IFS=,; echo "$(r v0.1.0-r22 22 true),$(r v0.1.0-r21 21),$(r v0.1.0-r20 20),$(r v0.1.0-r19 19),\
$(r v0.1.0-r18 18),$(r v0.1.0-r16 16),$(r v0.1.0-r15 15),$(r v0.1.0-r15-g600a973 14),$(r v0.2.0-r1 13),$(r v0.1.0 12)")" \
  > "${d}/list.json"
fails=0
check() { # check <name> <expected deletions, space separated> <env...>
  local name="$1" want="$2"; shift 2
  local got
  got="$(env RELEASES_JSON="${d}/list.json" DRY_RUN=1 VERSION=0.1.0 "$@" "${PRUNE}" \
    | sed -n 's/^prune-releases: delete //p' | tr '\n' ' ' | sed 's/ $//')"
  if [ "${got}" = "${want}" ]; then echo "ok   ${name}"; else echo "FAIL ${name}: got '${got}', want '${want}'"; fails=1; fi
}
check "keeps the newest 5" "v0.1.0-r16 v0.1.0-r15 v0.1.0-r15-g600a973"
check "within the limit" "" KEEP=20
# latest moved back to r15 (a re-release): it stays, the rest beyond 5 go
sed -i 's/"isLatest":true/"isLatest":false/; s/\("v0.1.0-r15","createdAt":"[^"]*","isLatest":\)false/\1true/' "${d}/list.json"
check "latest never deleted" "v0.1.0-r16 v0.1.0-r15-g600a973"
exit "${fails}"
