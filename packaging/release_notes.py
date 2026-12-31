#!/usr/bin/env python3
"""Release notes for one HX-MiteMite Release, from git alone (no API): the squash commits on main since the previous
release tag, grouped by their conventional type (新功能, 修复, 性能, 其他), each linked to its PR, under a line saying
which build it is. HX-UI-Qt's HxReleaseNotes reads these lines back for 更新日志 and 版本对比 in the app.

  packaging/release_notes.py --repo HengXin666/HX-MiteMite --tag v0.1.0-r22 --commit abc1234 --date 2027-01-01

--since overrides the previous tag (default: the newest v* tag reachable from HEAD other than --tag itself).
"""
import argparse
import re
import subprocess
import sys

KINDS = {"feat": "新功能", "fix": "修复", "perf": "性能"}
ORDER = ["新功能", "修复", "性能", "其他"]
SUBJECT = re.compile(r"^(?P<type>[A-Za-z]+)(?:\((?P<scope>[^)]*)\))?!?:\s*(?P<text>.+)$")
TRAILING_PR = re.compile(r"\s*\(#(\d+)\)\s*$")
MAX_COMMITS = 200


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout.strip()


def previous_tag(tag):
    try:
        found = git("describe", "--tags", "--abbrev=0", "--match", "v*", "--exclude", tag, "HEAD")
    except subprocess.CalledProcessError:
        return ""
    return found


def commits(since):
    span = f"{since}..HEAD" if since else "HEAD"
    out = git("log", "--first-parent", "--no-merges", f"--max-count={MAX_COMMITS}", "--format=%h%x09%s", span)
    return [line.split("\t", 1) for line in out.splitlines() if "\t" in line]


def item(repo, short, subject):
    """(kind, markdown bullet) for one squash subject"""
    pr = None
    m = TRAILING_PR.search(subject)
    if m:
        pr = int(m.group(1))
        subject = subject[: m.start()]
    kind, scope, text = "其他", "", subject.strip()
    c = SUBJECT.match(text)
    if c:
        kind = KINDS.get(c.group("type").lower(), "其他")
        scope = (c.group("scope") or "").strip()
        text = c.group("text").strip()
    line = "- " + (f"**{scope}** " if scope else "") + text
    if pr:
        line += f" ([#{pr}](https://github.com/{repo}/pull/{pr}))"
    else:
        line += f" ([{short}](https://github.com/{repo}/commit/{short}))"
    return kind, line


def render(repo, tag, commit, date, since, entries):
    head = f"构建 `{commit}` · {date}"
    if since:
        head += f" · [与 {since} 对比](https://github.com/{repo}/compare/{since}...{tag})"
    groups = {k: [] for k in ORDER}
    for short, subject in entries:
        kind, line = item(repo, short, subject)
        groups[kind].append(line)
    parts = [head]
    for kind in ORDER:
        if groups[kind]:
            parts.append(f"### {kind}\n\n" + "\n".join(groups[kind]))
    if len(parts) == 1:
        parts.append("这次没有合入新的改动。")
    return "\n\n".join(parts) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--repo", required=True, help="owner/name for the links")
    ap.add_argument("--tag", required=True, help="the tag this Release gets, e.g. v0.1.0-r22")
    ap.add_argument("--commit", default="", help="short commit of the build (default: HEAD)")
    ap.add_argument("--date", default="", help="build date YYYY-MM-DD (default: HEAD's commit date)")
    ap.add_argument("--since", default=None, help="previous tag (default: newest other v* tag reachable from HEAD)")
    a = ap.parse_args()
    commit = a.commit or git("rev-parse", "--short=7", "HEAD")
    date = a.date or git("log", "-1", "--format=%cs", "HEAD")
    since = previous_tag(a.tag) if a.since is None else a.since
    sys.stdout.write(render(a.repo, a.tag, commit, date, since, commits(since)))


if __name__ == "__main__":
    main()
