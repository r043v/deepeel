# Check the M1 trace, including the actual sampling time inside the bus.
function check(ok) { if (!ok) { print "unexpected event", NR, $0; failed=1; exit 1 } }
$1=="L" {
    check(!phase && $3=="0d000000" && $4=="030022f4" && $5==1 && $6==1 && !$7 && $8==1)
    if (previous) {
        check(ready==$9)
        if ($2-previous!=32) irregular++
    }
    start=$2; ready=$9; phase=1; loads++
}
$1=="E" && phase {
    check(phase==1 && !$3 && $4==1 && $5==ready)
    sample=$2; phase=2
}
$1=="R" {
    check(phase==2 && $2==sample && $3==(sample>=ready))
    if ($3) {
        if (start<ready) crossed++
        previous=phase=0; exits++
    } else phase=3
}
$1=="B" { check(phase==3 && $3=="030022f4" && !$4); phase=4 }
$1=="T" { check(phase==4); previous=start; phase=0; turns++ }
END {
    if (failed) exit 1
    check(!phase && !previous && loads==658756 && turns==658560 && exits==196)
    print "loads", loads, "returns", turns, "exits", exits, "crossed", crossed+0, "irregular", irregular+0
}
