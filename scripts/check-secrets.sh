#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
#
# Pre-commit guard against committing credentials or personal hardware identifiers.
#
# WHY THIS EXISTS: GitHub's own secret scanning and push protection are free for PUBLIC
# repositories but need Advanced Security on a private personal one, so they cannot be
# switched on while this repo is private - which is exactly the window in which the
# history that a future public repo will carry is being written. Git history is
# permanent: a secret committed now and redacted later is still in the history that goes
# public. This closes that window locally.
#
# When the repository is made public, enable GitHub secret scanning + push protection in
# Settings -> Code security. Keep this hook as well; it catches the UDID class, which
# GitHub does not look for.
#
# Scans only STAGED content, so it cannot be fooled by a clean working tree.
#
# Install:  git config core.hooksPath scripts/git-hooks
# Bypass:   git commit --no-verify   (think first - the history is permanent)

set -uo pipefail

fail=0

report() {
	printf '\n  [%s]\n' "$1"
	printf '%s\n' "$2" | sed 's/^/    /'
	fail=1
}

staged=$(git diff --cached --name-only --diff-filter=ACM)
[ -z "$staged" ] && exit 0

# Only the added lines, so pre-existing text does not trip every later commit.
added=$(git diff --cached --unified=0 -- $staged | grep '^+' | grep -v '^+++' || true)
[ -z "$added" ] && exit 0

# --- credentials ---------------------------------------------------------------
hit=$(printf '%s\n' "$added" | grep -nE \
	'gh[pousr]_[A-Za-z0-9]{16,}|github_pat_[A-Za-z0-9_]{20,}' || true)
[ -n "$hit" ] && report "GitHub token" "$hit"

hit=$(printf '%s\n' "$added" | grep -nE '(AKIA|ASIA)[0-9A-Z]{16}' || true)
[ -n "$hit" ] && report "AWS access key id" "$hit"

hit=$(printf '%s\n' "$added" | grep -nE -- '-----BEGIN [A-Z ]*PRIVATE KEY-----' || true)
[ -n "$hit" ] && report "private key block" "$hit"

hit=$(printf '%s\n' "$added" | grep -nE 'sk-[A-Za-z0-9_-]{20,}|xox[baprs]-[A-Za-z0-9-]{10,}' || true)
[ -n "$hit" ] && report "API key (OpenAI/Anthropic/Slack shape)" "$hit"

# Assignment of a long opaque literal to a credential-shaped name. Deliberately narrow:
# it requires quotes and 16+ characters, so prose about tokens does not match.
hit=$(printf '%s\n' "$added" | grep -niE \
	'(api[_-]?key|secret|passwd|password|auth[_-]?token|access[_-]?token)[[:space:]]*[:=][[:space:]]*.?[A-Za-z0-9/+_-]{16,}' || true)
[ -n "$hit" ] && report "credential-shaped assignment" "$hit"

# --- personal hardware identifiers --------------------------------------------
# A device UDID is a stable identifier for someone's personal handset. These were
# deliberately abbreviated before the first commit (docs/device-runbook.md); this keeps
# them out. GitHub's scanner does not look for this.
hit=$(printf '%s\n' "$added" | grep -nE '00008[0-9A-F]{3}-[0-9A-F]{16}' || true)
[ -n "$hit" ] && report "iOS device UDID (ECID form, A12+)" "$hit"

# Pre-A12 UDIDs are 40 lowercase hex characters - structurally IDENTICAL to a git
# SHA-1, and there is no way to tell them apart by shape. An earlier version of this
# check excluded hashes that resolve to an object in this repository, which was not
# enough: it blocked a legitimate commit pinning an upstream godot-cpp revision in
# CONTRIBUTING.md, because that SHA is an object in a DIFFERENT repository. A guard that
# fires on dependency pins gets switched off, so it would have cost more than it saved.
#
# Narrowed by context instead: in this project a real UDID only ever appears in device
# documentation or on a command line, so require a device-ish word on the same line.
# That keeps the realistic leak path covered without firing on every hash in prose.
# The ECID form above needs no such narrowing - nothing else looks like it.
hit=$(printf '%s\n' "$added" \
	| grep -iE 'udid|device|iphone|ipad|idevice|ecid' \
	| grep -nE '\b[0-9a-f]{40}\b' || true)
[ -n "$hit" ] && report "possible iOS device UDID (40-hex, pre-A12)" "$hit"

if [ "$fail" -ne 0 ]; then
	cat <<'MSG'

  COMMIT BLOCKED. Remove the value, or abbreviate it the way
  docs/device-runbook.md does. Real device UDIDs belong in the private fleet
  record (operations/fleet/ios-devices.md), not here.

  If this is a false positive: git commit --no-verify
MSG
	exit 1
fi
exit 0
