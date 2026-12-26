#!/usr/bin/env python3
"""Deterministic discrete-tick comparison for FIFO, SJF, and RR."""
from collections import deque

JOBS = [("A", 0, 8), ("B", 1, 2), ("C", 2, 1), ("D", 3, 4)]
QUANTUM = 2


def run(policy):
    pending = sorted(JOBS, key=lambda j: (j[1], j[0]))
    ready = deque()
    remaining = {name: burst for name, _, burst in JOBS}
    first, done, t = {}, {}, 0

    def admit():
        nonlocal pending
        while pending and pending[0][1] <= t:
            ready.append(pending.pop(0))

    while pending or ready:
        admit()
        if not ready:
            t = pending[0][1]
            continue
        if policy == "SJF":
            chosen = min(ready, key=lambda j: (j[2], j[1], j[0]))
            ready.remove(chosen)
        else:
            chosen = ready.popleft()
        name, arrival, _ = chosen
        first.setdefault(name, t)
        duration = remaining[name] if policy != "RR" else min(QUANTUM, remaining[name])
        t += duration
        remaining[name] -= duration
        admit()
        if remaining[name] == 0:
            done[name] = t
        else:
            ready.append(chosen)

    response = [first[n] - a for n, a, _ in JOBS]
    turnaround = [done[n] - a for n, a, _ in JOBS]
    waiting = [turnaround[i] - JOBS[i][2] for i in range(len(JOBS))]
    return tuple(round(sum(xs) / len(xs), 2) for xs in (response, waiting, turnaround))


if __name__ == "__main__":
    print("workload: A(0,8), B(1,2), C(2,1), D(3,4); RR quantum=2 ticks")
    print("policy  avg_response  avg_wait  avg_turnaround")
    for name in ("FIFO", "SJF", "RR"):
        response, waiting, turnaround = run(name)
        print(f"{name:<6}  {response:>12.2f}  {waiting:>8.2f}  {turnaround:>14.2f}")
