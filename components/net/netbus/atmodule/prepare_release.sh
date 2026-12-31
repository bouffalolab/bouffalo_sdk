#!/usr/bin/env bash

set -euo pipefail
shopt -s extglob
trap 'exit 1' ERR

usage() {
    printf '%s\n' \
        "Usage: $0 [TAG [PREVIOUS_OR_-]]" \
        'Squash the ATModule snapshot recorded by the matching internal SDK release into a tagged local release branch.' \
        'Tag the source commit locally as TAG for the internal remote.' \
        'Generate release notes from commit subjects since the previous source release.' \
        'Build English and Chinese HTML documentation to validate the release.' \
        'Exclude this script from the release snapshot.' \
        'TAG: new ATModule release version. Defaults to the latest stable Bouffalo SDK tag.' \
        'Write the latest stable Bouffalo SDK tag to BOUFFALO_SDK_VERSION.' \
        'Run from the SDK submodule or set BL_SDK_BASE to the internal SDK checkout.' \
        'PREVIOUS_OR_-: previous public tag, or - for the first release. Defaults to github/release.' \
        'Switches to release and prints manual push commands; never pushes.'
}

fail() {
    printf 'Release preparation failed: %s\n' "$*" >&2
    exit 1
}

if [[ $# == 1 && ($1 == --help || $1 == -h) ]]; then
    usage
    exit 0
fi
[[ $# -le 2 ]] || { usage >&2; exit 2; }
if [[ $# -gt 0 ]]; then
    [[ -n $1 && $1 != -* && $1 != internal && $1 != internal/* ]] &&
        git check-ref-format "refs/tags/$1" || fail "invalid ATModule release tag: $1"
fi
root=$(git rev-parse --show-toplevel)
cd -- "$root"
status=$(git --no-optional-locks status --porcelain --untracked-files=all)
[[ -z $status ]] ||
    fail 'commit or remove all worktree/index changes before preparing a release'
source_branch=$(git rev-parse --abbrev-ref HEAD)
[[ $source_branch != release ]] || fail 'switch to the development branch before preparing another release'
sdk_repository=${SDK_REPOSITORY:-https://gitee.com/bouffalolab/bouffalo_sdk.git}
sdk_tags=$(git ls-remote --tags --refs --sort=-version:refname -- "$sdk_repository" 'refs/tags/v[0-9]*') ||
    fail "could not list tags from $sdk_repository"
sdk_version=$(awk '$2 ~ /^refs\/tags\/v[0-9]+\.[0-9]+\.[0-9]+$/ { sub(/^refs\/tags\//, "", $2); print $2; exit }' <<< "$sdk_tags")
[[ -n $sdk_version ]] || fail "no vMAJOR.MINOR.PATCH tag found in $sdk_repository"
tag=${1:-$sdk_version}
ref=refs/tags/$tag
if git show-ref --verify --quiet "$ref" || git show-ref --verify --quiet "refs/tags/internal/$tag"; then
    fail "a local tag already exists for $tag"
fi

# Public SDK tags have a v prefix. CI tags the matching internal snapshot without it.
sdk_root=${BL_SDK_BASE:-$(git rev-parse --show-superproject-working-tree)}
[[ -n $sdk_root ]] || fail 'set BL_SDK_BASE to the internal Bouffalo SDK checkout'
sdk_source_repository=ssh://gerrit.bouffalolab.com:29418/bouffalo/bouffalo_sdk
sdk_source_ref=refs/tags/${sdk_version#v}
sdk_source=$(git ls-remote --exit-code --refs "$sdk_source_repository" "$sdk_source_ref") ||
    fail "internal SDK tag not found or unreachable: $sdk_source_ref"
sdk_source=${sdk_source%%$'\t'*}
if ! git -C "$sdk_root" cat-file -e "$sdk_source^{commit}" 2>/dev/null; then
    git -C "$sdk_root" fetch --no-tags --no-write-fetch-head "$sdk_source_repository" "$sdk_source" ||
        fail "could not fetch the internal SDK snapshot for $sdk_version"
fi
sdk_at_entry=$(git -C "$sdk_root" ls-tree "$sdk_source^{commit}" -- components/net/netbus/atmodule) ||
    fail "could not read the internal SDK snapshot for $sdk_version"
source=$(awk '$1 == "160000" && $2 == "commit" { print $3 }' <<< "$sdk_at_entry")
[[ -n $source ]] || fail "internal SDK snapshot for $sdk_version does not record an ATModule commit"
if ! git cat-file -e "$source^{commit}" 2>/dev/null; then
    git fetch --no-tags --no-write-fetch-head origin || fail 'could not fetch ATModule from origin'
    git cat-file -e "$source^{commit}" 2>/dev/null || fail "SDK $sdk_version requires ATModule commit $source, which is unavailable locally"
fi

parent=
parents=()
old_changelog=
if [[ $# -lt 2 ]]; then
    previous_ref=refs/remotes/github/release
    parent=$(git rev-parse --verify --quiet "$previous_ref^{commit}") ||
        fail "missing github/release; run 'git fetch --no-tags github', or use '$0 TAG -' for the first release"
elif [[ $2 != - ]]; then
    previous_ref=refs/tags/$2
    git check-ref-format "$previous_ref" || fail "invalid previous public tag: $2"
    if ! git show-ref --verify --quiet "$previous_ref"; then
        previous_ref=refs/tags/internal/$2
    fi
    # Source tags record the corresponding public commit in their annotation.
    if previous_public=$(git cat-file tag "$previous_ref" 2>/dev/null |
        sed -n 's/^Public release commit: \([0-9a-f]\{40\}\)$/\1/p') && [[ -n $previous_public ]]; then
        previous_ref=$previous_public
    fi
    parent=$(git rev-parse --verify --quiet "$previous_ref^{commit}") ||
        fail "could not find the public commit for $2 locally"
fi
notes_range=$source
omitted_notes=
if [[ -n $parent ]]; then
    parents=(-p "$parent")
    old_changelog=$(git show "$parent:CHANGELOG.md" 2>/dev/null) ||
        fail 'previous public commit has no CHANGELOG.md'
    previous_version=$(awk '$1 == "##" { print $2; exit }' <<< "$old_changelog")
    previous_ref=refs/tags/$previous_version
    git check-ref-format "$previous_ref" ||
        fail 'could not read the previous version from CHANGELOG.md'
    if ! previous_source=$(git rev-parse --verify --quiet "$previous_ref^{commit}") || [[ $previous_source == "$parent" ]]; then
        previous_source=$(git rev-parse --verify --quiet "refs/tags/internal/$previous_version^{commit}") ||
            fail "missing the previous source tag for $previous_version; fetch it from origin"
    fi
    release_paths=(. ':(exclude)CHANGELOG.md' ':(exclude)prepare_release.sh' ':(exclude)BOUFFALO_SDK_VERSION')
    [[ $previous_source != "$parent" ]] &&
        git diff --quiet --no-ext-diff "$previous_source" "$parent" -- "${release_paths[@]}" ||
        fail "the source tag for $previous_version does not match the public snapshot"
    omitted_notes=$(git log --no-merges --reverse --format='- %s' "$source..$previous_source" -- "${release_paths[@]}")
    notes_range=$previous_source..$source
fi
release_commit=$(git branch --list '--format=%(objectname)' release)
[[ -z $release_commit || $release_commit == "$parent" ]] ||
    fail 'local release must match the previous public commit before preparing a release'
worktrees=$(git worktree list --porcelain)
if [[ $'\n'"$worktrees"$'\n' == *$'\nbranch refs/heads/release\n'* ]]; then
    fail 'local release is checked out; switch that worktree to another branch before preparing a release'
fi
if [[ $old_changelog == '# Changelog'$'\n'* ]]; then
    old_changelog=${old_changelog#*$'\n'}
    old_changelog=${old_changelog##+($'\n')}
fi
notes=$(git log --no-merges --reverse --format='- %s' "$notes_range" --)
notes=${notes:-'- No non-merge commits in this release.'}
today=$(date +%F)
changelog=$(printf '# Changelog\n\n## %s — %s\n\n%s\n' "$tag" "$today" "$notes")
if [[ -n $omitted_notes ]]; then
    printf 'SDK %s pins ATModule %s. Changes from %s outside this snapshot:\n%s\n' \
        "$sdk_version" "$source" "$previous_version" "$omitted_notes" >&2
    changelog+=$'\n\n### Changes from the previous release outside this SDK snapshot\n\n'"$omitted_notes"
fi
[[ -z $old_changelog ]] || changelog+=$'\n\n'"$old_changelog"

# Check identity before writing objects; build the release tree in a private index.
git var GIT_AUTHOR_IDENT >/dev/null
git var GIT_COMMITTER_IDENT >/dev/null
temporary=$(mktemp -d -t atmodule-release-XXXXXXXX)
trap 'rm -rf -- "$temporary"' EXIT
git archive "$source" docs | tar -x -C "$temporary"
"$temporary/docs/build_all.sh"
GIT_INDEX_FILE=$temporary/index git read-tree "$source"
GIT_INDEX_FILE=$temporary/index git update-index --force-remove -- prepare_release.sh
blob=$(printf '%s\n' "$changelog" | git hash-object -w --stdin)
GIT_INDEX_FILE=$temporary/index git update-index --add --cacheinfo "100644,$blob,CHANGELOG.md"
sdk_blob=$(printf '%s\n' "$sdk_version" | git hash-object -w --stdin)
GIT_INDEX_FILE=$temporary/index git update-index --add --cacheinfo "100644,$sdk_blob,BOUFFALO_SDK_VERSION"
tree=$(GIT_INDEX_FILE=$temporary/index git write-tree)
commit=$(git commit-tree "$tree" "${parents[@]}" -m "Release $tag")
git tag -a -m "Source for release $tag" -m "Public release commit: $commit" -- "$tag" "$source"
if ! git checkout --no-overwrite-ignore -B release "$commit"; then
    git tag -d -- "$tag" >/dev/null
    fail 'could not check out release'
fi
printf 'Release commit: %s\nSource commit: %s\nLocal source tag: %s\nChecked out local branch: release\n' \
    "$commit" "$source" "$tag"
printf 'Bouffalo SDK version: %s\n' "$sdk_version"
printf 'Manual push (replace origin and github with your internal and public remotes):\n'
printf 'git push origin %q\n' "$ref"
printf 'git push --atomic github %q %q\n' "$commit:refs/heads/release" "$commit:$ref"
