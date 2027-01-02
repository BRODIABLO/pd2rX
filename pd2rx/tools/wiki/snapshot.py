"""The tables and the builder of another commit, unpacked into a folder of their own."""

import io
import subprocess
import tarfile

# All the builder reads; a path missing here makes every section built from it "differ" from the base.
# The Warlock sheet: its topic builds pages only where it can cut their icons.
PATHS = ("files/data/global/excel", "files/data/local/lng/strings", "files/data/hd/global/ui/spells/warlock",
         "files/data/hd/global/excel/desecratedzones.json", "plugin/core-rules/item/alt_skins.cpp",
         "pd2rx/tools", "pd2rx/wiki")


def unpack(repo, ref, folder):
    """Write what the wiki builder reads, as committed at `ref`, into `folder`."""
    def git(*args):
        return subprocess.run(["git", "-C", str(repo), *args], capture_output=True)

    present = git("ls-tree", "-z", "--name-only", ref, "--", *PATHS).stdout.decode("utf-8").split("\0")[:-1]
    if present and git("config", "--get-regexp", r"^remote\..*\.promisor$").stdout:
        # a clone without old files (CI): a diff fetches what it compares in one request, archive asks file by file
        git("diff", "--shortstat", "--no-renames", ref, "HEAD", "--", *present)
    # without --worktree-attributes Git looks up every file of the commit, and such a clone would fetch them all
    packed = git("archive", "--worktree-attributes", "--format=tar", ref, "--", *present)
    if packed.returncode or not present:
        raise SystemExit(f"wiki: cannot read the tables of {ref}: {packed.stderr.decode('utf-8', 'replace').strip()}; "
                         "fetch it and run again")
    with tarfile.open(fileobj=io.BytesIO(packed.stdout)) as tar:
        tar.extractall(folder, filter="data")
    return folder
