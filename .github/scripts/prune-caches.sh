#!/usr/bin/env bash
# Delete all but the newest of the Actions caches saved on reckless/main whose key starts with a prefix, so that a run
# per push does not pile up multi-gigabyte entries against the repository's 10 GB cache budget (RECKLESS.md, "CI").
# Used by the push run on reckless/main after it has saved its caches; needs GH_TOKEN and the actions: write permission.
#
#   prune-caches.sh <key prefix>...
set -u

for prefix in "$@"; do
    gh cache list --repo "$GITHUB_REPOSITORY" --ref refs/heads/reckless/main --key "$prefix" --limit 100 \
        --json id,key,createdAt --jq 'sort_by(.createdAt) | reverse | .[1:] | .[] | "\(.id) \(.key)"' |
    while read -r id key; do
        echo "deleting superseded cache $key"
        gh cache delete "$id" --repo "$GITHUB_REPOSITORY" || true
    done
done
