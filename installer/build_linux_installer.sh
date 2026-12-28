#!/bin/sh
# Builds a self-extracting, 100% portable Linux installer (.sh) using only
# POSIX sh, tar, gzip, and base64. Works on Linux Mint / Ubuntu (x86_64 & i686)
# with ZERO root access, ZERO ~/.config, ZERO ~/.local/share, ZERO /usr/lib writes.
#
# Usage:
#   ./build_linux_installer.sh --arch x86_64 --payload ./payload --out ./SpectralSuite_Portable_Setup_linux_x86_64.sh

set -eu

ARCH=""
PAYLOAD_DIR=""
OUT_FILE=""

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)    ARCH="${2:-}"; shift 2 ;;
        --payload) PAYLOAD_DIR="${2:-}"; shift 2 ;;
        --out)     OUT_FILE="${2:-}"; shift 2 ;;
        -h|--help)
            echo "Usage: $0 --arch <x86_64|i686> --payload <dir> --out <output.sh>"
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            exit 1
            ;;
    esac
done

if [ -z "$ARCH" ] || [ -z "$PAYLOAD_DIR" ] || [ -z "$OUT_FILE" ]; then
    echo "Error: --arch, --payload, and --out are required." >&2
    exit 1
fi

if [ ! -d "$PAYLOAD_DIR" ]; then
    echo "Error: payload directory not found: $PAYLOAD_DIR" >&2
    exit 1
fi

if [ ! -d "$PAYLOAD_DIR/SpectralQ4.vst3" ] || [ ! -d "$PAYLOAD_DIR/PitchCraft.vst3" ]; then
    echo "Error: payload must contain both SpectralQ4.vst3 and PitchCraft.vst3 directories." >&2
    exit 1
fi

OUT_DIR="$(dirname "$OUT_FILE")"
mkdir -p "$OUT_DIR"

TMP_TGZ="$(mktemp "${TMPDIR:-/tmp}/spectralsuite_payload.XXXXXX")"
trap 'rm -f "$TMP_TGZ"' EXIT HUP INT TERM

tar -C "$PAYLOAD_DIR" -czf "$TMP_TGZ" .

cat > "$OUT_FILE" <<EOF
#!/bin/sh
# SpectralSuite Portable Self-Extracting Installer (Linux ${ARCH})
# Installs SpectralQ4.vst3, PitchCraft.vst3, SpectralQ4_Data/, PitchCraft_Data/
# strictly into a user-chosen folder. ZERO root, ZERO ~/.config, ZERO /usr/lib.

set -eu

TARGET_ARCH="${ARCH}"
SCRIPT_DIR="\$(CDPATH= cd -- "\$(dirname -- "\$0")" && pwd)"
DEFAULT_DIR="\${SCRIPT_DIR}/SpectralSuite_Portable_linux_\${TARGET_ARCH}"
INSTALL_DIR=""
NON_INTERACTIVE=0

while [ \$# -gt 0 ]; do
    case "\$1" in
        --dir|-d)
            INSTALL_DIR="\${2:-}"
            NON_INTERACTIVE=1
            shift 2
            ;;
        --yes|-y)
            NON_INTERACTIVE=1
            shift
            ;;
        -h|--help)
            echo "SpectralSuite Portable Installer (Linux \${TARGET_ARCH})"
            echo "Usage: \$0 [--dir <destination_folder>] [--yes]"
            echo "Default folder: \${DEFAULT_DIR}"
            echo "No root rights, no ~/.config, no /usr/lib writes."
            exit 0
            ;;
        *)
            echo "Unknown option: \$1" >&2
            exit 1
            ;;
    esac
done

if [ -z "\$INSTALL_DIR" ]; then
    if [ "\$NON_INTERACTIVE" -eq 1 ]; then
        INSTALL_DIR="\$DEFAULT_DIR"
    else
        echo "=== SpectralSuite Portable (SpectralQ4 + PitchCraft) [linux-\${TARGET_ARCH}] ==="
        echo "Плагины будут распакованы ТОЛЬКО в выбранную вами папку (без ~/.config, ~/.local/share и /usr/lib)."
        printf "Папка установки [%s]: " "\$DEFAULT_DIR"
        if read -r USER_DIR && [ -n "\$USER_DIR" ]; then
            INSTALL_DIR="\$USER_DIR"
        else
            INSTALL_DIR="\$DEFAULT_DIR"
        fi
    fi
fi

# Expand leading ~/ safely
case "\$INSTALL_DIR" in
    "~"|"~/"*)
        INSTALL_DIR="\${HOME}\${INSTALL_DIR#"~"}"
        ;;
esac

mkdir -p "\$INSTALL_DIR"

echo "Extracting payload to: \$INSTALL_DIR"
PAYLOAD_MARKER=\$(awk '/^__SPECTRALSUITE_PAYLOAD_BEGIN__\$/ { print NR + 1; exit 0; }' "\$0")
tail -n +"$((1))" "\$0" >/dev/null # marker sanity
tail -n +"\$PAYLOAD_MARKER" "\$0" | base64 -d | tar -C "\$INSTALL_DIR" -xzf -

# Ensure portable data folders exist strictly beside the plugin bundles
mkdir -p "\$INSTALL_DIR/SpectralQ4_Data/Presets" "\$INSTALL_DIR/SpectralQ4_Data/Cache"
mkdir -p "\$INSTALL_DIR/PitchCraft_Data/Presets" "\$INSTALL_DIR/PitchCraft_Data/Cache"

echo ""
echo "[OK] Готово! Распаковано в: \$INSTALL_DIR"
echo "  - \$INSTALL_DIR/SpectralQ4.vst3  (данные: \$INSTALL_DIR/SpectralQ4_Data/)"
echo "  - \$INSTALL_DIR/PitchCraft.vst3  (данные: \$INSTALL_DIR/PitchCraft_Data/)"
echo "Добавьте '\$INSTALL_DIR' в пути VST3 вашей DAW (например, REAPER -> Preferences -> Plug-ins -> VST)."
exit 0

__SPECTRALSUITE_PAYLOAD_BEGIN__
EOF

base64 "$TMP_TGZ" >> "$OUT_FILE"
chmod +x "$OUT_FILE"
echo "[OK] Built portable Linux installer: $OUT_FILE"
