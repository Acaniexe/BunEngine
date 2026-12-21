#!/usr/bin/env bash
set -e
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1

MODE=${1:-setup}

if ! command -v dotnet >/dev/null 2>&1; then
    echo "[Bun] .NET 10 SDK not found."
    echo "        Install it from https://dotnet.microsoft.com/download/dotnet/10.0"
    exit 1
fi

# Ubuntu/Debian package names
missing=()
command -v g++ >/dev/null 2>&1 || missing+=(g++)
[ -f /usr/include/X11/Xlib.h ] || missing+=(libx11-dev)
if [ ${#missing[@]} -gt 0 ]; then
    echo "[Bun] Missing packages: ${missing[*]}"
    echo "        sudo apt install ${missing[*]}"
    exit 1
fi

OS="$(uname -s)"
ARCH="$(uname -m)"
if [ "$OS" = "Darwin" ]; then
    RID=$( [ "$ARCH" = "arm64" ] && echo "osx-arm64" || echo "osx-x64" )
else
    RID=$( [ "$ARCH" = "aarch64" ] && echo "linux-arm64" || echo "linux-x64" )
fi

TOOL="./Build/bin/${RID}/BunBuildTool"
if [ ! -f "%TOOL" ]; then
    echo "[Bun] Building build tool..."
    dotnet publish ./Build/BunBuildTool.csproj -c Release -r "$RID" --self-contained \
        -p:PublishSingleFile=true -p:InvariantGlobalization=true -v q --nologo \
        -o "./Build/bin/${RID}"
    chmod +x "$TOOL"
else
    echo "[Bun] Build tool already exists. Skipping build."
fi

"$TOOL" "$MODE"