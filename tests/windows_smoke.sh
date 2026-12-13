#!/usr/bin/env bash
# Run from Linux with a Win64 binary and a generated fix_branch.gb.
set -euo pipefail
exe=$(realpath "${1:?deepeel.exe}")
fixture=$(realpath "${2:?fix_branch.gb}")
runtime=$(realpath "$(dirname "$0")/../../m0boy/targets/common/runtime")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
export WINEDEBUG=-all SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy M0BOY_NO_DOWNLOAD=1
mkdir 'jeu été' snaps
cp "$fixture" 'jeu été/test jeu.gb'
cat >worker.c <<'C'
#include "m0_train.h"
int main(void) {
    const char *path = getenv("DEEPEEL_REF_PIPE");
    if (path) {
        const unsigned char frame[] = {'D','R','P','1',1,0,0,0,9,0,0,0,1,0,1,'a',1,0,0,0,10};
        FILE *f = fopen(path, "wb");
        if (!f) return 1;
        fwrite(frame, 1, sizeof frame, f);
        return fclose(f);
    }
    fprintf(stderr, "worker diagnostic\n");
    if (m0_scout_fd() < 0) return 1;
    m0_scout_send('H', "header\n", 7, "", 0);
    m0_scout_send('C', "record\n", 7, "", 0);
    m0_scout_send('S', "\n\032", 2, "", 0);
    return 0;
}
C
x86_64-w64-mingw32-gcc -static -I"$runtime" worker.c -o worker.exe
run() { timeout 50 wine "$exe" "$@"; }
run desync ingest dummy out.dsy --timeout 5 -- worker.exe
test -s out.dsy
touch states
run scout-run worker.exe states snaps screen report 2 1
grep -q record report
printf '\n\032' | cmp - snaps/d1-0-0.state
run explore 'jeu été\test jeu.gb' --time-limit 2 --cov 'jeu été\rapport.cov'
test -s 'jeu été/rapport.cov'
if [[ ${CAMPAIGN:-0} == 1 ]]; then
    timeout 240 wine "$exe" 'jeu été\test jeu.gb' --time 2 --out 'jeu été\campagne' --no-dasm 2>&1 | tee campaign.log
    if grep -Eq '(incomplete static inference|static inference failed)' campaign.log; then exit 1; fi
    test -s 'jeu été/campagne/build/test jeu-pc-release.tar.gz'
fi
