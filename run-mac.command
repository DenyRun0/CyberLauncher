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
    echo "Завантажте архів для свого Mac зі сторінки Releases на GitHub."
    echo "Для Intel виберіть CyberLauncher-macos-intel.zip, для Apple Silicon — CyberLauncher-macos-arm64.zip."
    echo "Розпакуйте і запустіть цей файл знову."
    echo "Або зберіть самі за інструкцією в README.md."
    echo
    read -r -p "Натисніть Enter, щоб закрити..."
    exit 1
fi

open "$APP"
