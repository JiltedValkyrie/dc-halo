"""Nav training rows for a Halo 2 arena (#563): what the simulated bot walks found, kept as a
file the nav bake reads.

DEPARTURE (bots: OpenCE has no bots). PC side only. tools/assets/mp_simwalk.py walks bodies over
the arena's baked graph and writes, under assets_build/simwalk/<arena>/:
  links.tsv     node pairs bodies walked where the graph has no link
  refused.tsv   route links bodies blocked on (2 s with no progress, the bot brain's BLOCKED), and
                how often bodies walked each one to its end
Those name nodes by index, and an index changes whenever the bake changes, so this tool turns them
into rows keyed by node POSITION in tools/assets/data/nav_train/<arena>.tsv:
  add   a b walkers   a WALK or DROP move at least MIN_WALKERS separate lives made where the graph
                      has no link (JUMP moves are left out: the bot has no jump)
  drop  a b bodies    a baked WALK, crouch or DROP link at least MIN_BODIES separate bodies blocked
                      on, and blocked on at least as often as it was walked to its end
  move  a b 0         by hand: the node at a moves to the floor point b and is linked again
  node  p p 0         by hand: a new node at the floor point p, linked to the nodes near it
                      (the trainer never writes these two; a rerun keeps them)
a and b are "x y z" node positions; a pair of nodes at one position is left out (a row could not
tell them apart). mp_nav_bake.py applies the rows after its own passes (apply_training), the
move and node rows first: an add only when the link is one its flood would make, a drop only when
b can still be reached from a without that link. No file: the bake is unchanged.
ROUNDS: a later simulated walk runs over the trained graph, so its rows are merged into the file,
never written over it. An earlier row stays, a new row is added, and a new row that says the
opposite of an earlier one for the same pair (an added link the bodies now block on, a dropped
link they now walk) takes both out. `--fresh` starts the file over from this walk alone: only
right after a walk over an untrained graph.
Run: python tools/assets/mp_nav_train.py --arena <h2> [--build <assets_build>] [--fresh]
     (after mp_simwalk.py --map <host> --arena <h2>)"""
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import mp_nav_bake as nb  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TRAIN_DIR = ROOT / "tools" / "assets" / "data" / "nav_train"
MIN_WALKERS = 2   # separate lives that walked a missing link before it is added
MIN_BODIES = 3    # separate bodies blocked on a link before it is dropped
ADD_KINDS = ("WALK", "DROP")
DROP_KINDS = ("WALK", "CROUCH", "DROP")


def position(p):
    return f"{p[0]:.4f} {p[1]:.4f} {p[2]:.4f}"


def read_tsv(path):
    if not path.is_file():
        return []
    return [line.split("\t") for line in path.read_text(encoding="utf-8").splitlines() if line]


def linked(out, a, b):
    return any(to == b for to, _kind, _cost in out[a])


def usable_pair(nodes, a, b):
    """Both indices name nodes, and nodes at two different positions."""
    return a != b and max(a, b) < len(nodes) and position(nodes[a]) != position(nodes[b])


def add_rows(nodes, out, links):
    rows = []
    for a, b, kind, _walks, walkers, *_ in links:
        a, b, walkers = int(a), int(b), int(walkers)
        if kind not in ADD_KINDS or walkers < MIN_WALKERS:
            continue
        if not usable_pair(nodes, a, b) or linked(out, a, b):
            continue
        rows.append(("add", position(nodes[a]), position(nodes[b]), walkers))
    return rows


def drop_rows(nodes, out, refused):
    rows = []
    for a, b, kind, refusals, bodies, passes, *_ in refused:
        a, b = int(a), int(b)
        refusals, bodies, passes = int(refusals), int(bodies), int(passes)
        if kind not in DROP_KINDS or bodies < MIN_BODIES or refusals < passes:
            continue
        if not usable_pair(nodes, a, b) or not linked(out, a, b):
            continue
        rows.append(("drop", position(nodes[a]), position(nodes[b]), bodies))
    return rows


def training_rows(nav_path, simwalk_dir):
    """[(op, a, b, count)] from one simwalk run over the nav file it walked."""
    for name in ("links.tsv", "refused.tsv"):
        path = Path(simwalk_dir) / name
        if not path.is_file():
            raise SystemExit(f"mp_nav_train: {path} missing (run mp_simwalk.py first)")
    nodes, out = nb.unpack(Path(nav_path).read_bytes())
    links = read_tsv(Path(simwalk_dir) / "links.tsv")
    refused = read_tsv(Path(simwalk_dir) / "refused.tsv")
    return add_rows(nodes, out, links) + drop_rows(nodes, out, refused)


def read_rows(path):
    """The rows of an existing training file, [(op, a, b, count)]; none when there is no file."""
    rows = []
    for fields in read_tsv(path):
        if fields[0].startswith("#"):
            continue
        op, a, b, n = fields
        rows.append((op, a, b, int(n)))
    return rows


def merge_rows(old, new):
    """(rows, cancelled): the old rows, then the new ones for pairs not seen yet. A new row whose op
    is the opposite of the old row's for the same pair takes both out."""
    rows = {(a, b): (op, n) for op, a, b, n in old}
    cancelled = 0
    for op, a, b, n in new:
        had = rows.get((a, b))
        if had is None:
            rows[(a, b)] = (op, n)
        elif had[0] != op:
            rows.pop((a, b))
            cancelled += 1
    return [(op, a, b, n) for (a, b), (op, n) in rows.items()], cancelled


def write_rows(path, arena, rows):
    head = (f"# {arena}: nav training rows (tools/assets/mp_nav_train.py, read by mp_nav_bake.py)\n"
            "# op\ta x y z\tb x y z\tcount\n")
    body = "".join(f"{op}\t{a}\t{b}\t{n}\n" for op, a, b, n in rows)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(head + body, encoding="utf-8", newline="\n")


def main(argv):
    if "--arena" not in argv:
        print(__doc__)
        return 2
    import mp_maps
    arena = argv[argv.index("--arena") + 1]
    host = mp_maps.MP_H2_HOSTED[arena]
    build = ROOT / "assets_build"
    if "--build" in argv:
        build = Path(argv[argv.index("--build") + 1])
    simwalk = build / "simwalk" / arena
    nav = nb.map_paths(host, root=build, arena=arena)[2]
    out = TRAIN_DIR / f"{arena}.tsv"
    old = [] if "--fresh" in argv else read_rows(out)
    rows, cancelled = merge_rows(old, training_rows(nav, simwalk))
    write_rows(out, arena, rows)
    adds = sum(1 for r in rows if r[0] == "add")
    drops = len(rows) - adds
    print(f"mp_nav_train: {arena}: {adds} add, {drops} drop rows, {cancelled} cancelled -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
