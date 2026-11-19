#!/usr/bin/env bash
# F-PR-WINDOW (#443): read-only scan of compiled SH4 objects for a PR-sensitive FPU op inside GCC's double-precision window.
# GCC opens FPSCR.PR = 1 around an unsigned <-> float (and int64) conversion (sts fpscr / xor 0x80000 / lds fpscr ... lds fpscr); FSRRA, FSCA, FIPR, FTRV, FMAC are single
# precision only, so one scheduled between the two writes is undefined on real hardware (an emulator and the host forgive it). Hit = two consecutive `lds ..,fpscr` of one function with a
# double op (fcnvds / fcnvsd / an op on a dr register) and one such op between them. Fix: convert through a signed int. Needs sh-elf-objdump on PATH (the KOS environment).
# usage: tools/pr_window_scan.sh <objects...>   prints "object function [op]" per hit, 0 hits = clean
set -eu
for o in "$@"; do
    sh-elf-objdump -d "$o" 2>/dev/null | awk -v F="$(basename "$o")" '
        function flush(   i, a, dbl, bad, k, s) {
            a = 0
            for (i = 1; i <= n; i++) if (lds[i]) {
                if (a && i - a <= 40) {
                    dbl = 0; bad = ""
                    for (k = a + 1; k < i; k++) {
                        if (txt[k] ~ /\tfcnv(ds|sd)\t|\t(float|ftrc)\t.*dr[0-9]|dr[0-9]+,fpul/) dbl = 1
                        if (txt[k] ~ /\t(fsrra|fsca|fipr|ftrv|fmac)\t/) { s = txt[k]; sub(/^.*\t([0-9a-f][0-9a-f] ){2}[ \t]*/, "", s); bad = bad " [" s "]" }
                    }
                    if (dbl && bad != "") printf "%s %s%s\n", F, fn, bad
                    a = 0
                } else a = i
            }
            n = 0
        }
        /^[0-9a-f]+ <.*>:$/ { flush(); fn = $2; gsub(/[<>:]/, "", fn); next }
        /^ *[0-9a-f]+:\t/ { n++; txt[n] = $0; lds[n] = ($0 ~ /\tlds(\.l)?\t.*fpscr/) ? 1 : 0 }
        END { flush() }
    '
done
