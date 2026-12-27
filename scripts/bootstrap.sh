#!/usr/bin/env bash
# Fetch SDK submodules and dev tools. Safe to re-run.
set -euo pipefail
cd "$(dirname "$0")/.."

git submodule update --init
# The VST3 SDK's own submodules include vstgui, docs and tutorials we never
# build; fetch only what clap-wrapper and the validator need.
git -C libs/vst3sdk submodule update --init --depth 1 base pluginterfaces public.sdk cmake

# Our fixes to submodules, until they are upstream. Each patch is applied
# once, in order. A later patch can change lines an earlier one added, so
# only the newest patch that reverses cleanly says how far a module is
# patched: it and every patch before it are in place.
for dir in patches/*/; do
    module="libs/$(basename "$dir")"
    patches=("$dir"*.patch)
    [[ -e "${patches[0]}" ]] || continue
    applied=0
    for ((i = ${#patches[@]}; i > 0; i--)); do
        if git -C "$module" apply --reverse --check "$PWD/${patches[i-1]}" 2>/dev/null; then
            applied=$i
            break
        fi
    done
    for ((i = 0; i < ${#patches[@]}; i++)); do
        if ((i < applied)); then
            echo "already applied: ${patches[i]}"
        else
            git -C "$module" apply "$PWD/${patches[i]}"
            echo "applied: ${patches[i]}"
        fi
    done
done

# The validator below is the Mac's.
[[ "$(uname)" == Darwin ]] || exit 0

CLAP_VALIDATOR_VERSION=0.4.1
CLAP_VALIDATOR_ASSET=clap-validator-0.4.1-127-g152b982-macos-universal.zip
if [[ ! -x tools/clap-validator ]]; then
    mkdir -p tools
    tmp=$(mktemp -d)
    curl -fsSL -o "$tmp/cv.zip" \
        "https://github.com/free-audio/clap-validator/releases/download/${CLAP_VALIDATOR_VERSION}/${CLAP_VALIDATOR_ASSET}"
    # The zip wraps a tarball that holds binaries/clap-validator.
    unzip -q "$tmp/cv.zip" -d "$tmp/cv"
    tar xzf "$tmp"/cv/*.tar.gz -C "$tmp/cv"
    cp "$tmp/cv/binaries/clap-validator" tools/clap-validator
    chmod +x tools/clap-validator
    xattr -d com.apple.quarantine tools/clap-validator 2>/dev/null || true
    rm -rf "$tmp"
fi
tools/clap-validator --version
