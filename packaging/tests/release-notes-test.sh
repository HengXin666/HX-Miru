#!/usr/bin/env bash
# packaging/release_notes.py on a throwaway repo: commits since the previous v* tag only, grouped 新功能 / 修复 / 性能 /
# 其他 in that order, PR links from the trailing (#N) (an issue reference before it stays in the text), a commit link
# when there is no PR, the build line, and the empty case
set -euo pipefail
NOTES="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/release_notes.py"
d="$(mktemp -d)"; trap 'rm -rf -- "${d}"' EXIT
cd "${d}"
git init -q -b main .
c() { git -c user.name=t -c user.email=t@t commit -q --allow-empty -m "$1"; }
c "feat(player): 旧功能 (#1)"
git tag v0.1.0-r1
c "fix(upgrade): 进度不再丢 (#45)"
c "feat(player): 补帧开关立即生效 (#30) (#39)"
c "perf(viewer): 解码快一倍 (#50)"
c "docs: README"
c "随手改了一处"
out="$(python3 "${NOTES}" --repo o/App --tag v0.1.0-r6 --commit abc1234 --date 2027-01-01)"
printf '%s\n' "${out}"
fails=0
want() { grep -qF -- "$1" <<<"${out}" || { echo "FAIL: missing: $1"; fails=$((fails + 1)); }; }
want '构建 `abc1234` · 2027-01-01 · [与 v0.1.0-r1 对比](https://github.com/o/App/compare/v0.1.0-r1...v0.1.0-r6)'
want '- **upgrade** 进度不再丢 ([#45](https://github.com/o/App/pull/45))'
want '- **player** 补帧开关立即生效 (#30) ([#39](https://github.com/o/App/pull/39))'
want '- **viewer** 解码快一倍 ([#50](https://github.com/o/App/pull/50))'
want '- README ([' 
want '- 随手改了一处 (['
grep -q '旧功能' <<<"${out}" && { echo "FAIL: a commit before the previous tag is listed"; fails=$((fails + 1)); }
order="$(grep -o '^### .*' <<<"${out}" | tr '\n' ' ')"
[[ "${order}" == "### 新功能 ### 修复 ### 性能 ### 其他 " ]] || { echo "FAIL: order: ${order}"; fails=$((fails + 1)); }
git tag v0.1.0-r6
empty="$(python3 "${NOTES}" --repo o/App --tag v0.1.0-r7 --commit abc1234 --date 2027-01-01)"
grep -q '没有合入新的改动' <<<"${empty}" || { echo "FAIL: empty range"; fails=$((fails + 1)); }
first="$(python3 "${NOTES}" --repo o/App --tag v0.1.0-r6 --since '' --commit abc1234 --date 2027-01-01)"
grep -q '旧功能' <<<"${first}" || { echo "FAIL: --since '' lists everything"; fails=$((fails + 1)); }
echo "release-notes-test: ${fails} failure(s)"
exit $((fails > 0))
