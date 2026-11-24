#!/usr/bin/env bash
# Scan for credentials with git-secrets. Arguments go to git-secrets as given:
#   scan-secrets.sh --pre_commit_hook    the staged files (the pre-commit hook)
#   scan-secrets.sh --scan               every tracked file
#   scan-secrets.sh --scan-history       every commit
#
# git-secrets reads its patterns from git configuration, which a clone does
# not carry, and with no pattern it passes everything. So the patterns live
# here and reach git through GIT_CONFIG_* for this one run. Patterns a clone
# adds with `git secrets --add` apply as well.
set -euo pipefail

if ! command -v git-secrets >/dev/null 2>&1; then
    echo "scan-secrets: git-secrets is not installed, so nothing was scanned." >&2
    echo "Install it from https://github.com/awslabs/git-secrets." >&2
    exit 1
fi

# Extended regular expressions, one per kind of credential. Each is written
# so that it does not match its own line in this file.
patterns=(
    # AWS access key IDs
    '(A3T[A-Z0-9]|AKIA|AGPA|AIDA|AROA|AIPA|ANPA|ANVA|ASIA)[A-Z0-9]{16}'
    # GitHub tokens: classic, OAuth, server, user, refresh, fine-grained
    'gh[pousr]_[A-Za-z0-9]{36}'
    'github_pat_[A-Za-z0-9_]{22,}'
    # GitLab personal access tokens
    'glpat-[A-Za-z0-9_-]{20,}'
    # Private key blocks. git-secrets splits a pattern at a space, so the
    # space is written as a class.
    'BEGIN.*PRIVATE[[:space:]]KE[Y]-----'
    # 1Password secret references
    'op://[A-Za-z0-9/_-]+/[A-Za-z0-9/_-]+/[A-Za-z0-9/_-]+'
)

n=${GIT_CONFIG_COUNT:-0}
for pattern in "${patterns[@]}"; do
    export "GIT_CONFIG_KEY_$n=secrets.patterns"
    export "GIT_CONFIG_VALUE_$n=$pattern"
    n=$((n + 1))
done
export GIT_CONFIG_COUNT="$n"

exec git secrets "$@"
