#!/bin/sh
# Run again to update. Only the final line starts the install, in case the pipe is cut short.
set -eu
name=kmark
version=${KMARK_VERSION:-}
bin=${KMARK_BIN_DIR:-$HOME/.local/bin}

fail() { echo "$name install: $*" >&2; exit 1; }
download() {
    curl -q --proto '=https' -fsSL --retry 3 -o "$work/$1" "$base/$1" || fail "could not download $base/$1"
}

main() {
    command -v curl >/dev/null || fail 'curl is required'
    machine=$(uname -s)-$(uname -m)
    case $machine in
        Linux-x86_64) platform=linux-x86_64 ;;
        Linux-aarch64|Linux-arm64) platform=linux-arm64 ;;
        Darwin-arm64) platform=macos-arm64 ;;
        *) fail "unsupported platform: $machine (need Linux x86-64 or arm64, or macOS on Apple silicon)" ;;
    esac
    if [ "$platform" = macos-arm64 ] && [ "$(sw_vers -productVersion | cut -d. -f1)" -lt 15 ]; then
        fail 'need macOS 15 or later'
    fi
    base=https://github.com/kovalang-org/$name/releases
    if [ -n "$version" ]; then
        version=${version#v}
        case $version in *[!0-9.]*) fail 'expected a version like 0.1.0' ;; esac
        echo "$version" | grep -Eq '^[0-9]+[.][0-9]+[.][0-9]+$' || fail 'expected a version like 0.1.0'
        base=$base/download/v$version
    else
        base=$base/latest/download
    fi

    case $bin in /*) ;; *) bin=$PWD/$bin ;; esac
    mkdir -p "$bin" || fail "cannot create $bin"
    licenses=$bin/.$name-licenses
    [ ! -L "$licenses" ] || fail "$licenses is a symlink"
    if [ -e "$bin/$name" ] || [ -L "$bin/$name" ]; then
        [ -f "$bin/$name" ] && [ ! -L "$bin/$name" ] && [ -f "$licenses/NOTICES" ] ||
            fail "move $bin/$name aside before installing"
    fi
    work=$(mktemp -d "$bin/.$name.XXXXXX") || fail "cannot write to $bin"
    trap 'rm -rf "$work"' EXIT
    trap 'exit 130' HUP INT TERM
    download SHA256SUMS
    # Only accept one matching release filename, never a path from the sums file.
    entry=$(awk -v n="$name" -v p="$platform" '
        NF == 2 && $2 ~ ("^" n "-[0-9]+[.][0-9]+[.][0-9]+-" p "[.]tar[.]gz$") {print $1, $2; count++}
        END {exit count != 1}
    ' "$work/SHA256SUMS") || fail "expected one archive for $platform in SHA256SUMS"
    want=${entry%% *}
    archive=${entry#* }
    if [ -n "$version" ] && [ "$archive" != "$name-$version-$platform.tar.gz" ]; then
        fail "expected version $version, got $archive"
    fi
    echo "Downloading $archive"
    download "$archive"
    if command -v sha256sum >/dev/null; then
        got=$(sha256sum < "$work/$archive")
    else
        got=$(shasum -a 256 < "$work/$archive")
    fi
    [ "${got%% *}" = "$want" ] || fail "SHA-256 mismatch for $archive"
    dir=${archive%.tar.gz}
    tar xzf "$work/$archive" -C "$work" "$dir/$name" "$dir/LICENSE" "$dir/NOTICES"
    for file in "$name" LICENSE NOTICES; do
        path=$work/$dir/$file
        [ -f "$path" ] && [ -s "$path" ] && [ ! -L "$path" ] || fail "invalid $file in archive"
    done
    [ -x "$work/$dir/$name" ] || fail "$name is not executable"
    mkdir -p "$licenses"
    mv -f "$work/$dir/LICENSE" "$work/$dir/NOTICES" "$licenses/"
    mv -f "$work/$dir/$name" "$bin/$name"
    echo "Installed $bin/$name"
    case ":$PATH:" in
        *":$bin:"*) ;;
        *) echo "$bin isn't on your PATH. Add it to your shell profile: export PATH=\"$bin:\$PATH\"" ;;
    esac
}

main
