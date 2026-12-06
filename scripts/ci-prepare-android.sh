#!/usr/bin/env bash
# Prepares a GitHub-hosted ubuntu-24.04 runner for scripts/build-android-aar.py:
# frees disk space and installs the pinned Android SDK packages.
set -euo pipefail

echo "::group::free disk space"
df -h / | tail -n 1
sudo rm -rf /usr/share/dotnet /usr/share/swift /opt/ghc /usr/local/.ghcup \
    /usr/local/share/powershell /usr/local/share/chromium /opt/hostedtoolcache/CodeQL
# Older preinstalled NDKs are not used; the pinned r29 is installed below.
sudo rm -rf /usr/local/lib/android/sdk/ndk/2[0-8].* 2>/dev/null || true
df -h / | tail -n 1
echo "::endgroup::"

sdk_root=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
export ANDROID_HOME=$sdk_root
sdkmanager="$sdk_root/cmdline-tools/latest/bin/sdkmanager"
if [[ ! -x "$sdkmanager" ]]; then
    echo "sdkmanager not found at $sdkmanager" >&2
    exit 1
fi
if [[ ! -w "$sdk_root" ]]; then
    sudo chown -R "$(id -u):$(id -g)" "$sdk_root"
fi
yes | "$sdkmanager" --sdk_root="$sdk_root" --licenses > /dev/null || true
"$sdkmanager" --sdk_root="$sdk_root" --install \
    'ndk;29.0.14206865' 'cmake;4.1.2' 'platforms;android-36' 'build-tools;36.0.0'
echo "ANDROID_HOME=$sdk_root" >> "${GITHUB_ENV:-/dev/null}"
