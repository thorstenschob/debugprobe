# FREERTOS_SUBMODULE_SETUP.md — Reproducing/upgrading the `freertos` submodule pin

Work instruction: how to go from a plain, freshly cloned
`raspberrypi/debugprobe` checkout (`freertos` submodule pinned at
`682f051`, no RP2350 support) to the state this project (`link3cdc-on-pico2`)
actually requires (`freertos` pinned at tag `V11.3.3`, with its own nested
`Community-Supported-Ports`/`Partner-Supported-Ports` submodules providing
the RP2350 ARM NTZ FreeRTOS port).

## TL;DR — no GitHub push, fork, or write access is ever required for this

A Git submodule entry is **just a commit pointer ("gitlink")** stored in
*our own* repository's tree — it is not a copy of the submodule's history that
we modify. Bumping it means:
1. Checking out a different (already-existing, public) commit inside the
   submodule directory.
2. Committing the fact that our repository now points to that different commit
   — this commit goes into **our own `link3cdc-on-pico2` repository**, to which
   we already have full write access.

We never need to write to, fork, or push anything into
`FreeRTOS/FreeRTOS-Kernel` (or its nested `*-Ports` repositories) — we only ever
*read* commits that already exist there. If "pushing a commit" felt
blocked, it was almost certainly regarding pushing to `link3cdc-on-pico2` itself
(normal, expected, and already how every other change in this project
is saved) — not the FreeRTOS repositories.

## Current target state (reference)

| Level | Path | Remote URL | Pinned at |
|---|---|---|---|
| 1 (our `.gitmodules`) | `freertos` | `https://github.com/FreeRTOS/FreeRTOS-Kernel` | tag `V11.3.3` = commit `89592801dd8b73329a7583719b7e3567b50910e5` |
| 2 (`freertos/.gitmodules`) | `portable/ThirdParty/Community-Supported-Ports` | `https://github.com/FreeRTOS/FreeRTOS-Kernel-Community-Supported-Ports` | `bae4c7aa19009825ba48071a8fe25dcb8be84880` |
| 2 (`freertos/.gitmodules`) | `portable/ThirdParty/Partner-Supported-Ports`   | `https://github.com/FreeRTOS/FreeRTOS-Kernel-Partner-Supported-Ports`   | `fccbbce9bd7e227ee211b01fdbbcf133dc3a474a` |

The two level-2 (nested) commits are **not something we chose or pinned
ourselves** — they are whatever `FreeRTOS-Kernel`'s own `V11.3.3` tag
commit already references as its nested gitlinks. Checking out `V11.3.3`
and running a recursive submodule update pulls them in automatically; no
manual selection of those two hashes is needed or should be attempted.

Starting point assumed by this guide (a plain upstream `debugprobe` clone,
*prior* to any of our changes): `freertos` pinned at
`682f0515c984da0ef283b12e99791e5ab7b41034` (no nested submodules — that
mechanism did not yet exist at that commit; RP2350 support was added to
`FreeRTOS-Kernel`'s own history later).

## Step-by-step

Run from the repository root (`link3cdc-on-pico2`, or a fresh plain `debugprobe`
checkout if reproducing from scratch).

```powershell
# 1. Ensure the submodule directory is populated (no-op if already done)
git submodule update --init freertos

# 2. Navigate into the submodule and fetch all tags from its own remote
cd freertos
git fetch --tags origin

# 3. Check out the target release tag (detached HEAD — this is normal and
#    expected for a submodule; do NOT create or track a local branch here)
git checkout V11.3.3

# 4. freertos/ is now at V11.3.3, which has its OWN .gitmodules with the
#    two nested ThirdParty ports. Initialise those from INSIDE freertos/
#    (important: do this before moving back up — running this same command
#    from the repository root instead would reset freertos/ back to the OLD pin,
#    as it reads the not-yet-updated gitlink from the outer repository's index)
git submodule update --init --recursive

# 5. Verify the pins match the target-state table above (run inside freertos/)
git submodule status

# 6. Return to the repository root: record the new pin in our own repository
#    (this is the only commit that actually needs to be made/pushed anywhere —
#    to link3cdc-on-pico2, not to any FreeRTOS repository)
cd ..
git add freertos
git submodule status
git commit -m "freertos: bump submodule to V11.3.3 (RP2350 FreeRTOS support)"
```

Step 6's `git submodule status` (run from the repository root) should print exactly:
```
 89592801dd8b73329a7583719b7e3567b50910e5 freertos (V11.3.3)
```
and, inside `freertos/`:
```
 bae4c7aa19009825ba48071a8fe25dcb8be84880 portable/ThirdParty/Community-Supported-Ports (bae4c7a)
 fccbbce9bd7e227ee211b01fdbbcf133dc3a474a portable/ThirdParty/Partner-Supported-Ports (fccbbce)
```
A leading space (no `+` or `-`) indicates that the checked-out commit matches
the recorded pin exactly — this is what you want before committing in step 6.

Afterwards, a plain `git clone` + `git submodule update --init --recursive`
of `link3cdc-on-pico2` from anywhere reproduces this exact state automatically —
no one ever needs to repeat steps 2–4 again; those are only for *changing*
the pin (e.g. upgrading to a newer FreeRTOS release in the future).

## Optional but recommended: a local, GitHub-independent backup

The above protects you from one risk (accidentally pinning the wrong
commit) but not another: if `FreeRTOS/FreeRTOS-Kernel` (or either nested
`*-Ports` repository) ever force-pushed over, deleted, or lost this specific
commit upstream, a fresh clone of `link3cdc-on-pico2` elsewhere would fail to
fetch it. Your *existing* local clones already have the objects cached
(in `.git/modules/freertos/...`), though that does not constitute a deliberate backup.

For a genuine, GitHub-independent local backup (one-time setup, no push
to anyone, ever):

```powershell
mkdir X:\git-mirrors
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel `
    X:\git-mirrors\FreeRTOS-Kernel.git
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel-Community-Supported-Ports `
    X:\git-mirrors\FreeRTOS-Kernel-Community-Supported-Ports.git
git clone --mirror https://github.com/FreeRTOS/FreeRTOS-Kernel-Partner-Supported-Ports `
    X:\git-mirrors\FreeRTOS-Kernel-Partner-Supported-Ports.git
```

`--mirror` pulls **all** branches, tags, and objects (not merely the single commit
we use) into a plain local repository directory that you fully own. To use it
instead of GitHub later (only required if GitHub ever becomes unreachable
for these specific repositories), redirect the URL once, globally, via Git config
(this does not alter `.gitmodules` and remains purely local to your machine):

```powershell
git config --global url."X:/git-mirrors/FreeRTOS-Kernel.git".insteadOf `
    "https://github.com/FreeRTOS/FreeRTOS-Kernel"
```
(repeat per mirrored repository). Remove the same line to switch back to
GitHub. Re-run `git clone --mirror ...` periodically (e.g. whenever you
bump the pin again) to keep the local mirror up to date — it is inexpensive and
fully incremental.

## Other vendored third-party code: `CMSIS_DAP` (not a submodule)

`CMSIS_DAP/` is **not** a Git submodule (no gitlink; `git ls-tree HEAD
CMSIS_DAP` shows a plain `040000 tree`, not `160000 commit`). It is a
*plain vendored copy* of the CMSIS-DAP firmware sources, matching how
upstream `debugprobe` itself carries it (it used to be pulled in via a
`CMSIS_5` submodule, which upstream removed in favour of a downstream
copy — commits `d91503b`/`c8d5b55`/`9f44aa7`). There is no pin or commit
hash to bump here — checking it for local drift simply means diffing the
directory directly against a reference checkout of upstream `debugprobe`.

Checked on 31 May 2026 ("debug3CDC-onPico2") against a local upstream clone at commit `93c95e4`:
**identical, no local modifications** (same 48 files, byte-for-byte).

```powershell
# Compare our CMSIS_DAP/ against a reference upstream debugprobe checkout
# (adjust <path-to-upstream-debugprobe-clone> accordingly)
git diff --no-index <path-to-upstream-debugprobe-clone>\CMSIS_DAP CMSIS_DAP
# No output + exit code 0 => identical. Non-empty output => local changes exist.
```