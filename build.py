#!/usr/bin/env python3
"""Build utility.pack from utility/ with open-field's own tools, at the commit open-field.json names.

  python3 -I build.py --open-field ../open-field --out <a new folder> [--remake] [--update]

What it does:
  1. Takes open-field's tree at the commit open-field.json names (git archive of a checkout that has it) into
     <out>/work, so the pack is built with the same tools, linker scripts and card header every time.
  2. Links <out>/work/open-xy to the open-xy folder that holds the Blackfin toolchain (local/toolchain/bin) and
     tooling/formats.py: --open-xy, else <open-field>/open-xy, else ~/open-xy.
  3. Copies utility/ into the work tree. With --remake, or when one is missing, makes utility/utility_pictures.s and
     utility/utility_card.s from utility/recipe.json (tools/pack_build.py pictures and card), and keeps them here too.
  4. Builds the pack (tools/pack_build.py build3, with open-field's profiles/op1f-1.7.3.json) and holds it to built.json:
     "the same", "DIFFERS", or with --update "updated" (utility.pack and built.json written anew).

The build log is <out>/build.log. Nothing of the firmware is read or written here.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import io

ROOT = os.path.dirname(os.path.abspath(__file__))
DIR = "utility"
FILE = "utility.pack"
RECIPE = DIR + "/recipe.json"
PROFILE = "profiles/op1f-1.7.3.json"     # utility changes no place of the firmware: open-field's own profile
MADE = ((DIR + "/utility_pictures.s", "pictures"), (DIR + "/utility_card.s", "card"))
NAMED = os.path.join(ROOT, "open-field.json")
KEPT = os.path.join(ROOT, "built.json")


class Problem(Exception):
    pass


def read(path):
    with open(path, "rb") as f:
        return f.read()


def read_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def run(cmd, cwd, log):
    log.write("$ %s\n" % " ".join(cmd))
    log.flush()
    done = subprocess.run(cmd, cwd=cwd, stdout=log, stderr=subprocess.STDOUT)
    if done.returncode:
        raise Problem("%s failed (%d): see build.log" % (os.path.basename(cmd[2] if len(cmd) > 2 else cmd[0]), done.returncode))


def take_open_field(checkout, commit, work):
    try:
        data = subprocess.run(["git", "-C", checkout, "archive", "--format=tar", commit],
                              check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout
    except subprocess.CalledProcessError as e:
        raise Problem("open-field checkout %s has no commit %s (%s)" % (checkout, commit, e.stderr.decode().strip()))
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(work, filter="data") if hasattr(tarfile, "data_filter") else tar.extractall(work)


def find_open_xy(given, checkout):
    for there in ([given] if given else []) + [os.path.join(checkout, "open-xy"), os.path.expanduser("~/open-xy")]:
        if os.path.isdir(os.path.join(there, "local", "toolchain", "bin")) and os.path.isfile(os.path.join(there, "tooling", "formats.py")):
            return os.path.abspath(there)
    raise Problem("no open-xy with local/toolchain/bin and tooling/formats.py: pass --open-xy")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--open-field", required=True, help="a checkout of open-field that has the commit open-field.json names")
    ap.add_argument("--open-xy", help="the toolchain's folder (default: open-xy in that checkout, then ~/open-xy)")
    ap.add_argument("--out", default=os.path.join(ROOT, "out"), help="the folder to build in (new or empty)")
    ap.add_argument("--remake", action="store_true", help="make the pictures' directory and card sources again from the recipe")
    ap.add_argument("--update", action="store_true", help="keep what was built: built.json and %s written anew" % FILE)
    args = ap.parse_args(argv)
    checkout = os.path.abspath(args.open_field)
    out = os.path.abspath(args.out)
    if os.path.isdir(out) and os.listdir(out):
        print("error: %s is not empty: this tool overwrites nothing there" % out)
        return 2
    try:
        named = read_json(NAMED)
        work = os.path.join(out, "work")
        os.makedirs(work)
        take_open_field(checkout, named["commit"], work)
        os.symlink(find_open_xy(args.open_xy, checkout), os.path.join(work, "open-xy"))
        shutil.copytree(os.path.join(ROOT, DIR), os.path.join(work, DIR))
        py = [sys.executable, "-I"]
        with open(os.path.join(out, "build.log"), "w", encoding="utf-8") as log:
            for made, kind in MADE:
                if args.remake or not os.path.isfile(os.path.join(ROOT, made)):
                    run(py + ["tools/pack_build.py", kind, "--recipe", RECIPE, "--out", made + ".new"], work, log)
                    os.replace(os.path.join(work, made + ".new"), os.path.join(work, made))
                    shutil.copyfile(os.path.join(work, made), os.path.join(ROOT, made))
            run(py + ["tools/pack_build.py", "build3", "--recipe", RECIPE, "--profile", PROFILE,
                      "--out", os.path.join(out, FILE)], work, log)
        data = read(os.path.join(out, FILE))
    except (Problem, OSError, KeyError, ValueError) as problem:
        print("error: %s" % problem)
        return 2

    record = read_json(KEPT) if os.path.isfile(KEPT) else {"files": {}}
    facts = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
    top = os.path.join(ROOT, FILE)
    before = read(top) if os.path.isfile(top) else None
    if record["files"].get(FILE) == facts and before == data:
        word = "the same"
    elif args.update:
        record["files"][FILE] = facts
        with open(top, "wb") as f:
            f.write(data)
        with open(KEPT, "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(record, indent=1) + "\n")
        word = "updated"
    else:
        word = "DIFFERS"
    print("%-9s %-18s %8d bytes  %s" % (word, FILE, facts["bytes"], facts["sha256"]))
    return 1 if word == "DIFFERS" else 0


if __name__ == "__main__":
    sys.exit(main())
