#!/usr/bin/env bash
# One worktree for each task, removed again when its pull request is open. They live in ~/picosynth-worktrees.
# Removing one also removes its build folder and local branch, and is refused if anything would be lost.
#
#   tools/worktree.sh new BRANCH [BASE]  make a worktree on a new branch (BASE: origin/main)
#   tools/worktree.sh done [NAME]        remove this worktree, or the named one
#   tools/worktree.sh list               all worktrees, and whether they can be removed
#   tools/worktree.sh clean [--yes]      remove all that can be and are idle. Without --yes it only lists them
set -euo pipefail

here=$(git rev-parse --show-toplevel)
main=$(git worktree list --porcelain | sed -n '1s/^worktree //p')
root="$HOME/picosynth-worktrees"
build="$HOME/picosynth-build"

usage() { sed -n '5,8s/^# *//p' "$0"; exit 2; }

others() { git worktree list --porcelain | sed -n 's/^worktree //p' | tail -n +2; }

# Why a worktree has to stay, or nothing if it can be removed.
keep() {  # path
    local path=$1 n p cwd
    n=$(git -C "$path" status --porcelain | wc -l)
    [ "$n" = 0 ] || { echo "$n uncommitted files"; return; }
    n=$(git -C "$path" rev-list --count HEAD --not --remotes)
    [ "$n" = 0 ] || { echo "$n commits not pushed"; return; }
    for p in /proc/[0-9]*; do
        cwd=$(readlink "$p/cwd" 2> /dev/null) || continue
        case $cwd/ in "$path"/*) [ "${p#/proc/}" = $$ ] || [ "$path" = "$here" ] || { echo "in use"; return; } ;; esac
    done
}

# Committed or checked out in the last two hours: an agent may still be at work there.
recent() {
    local log
    log="$(git -C "$1" rev-parse --absolute-git-dir)/logs/HEAD"
    [ -n "$(find "$log" -mmin -120 2> /dev/null)" ]
}

remove() {  # path
    local path=$1 name branch
    name=$(basename "$path")
    branch=$(git -C "$path" branch --show-current)
    git -C "$main" worktree remove "$path"
    [ -z "$branch" ] || [ "$branch" = main ] || git -C "$main" branch -q -D "$branch"
    [ "$name" = "$(basename "$main")" ] || rm -rf "${build:?}/${name:?}"
    echo "removed $name${branch:+ (and its local branch $branch)}"
}

mode=${1:-}
[ $# = 0 ] || shift
case $mode in
    new)
        [ $# -ge 1 ] || usage
        path="$root/${1//\//-}"
        git fetch -q origin
        git worktree add -q --no-track -b "$1" "$path" "${2:-origin/main}"
        echo "$path" ;;
    done)
        path=$here
        if [ $# -ge 1 ]; then
            path=$(others | awk -v n="$1" '{ m = $0; sub(".*/", "", m) } m == n')
        fi
        [ -n "$path" ] && [ "$path" != "$main" ] || { echo "not a removable worktree: ${1:-$here}"; exit 1; }
        git fetch -q origin
        why=$(keep "$path")
        [ -z "$why" ] || { echo "kept $(basename "$path"): $why"; exit 1; }
        cd "$main"
        remove "$path" ;;
    list | clean)
        git fetch -q origin
        for path in $(others); do
            why=$(keep "$path")
            [ -n "$why" ] || ! recent "$path" || why="changed in the last 2 hours"
            if [ -n "$why" ]; then
                echo "keep $(basename "$path"): $why"
            elif [ "$mode" = clean ] && [ "${1:-}" = --yes ]; then
                remove "$path"
            else
                echo "can go $(basename "$path")"
            fi
        done ;;
    *) usage ;;
esac
