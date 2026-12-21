#!/bin/bash
# Запускає Cyber Launcher на macOS (подвійний клік у Finder).
cd "$(dirname "$0")" || exit 1

APP=""
for candidate in "CyberLauncher.app" "build/CyberLauncher.app"; do
    if [ -d "$candidate" ]; then APP="$candidate"; break; fi
done

if [ -z "$APP" ]; then
    echo "Cyber Launcher ще не зібраний."
    echo
    echo "Завантажте образ для свого Mac з GitHub Actions або Releases."
    echo "Для Intel виберіть CyberLauncher-macos-intel.dmg, для Apple Silicon — CyberLauncher-macos-arm64.dmg."
    echo "Відкрийте образ, перетягніть CyberLauncher до Applications і запустіть звідти."
    echo "Або зберіть самі за інструкцією в README.md."
    echo
    read -r -p "Натисніть Enter, щоб закрити..."
    exit 1
fi

open "$APP"
