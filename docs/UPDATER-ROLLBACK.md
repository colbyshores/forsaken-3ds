# 3DS updater: publishing a build and rolling it back

The self-updater installs a **CIA** over the running title. This is the
procedure for putting a build on the two production channels, and for
withdrawing it again if the update turns out to be broken.

Sources of truth: the archive.org item `forsaken3ds` (primary) and the
GitHub releases of `colbyshores/forsaken-3ds` (fallback). The library
pinned in `forsaken_3ds/third_party/3ds-updater` decides what to offer:

| Channel | What is compared | When it offers an update |
|---|---|---|
| archive.org (primary) | the item's top-level **`version`** metadata; artifact **identity** (size, then mtime) as the fallback | the item `version` is newer than the build's own version and the hosted artifact is not the one recorded in `updater.cfg` as installed (or refused); with no usable `version`, the hosted artifact differs from the recorded one |
| GitHub (fallback) | semantic **version** | the tag is newer than the build's own version |

archive.org is consulted first and it **short-circuits**: when it answers
with an artifact that is not newer, GitHub is never asked. GitHub is only
reached when archive.org is unreachable or has no usable artifact entry.

The archive.org `version` is what stops a same-version artifact from being
re-offered: an item `version` equal to or older than the running build is
never offered, whatever `updater.cfg` recorded (a manual FBI install that left
a stale record no longer loops into AM's same-version refusal, `0xC8E083FC`).
The record (`installed_size`, `installed_mtime`) is written only from facts:
a finished install, or AM refusing the artifact as already installed, which is
reported as up-to-date rather than a failure. It is never taken from what
archive.org happens to host, so neither publish order can hide a release. The
policy is `decide_archive` in the submodule's `src/updater_policy.h`, tested
against a captured archive.org response (`make -C tests` runs it).

The version is read only from the item's top-level `metadata` object. The
response lists `files` first, and the item torrent's entry carries
`"source":"metadata"`; 1.21.5's guard searched for the first `"metadata"`,
landed there, found no version and never engaged. Copies on 1.21.5 or
older compare identity only.

## The rule that makes rollback work

Copies on 1.21.5 or older compare *identity*, not content or version.
Re-uploading the previous bytes does **not** withdraw an update from them: the
size is the same but the mtime is newer, so they are still offered the
artifact. To withdraw an archive.org update from every copy you must **remove
the artifact from the item**, so the metadata carries no entry for it at all.
(Copies from 1.21.6 on also stop being offered it once the item `version` is
set back to the last good build.)

## The version rule that makes an update installable

AM refuses to install a CIA whose **title version** is not newer than the
one already installed. The title version comes from `RemasterVersion:` in the
RSF (`assets/forsaken.rsf.in`), which `Makefile.3ds` fills from
`forsaken_core/src/ui/product_version.h`. makerom v0.18.4 ignores its own
`-ver` option, so the RSF line is the only thing that sets it — and every
CIAs built before that line was filled in shipped with title version 0.

`make release` checks the built artifact against the header
(`tools/validate_titleid.py --version`), so a release that would be
un-installable stops the build instead of shipping.

Bump `product_version.h` for every release. The same file feeds the
updater's local version triple, so the title version and the version the
library compares against a remote tag never drift apart.

## Before anything is published

1. The owner has the new build installed by hand (FTP + FBI) and has booted
   it at least once. (Copies on 1.21.5 or older, and any check of an item
   with no usable `version`, record whatever is on archive.org at their first
   check and stay quiet, so a build published *before* that first boot is
   never offered to them. The order is: install → boot → publish.)
2. `sdmc:/3ds/forsaken/updater.cfg` shows a non-zero `installed_size` and an
   `installed_mtime`. That is the baseline the next publish is measured
   against.
3. The build came from `make -f Makefile.3ds release` — the only sanctioned
   path. It cleans first, so no stale object file can ship (the
   2026-05-07 incident), it refuses to run without the updater built in, and
   it refuses a tree whose tracked files differ from HEAD
   (`release-tree-check`). Build it in a private worktree at the release
   commit, never in the shared checkout other sessions edit (1.21.5 was built
   there).

## Publishing

```bash
# 0. the version the build carries must be newer than the installed one
grep FORSAKEN_PRODUCT_VERSION forsaken_core/src/ui/product_version.h

# 1. record the artifact's identity (never upload a file you have not hashed)
stat -c '%s bytes' build/3ds/forsaken3ds.cia
sha256sum build/3ds/forsaken3ds.cia

# 2. upload under the SAME remote name: the URL is QR-linked and bookmarked
~/miniconda3/bin/ia upload forsaken3ds build/3ds/forsaken3ds.cia \
    --remote-name=forsaken3ds.cia --retries 3 --checksum

# 3. then set the item's version metadata (version + description) to the
#    uploaded build. Copies from 1.21.6 on are offered it once the version
#    names it; nothing is recorded while the bytes are ahead of the version.
#    (Version first also works: it only costs an already-installed check for
#    a copy whose recorded artifact is stale.)
~/miniconda3/bin/ia metadata forsaken3ds --modify version:X.Y.Z

# 4. wait for the catalog, then verify the bytes that are actually served
~/miniconda3/bin/ia tasks forsaken3ds
~/miniconda3/bin/ia metadata forsaken3ds | head -40
curl -L -o /tmp/check.cia https://archive.org/download/forsaken3ds/forsaken3ds.cia
sha256sum /tmp/check.cia        # must equal the local hash

# 5. GitHub (the fallback; the tag must exist in the public repo)
gh release create vX.Y.Z build/3ds/forsaken3ds.cia \
    -R colbyshores/forsaken-3ds --target <full 40-char hash> --latest
```

The catalog flip after an upload took 5–70 minutes in past releases. Plan
the hardware cycle around it; do not re-upload because a check was early.

**Two orders matter.** First, the owner installs and boots the new build
*before* it is published: the first check on a card with no recorded baseline
records whatever is on archive.org at that moment and stays quiet, so a build
published before that first boot is never offered to anyone. Second, within
archive.org, upload the artifact before setting the `version` (step 2 before
step 3), so a copy is never sent to download the previous artifact under the
new version. Third, GitHub (step 5) is published, not left as a draft:
`releases/latest` skips drafts, so a draft leaves the fallback on the old
build.

## What the player sees

The updater never opens a menu by itself. It leaves a line at the bottom of
the top screen, in the HUD's 4x5 font and HUD colour, and Y opens the update
menu from the title's start menu:

| State | The line |
|---|---|
| checking | `CHECKING FOR UPDATES...` (still, centred) |
| an update is waiting | `UPDATE AVAILABLE - PRESS Y TO UPDATE` (scrolling) |
| up to date, failed, cancelled | nothing — the updater stays quiet |

Inside the menu: **install now**, **not now**, **retry**, **back**, **restart
now**, with the download percentage and the install state on screen. B
cancels a running download and closes the menu otherwise (the offer stays:
the line comes back and Y opens it again). "Not now" is the explicit way to
dismiss the offer for the session.


## Rolling back

Use this when the published build is broken, or when the update mechanism
itself misbehaves (a console left unusable, an install that half-applies).

```bash
# 1. GitHub first: it is the version-based path and it acts immediately.
#    Skip this step only if no release newer than the running build exists.
gh release delete vX.Y.Z -R colbyshores/forsaken-3ds --yes

# 2. archive.org: remove the artifact so the metadata carries no entry.
#    --dry-run first; it lists what would go.
~/miniconda3/bin/ia delete forsaken3ds forsaken3ds.cia --dry-run
~/miniconda3/bin/ia delete forsaken3ds forsaken3ds.cia

# 3. the deletion is asynchronous: poll until the metadata no longer
#    lists the artifact before declaring the rollback done.
until ! curl -s https://archive.org/metadata/forsaken3ds \
      | python3 -c "import json,sys; d=json.load(sys.stdin); \
          sys.exit(0 if any(f.get('name')=='forsaken3ds.cia' for f in d.get('files',[])) else 1)"; do
    sleep 20
done

# 4. put the item's version metadata back to the last good build
#    (description + "version" field), so the page matches the files.
```

**After the rollback** an installed copy checks archive.org, finds no
artifact, falls through to GitHub, and finds nothing newer than the build it
is running: the check fails quietly and the game plays on. Nobody is
offered the withdrawn build. Copies that already installed it stay on it —
that build is the one to fix next, as a higher version.

**To re-publish** after a fix: upload the corrected artifact under the same
remote name. The identity differs from what the affected copies recorded, so
they are offered the corrected build.

## What the rollback does not do

- It does not un-install the withdrawn build from consoles that already took
  it. Those copies need the corrected build (a higher version), or a manual
  FBI install.
- It does not restore the previous artifact under the same name: that would
  carry a newer mtime and be offered again. The previous artifact stays in
  the item's `history/files/` for manual recovery.
- It does not stop a download already in flight. A copy that is mid-transfer
  finishes that transfer; the install is the only step that needs the
  artifact to be present.
