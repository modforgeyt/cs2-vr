#!/usr/bin/env bash
# Makes the release that files.txt describes, or with "check" says what it would make.
# Run by .github/workflows/release.yml when its button is pressed, and with "check" by
# release-check.yml. Needs GH_TOKEN, GITHUB_REPOSITORY and GITHUB_SHA.
#
# Everything is checked before anything is made. The release is made as a draft, which nobody
# sees, and only shown when GitHub's own SHA-256 of all three uploads is right: cs2vr.exe and
# the server's update.ps1 go by that number.
set -euo pipefail

stop() { echo "::error::Nothing was published: $1"; exit 1; }
[[ "${1:-}" == check || "${1:-}" == publish ]] || stop 'say "check" or "publish"'

here=$(cd "$(dirname "$0")" && pwd)
list=$here/files.txt
value() { sed -n "s/^$1 //p" "$list"; }
version=$(value version) build=$(value build) source=$(value source)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || stop "files.txt has no version"
[[ $build =~ ^[0-9]+$ && $source =~ ^[0-9a-f]{40}$ ]] || stop "files.txt has no build or no source"
tag=v$version title="CS2 VR $version" mod=cs2vr-$version.zip
# "kind joke" is a version beside the others: marked as a prerelease and never as the latest, so
# that no updater offers it. Its code is on a branch of its own, and the tag goes there.
kind=$(value kind) target=$GITHUB_SHA pre=false latest=true
[[ -z $kind || $kind == joke ]] || stop "files.txt says \"kind $kind\", and there is only \"joke\""
if [[ $kind == joke ]]; then title+=" (a joke)" target=$source pre=true latest=false; fi
mapfile -t hashes < <(grep -E '^[0-9a-f]{64}  [A-Za-z0-9._-]+\.zip$' "$list")
[[ ${#hashes[@]} -eq 3 ]] || stop "files.txt lists ${#hashes[@]} files and not 3"
# The mod is this version. A server zip that did not change keeps its own number, the one inside it.
names=$(for line in "${hashes[@]}"; do echo "${line:66}"; done)
grep -qxF "$mod" <<< "$names" || stop "files.txt has no $mod"
for name in cs2-private-server vr-addon-for-rented-servers; do
  grep -qxE "$name-[0-9]+\.[0-9]+\.[0-9]+\.zip" <<< "$names" || stop "files.txt has no $name with a version"
done

# --- is there room for it? ---
api=repos/$GITHUB_REPOSITORY
tags=$(gh api "$api/git/matching-refs/tags/$tag" --jq '.[].ref') || stop "GitHub did not say which tags there are"
if grep -qx "refs/tags/$tag" <<< "$tags"; then stop "there is a tag $tag already"; fi
releases=$(gh api "$api/releases?per_page=100" --jq '.[] | [.tag_name, .id, .draft] | @tsv') || stop "GitHub did not say which releases there are"
if cut -f1 <<< "$releases" | grep -qx "$tag"; then stop "there is a release or a draft for $tag already. Delete it on the Releases page first"; fi

# --- the code the tag will show is the code the mod was built from ---
git cat-file -e "$source^{commit}" 2>/dev/null || stop "commit $source is not here"
[[ $(git show "$source:VERSION" 2>/dev/null) == "$version" ]] || stop "commit $source is not version $version"
changed=$(git diff --name-only "$source" "$target" -- src tools window docs/patches scripts cs2vr-linux.sh README.md LINUX.md CHANGES.md THIRD-PARTY.md LICENSE NOTICE VERSION)
[[ -z $changed ]] || stop "changed since the mod was built: $(tr '\n' ' ' <<< "$changed")"

# --- the three files ---
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
found=$(gh api "$api/actions/runs/$build/artifacts?per_page=100" --jq ".artifacts[] | select(.name == \"${mod%.zip}\") | [.id, .expired] | @tsv") || stop "build $build cannot be read"
[[ $(grep -c . <<< "$found") -eq 1 ]] || stop "build $build has no single ${mod%.zip}"
IFS=$'\t' read -r id expired <<< "$found"
[[ $expired == false ]] || stop "GitHub has deleted build $build, as it does after 30 days. The mod has to be built again"
gh api "$api/actions/artifacts/$id/zip" > "$out/$mod" || stop "the mod's zip could not be downloaded"
files=()
for line in "${hashes[@]}"; do
  name=${line:66}
  [[ $name == "$mod" ]] || cp "$here/$name" "$out/$name" || stop "$name is missing"
  got=$(sha256sum "$out/$name" | cut -d' ' -f1)
  [[ $got == "${line:0:64}" ]] || stop "$name has the SHA-256 $got and not ${line:0:64}"
  unzip -tqq "$out/$name" > /dev/null || stop "$name is damaged"
  # The kit's update.ps1 refuses a zip whose name says another version than its own list.
  if [[ $name == cs2-private-server-* ]]; then
    inside=$(unzip -p "$out/$name" cs2-private-server/files.txt 2> /dev/null | sed -n '1s/\r$//;1p') || inside=
    [[ "$inside" == "cs2-private-server ${name:19:-4}" ]] || stop "$name holds \"$inside\""
  fi
  echo "right: $got  $name  $(stat -c %s "$out/$name") bytes"
  files+=("$out/$name")
done

{
  echo "## $title"
  if [[ $kind == joke ]]; then echo "A prerelease: the latest stays what it is, and no updater offers this one."; fi
  echo "Tag \`$tag\` on commit \`${target:0:7}\`, with these files:"
  for line in "${hashes[@]}"; do echo "- \`${line:66}\`: \`${line:0:64}\`"; done
} | tee -a "${GITHUB_STEP_SUMMARY:-/dev/null}"

if [[ $1 == check ]]; then
  echo "::notice::All three files are right, and $tag is free. This was only a check: nothing was published."
  exit 0
fi

# --- the release ---
undo() {
  local left
  left=$(gh api "$api/releases?per_page=100" --jq ".[] | select(.draft and .tag_name == \"$tag\") | .id") || true
  for id in $left; do gh api -X DELETE "$api/releases/$id" > /dev/null || true; done
}
gh release create "$tag" "${files[@]}" --repo "$GITHUB_REPOSITORY" --target "$target" --title "$title" --notes-file "$here/description.md" --draft > /dev/null \
  || { undo; stop "GitHub did not take the files"; }
draft=$(gh api "$api/releases?per_page=100" --jq ".[] | select(.draft and .tag_name == \"$tag\") | .id") || true
[[ $draft =~ ^[0-9]+$ ]] || { undo; stop "the draft cannot be found again"; }
want=$(for line in "${hashes[@]}"; do echo "${line:66} sha256:${line:0:64}"; done | sort)
got=$(gh api "$api/releases/$draft" --jq '.assets[] | "\(.name) \(.digest)"' | sort) || true
[[ $got == "$want" ]] || { undo; stop "GitHub's own list of the files is not right: $got"; }
gh api -X PATCH "$api/releases/$draft" -F draft=false -F prerelease=$pre -f make_latest=$latest > /dev/null || { undo; stop "GitHub did not show the release"; }
page="https://github.com/$GITHUB_REPOSITORY/releases/tag/$tag"
echo "Published: $page" >> "${GITHUB_STEP_SUMMARY:-/dev/null}"
echo "::notice::$title is on the Releases page: $page"
