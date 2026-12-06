#!/usr/bin/env bash
set -euo pipefail
src="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "$HOME/lab5-review-XXXXXX")"
cp -a "$src/." "$work/"
cd "$work"
mkdir -p evidence
dest="$src/evidence"
trap 'mkdir -p "$dest"; cp -a evidence/. "$dest/"; printf "\n工作副本: %s\n日志: %s\n" "$work" "$dest"' EXIT
{ riscv64-unknown-elf-gcc --version; qemu-system-riscv64 --version; } > evidence/environment.txt
make clean
make build-hello 2>&1 | tee evidence/build.txt
set +e
timeout 20s make qemu > evidence/hello.txt 2>&1
rc=$?
set -e
cat evidence/hello.txt
if [ "$rc" -ne 0 ] && [ "$rc" -ne 124 ]; then exit "$rc"; fi
make grade 2>&1 | tee evidence/grade.txt
for prog in forktree waitkill; do
    make build-"$prog" > "evidence/build-$prog.txt" 2>&1
    set +e
    timeout 20s make qemu > "evidence/$prog.txt" 2>&1
    rc=$?
    set -e
    if [ "$rc" -ne 0 ] && [ "$rc" -ne 124 ]; then cat "evidence/$prog.txt"; exit "$rc"; fi
done
printf '\n请检查 grade.txt 总分及各运行日志。timeout 仅负责停止常驻内核，不代表测试通过。\n'
