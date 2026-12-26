#!/usr/bin/env bash
# Symlink read-only source directories into ignored round6/sources/ (anonymous link names).
# The name -> target mapping is local-only and lives in ignored round6/source_links.tsv.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
R6=bin/qoi-next-research/data/round6
S=$R6/sources
LINKFILE=$R6/source_links.tsv
mkdir -p "$S"
while IFS=$'\t' read -r name target; do
  [ -z "$name" ] && continue
  ln -sfn "$target" "$S/$name"
done < "$LINKFILE"
ls -la "$S" | sed -n '1,25p'
