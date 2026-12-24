#!/usr/bin/env bash
# Run the course's QEMU-backed grade once with each selected policy.
set -euo pipefail
src="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d "$HOME/lab6-grade-XXXXXX")"
cp -a "$src/." "$work/"
cd "$work"
mkdir -p evidence
failed=0
trap 'mkdir -p "$src/evidence"; cp -a evidence/. "$src/evidence/"; printf "\nLogs copied to: %s/evidence\n" "$src"' EXIT
{ riscv64-unknown-elf-gcc --version; qemu-system-riscv64 --version; } > evidence/environment.txt 2>&1

for policy in rr stride; do
    echo "===== $policy grade ====="
    make clean > "evidence/$policy-clean.txt" 2>&1
    rc=0
    timeout 300s make "SCHED=$policy" grade > "evidence/$policy-grade.txt" 2>&1 || rc=$?
    cat "evidence/$policy-grade.txt"
    if [[ "$rc" != 0 ]] || ! grep -Fq 'Total Score: 60/60' "evidence/$policy-grade.txt"; then
        echo "FAILED: $policy course grade (exit=$rc)"
        failed=1
    fi
done

echo 'The course grade runs QEMU internally and checks both scheduler implementations.'
echo 'The standalone make qemu target is interactive and is not treated as a terminating test.'
echo 'The grade checks priority output, not the numerical 1:2:3:4:5 share ratio.'
if [[ "$failed" != 0 ]]; then
    echo 'One or more course grades failed; keep the copied logs for diagnosis.'
    exit 1
fi
echo 'Both selected-policy course grades completed with 60/60.'
