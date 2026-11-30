#!/bin/zsh
# Downloads HomeSpan 2.1.8 into third_party/ and applies this project's small patch.
set -e
root="${0:A:h:h}"
dir="$root/third_party/HomeSpan"
[[ -e "$dir" ]] && { echo "$dir already exists. Delete it to set up again."; exit 1 }
git clone --quiet --depth 1 --branch 2.1.8 https://github.com/HomeSpan/HomeSpan "$dir"
patch -d "$dir" -p1 < "$root/patches/homespan-2.1.8-shared-secret.patch"
echo "HomeSpan is ready."
