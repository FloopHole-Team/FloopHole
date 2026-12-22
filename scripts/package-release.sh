package_release() (
    platform=$1
    bundle=$2
    version=$(sed -nE '/^## \[[0-9]+\.[0-9]+\.[0-9]+\]/{s/^## \[([0-9]+\.[0-9]+\.[0-9]+)\].*/\1/;p;q;}' \
        "$repo_root/changelog.md")
    if [ -z "$version" ]; then
        printf '%s\n' 'changelog.md must contain a version heading: ## [major.minor.patch]' >&2
        exit 1
    fi

    release_dir="$repo_root/release"
    archive="$release_dir/FloopHole-$version-$platform.zip"
    mkdir -p "$release_dir"
    temp_archive=$(mktemp "$release_dir/.FloopHole-XXXXXXXX")
    trap 'rm -f -- "$temp_archive"' EXIT
    ditto -c -k --norsrc --keepParent "$bundle" "$temp_archive"
    mv -f -- "$temp_archive" "$archive"
    printf 'Release ZIP: %s\n' "$archive"
)
