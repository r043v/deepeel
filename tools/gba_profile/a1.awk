# Summarize the stderr counters from the instrumented M1 project.
$1 == "A1" {
    if ($2 == "memory") {
        reads += $4
        writes += $5
        if ($4 + $5) print
        next
    }
    key = $2
    if (key != "steps" && key != "attempt" && key != "accepted")
        key = key " " $3
    sites[key]++
    active[key] += ($NF > 0)
    total[key] += $NF
    if ($2 == "attempt" || $2 == "accepted") {
        weighted[$2] += $5 * $NF
        refused[$3] += ($2 == "attempt" ? $NF : -$NF)
    }
}
END {
    print "memory", reads, writes
    for (key in total) print key, sites[key], active[key], total[key]
    for (key in weighted) print "steps", key, weighted[key]
    for (pc in refused) {
        failures += refused[pc]
        affected += (refused[pc] > 0)
    }
    print "refused", affected, failures
    rejected = total["reject attention"] + total["reject full"] + total["reject lead"] + total["reject deadline"] + total["reject mgba"]
    leaves = total["leave irq"] + total["leave halt"] + total["leave vblank"]
    if (failures != rejected || total["exit leave"] != leaves || total["steps"] != 22670535 || total["dispatch missing"] != total["dispatch bios"] || total["exit miss"]) exit 1
}
