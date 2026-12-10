#!/usr/bin/env bash
# Pins upstream master, tries the patch series and a release build on it, and writes the draft PR's title and body.
# Writes changed/branch/title to $GITHUB_OUTPUT and the body to $BODY. Failures go in the body, not the exit code.
set -euo pipefail

readonly MAX_LOG_LINES=200
: "${GITHUB_OUTPUT:?}" "${BODY:?}" "${GITHUB_REPOSITORY:?}"

pin() { python3 -c 'import json; print(json.load(open("upstream/pin.json"))["commit"])'; }

old=$(pin)
python3 scripts/fetch_upstream.py --upgrade
new=$(pin)
if [[ ${old} == "${new}" ]]; then
  echo "changed=false" >>"${GITHUB_OUTPUT}"
  exit 0
fi
short=${new:0:7}

repo=CriminalRETeam/gta2_re
# shellcheck disable=SC2016 # the backticks are Markdown and the \( ) jq's, not the shell's
commits=$(gh api "repos/${repo}/compare/${old}...${new}" --paginate \
  -q '.commits[] | "- [`\(.sha[0:7])`](https://github.com/'"${repo}"'/commit/\(.sha)) \(.commit.message | split("\n")[0])"')

apply=ok build=skipped apply_log="" build_log=""
apply_log=$(python3 scripts/patches.py check build/src patches 2>&1) || apply=failed
if [[ ${apply} == ok ]]; then
  python3 scripts/patches.py apply build/src patches >/dev/null
  build=ok
  build_log=$(gradle assembleRelease --console=plain 2>&1) || build=failed
fi

case ${apply}/${build} in
  ok/ok) title="upstream: upgrade to ${short}" ;;
  ok/failed) title="upstream: bump pin to ${short} (build fails)" ;;
  *) title="upstream: bump pin to ${short} (patches fail to apply)" ;;
esac

log_block() { # <summary> <log>: the log's error lines and its tail, collapsed
  local errors last
  errors=$(grep -E 'error:|FAILED|What went wrong|e: ' <<<"$2" | head -n "${MAX_LOG_LINES}" || true)
  last=$(tail -n "${MAX_LOG_LINES}" <<<"$2")
  # shellcheck disable=SC2016 # the backticks are a Markdown code fence
  printf '<details><summary>%s</summary>\n\n```\n%s\n\n... last %d lines ...\n%s\n```\n\n</details>\n\n' \
    "$1" "${errors}" "${MAX_LOG_LINES}" "${last}"
}

{
  # shellcheck disable=SC2016 # the backticks are Markdown
  printf 'Upstream [`%s...%s`](https://github.com/%s/compare/%s...%s).\n\n' "${old:0:7}" "${short}" "${repo}" "${old}" "${new}"
  printf '| Step | Result |\n| --- | --- |\n| Patch series applies | %s |\n| Release build | %s |\n\n' "${apply}" "${build}"
  [[ ${apply} == failed ]] && log_block "Failed patch apply" "${apply_log}"
  [[ ${build} == failed ]] && log_block "Failed build" "${build_log}"
  [[ ${apply}/${build} == ok/ok ]] || printf 'Fix the failing patches or port code on this branch before merging.\n\n'
  printf '<details><summary>Upstream commits</summary>\n\n%s\n\n</details>\n' "${commits}"
} | head -c 60000 >"${BODY}"

{
  echo "changed=true"
  echo "branch=upstream/${short}"
  echo "title=${title}"
} >>"${GITHUB_OUTPUT}"
