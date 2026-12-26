"""Runs every test, or every random session, on all the processor's cores at once.

    python3 tests/run.py build/host/magpie-tests
    python3 tests/run.py build/host/magpie-tests steps screens:steps     only these
    python3 tests/run.py --part 2/3 build/host/magpie-tests              the second third of them
    python3 tests/run.py --walk build/host/magpie-walk
    python3 tests/run.py --walk build/host/magpie-walk strike            shorter, on one engine

The tests are in groups, and one after another on one core they took 13 minutes on GitHub. Each
group is its own program here, with its own folder to write in, so they can't get in each other's
way. It also means one that crashes doesn't hide what the rest would have said.

The slowest go first. Left until last, one of those would run on its own while the other cores wait.
"""
import os
import re
import resource
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

SLOW = ["presets", "effects_rework", "export", "button_pass", "arp", "screens:"]  # only the order depends on this
ENGINES = ["strike", "lattice", "wavetable", "swarm", "sampler", "stretch", "looper", "stream"]
LONGEST = 900  # seconds. Something has hung


def run(command: list[str]) -> tuple[list[str], int, str, float]:
    start = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="magpie-test-") as own:
        card = os.path.join(own, "card")
        os.mkdir(card)
        env = {**os.environ, "TMPDIR": own, "MAGPIE_ROOT": card}  # its own card too, or one group reads the settings another just saved
        try:
            r = subprocess.run(command, env=env, capture_output=True, text=True, errors="replace", timeout=LONGEST)
            return command, r.returncode, r.stdout + (r.stderr if r.returncode else ""), time.monotonic() - start
        except subprocess.TimeoutExpired:
            return command, 1, f"still going after {LONGEST} seconds", LONGEST


def main() -> int:
    args = sys.argv[1:]
    part, parts = 1, 1
    if args[0] == "--part":
        part, parts = map(int, args[1].split("/"))
        args = args[2:]
    # The tests keep whole engines on the stack, and the memory checks make each one bigger
    want, (_, most) = 256 << 20, resource.getrlimit(resource.RLIMIT_STACK)
    resource.setrlimit(resource.RLIMIT_STACK, (want if most == resource.RLIM_INFINITY else min(want, most), most))
    walk = args[0] == "--walk"
    program, *only = args[1:] if walk else args
    if walk:
        jobs = [[program, engine, "20000", how] for engine in only for how in ("shaky", "hands")] if only else [[program, engine, "30000", *how] for engine in ENGINES for how in ([], ["shaky"], ["hands"])]
    else:
        names = subprocess.run([program, "--list"], capture_output=True, text=True, check=True).stdout.split()
        if only:  # "screens" is every piece of it, and "screens:steps" is that screen on every engine
            unknown = [o for o in only if not any(n == o or re.match(re.escape(o) + "[:/]", n) for n in names)]
            if unknown:
                print("no test called", ", ".join(unknown))
                return 1
            names = [n for n in names if any(n == o or re.match(re.escape(o) + "[:/]", n) for o in only)]
        rank = lambda n: next((i for i, s in enumerate(SLOW) if n.startswith(s)), len(SLOW))
        jobs = [[program, n] for n in sorted(names, key=rank)][part - 1::parts]  # every third one, so the slow ones are shared out
    if not jobs:
        print("nothing to run")
        return 0 if parts > 1 else 1
    start, checks, failed, times = time.monotonic(), 0, 0, []
    cores = os.cpu_count() or 2
    with ThreadPoolExecutor(cores) as pool:
        for done in as_completed([pool.submit(run, j) for j in jobs]):
            command, code, said, took = done.result()
            name = " ".join(command[1:])
            times.append((took, name))
            counts = re.findall(r"^(\d+) passed, \d+ failed$", said, re.M)
            checks += sum(map(int, counts))
            if code or not (walk or counts):  # no count: it stopped before the end
                failed += 1
                print(f"FAILED: {name}\n{said[-6000:]}\n", flush=True)
    print("slowest:", ", ".join(f"{n} {t:.0f}s" for t, n in sorted(times, reverse=True)[:5]))
    what = "random sessions" if walk else f"groups, {checks} checks"
    print(f"{len(jobs)} {what}, {failed} failed, in {time.monotonic() - start:.0f}s on {cores} cores")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
