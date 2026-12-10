# Portal patch ledger: labwc

This repository is Portal Desktop's fork of [labwc/labwc](https://github.com/labwc/labwc). Portal
carries the patches listed below, which let a remote-desktop host running inside a container
session observe and drive the compositor: cursor shapes, window geometry, damage, content type,
virtual touch, and a no-copy lease of the rendered output buffer. Everything else tracks upstream
verbatim. Upstream maintainers are welcome to incorporate any of them, in whole or in part, at
their discretion. The fork is meant to shrink:
patches are expected to graduate upstream, not accumulate.

This follows the patch-ledger model of Aster's forks (salvo, iroh, fory), with the names changed
for Portal.

## Branch and tag model

- **`master`** is upstream `master`, merged in, plus Portal commits that touch only the README
  preamble and this ledger.
  - Nothing is built from `master`.
  - It is refreshed with `git merge upstream/master` and is never reset or force-pushed.
  - Ledger edits are commits on `master`, never on `upgrade/*`.
- **`upgrade/labwc-v<upstream version>`** is the patched integration line: the upstream release
  plus the patches in this ledger.
  - A new upstream base always gets a new branch, cut from the upstream release tag.
  - Portal-only fixes and re-pins append to the current branch.
  - Consumers pin commits on it.
  - Published `upgrade/*` branches and tags are never rewritten. A failed attempt is superseded
    by new commits and a new version.
- **Topic branches** carry one change each and are named for the change.
  - `feat/` is for new modules and protocols, `hook/` for splices into upstream code paths, and
    `fix/` for fixes.
  - A topic is based on the upstream release tag. A patch that builds on others (every hook, and
    P19) is based instead on the assembled integration line just below it.
  - Each is cherry-picked with `git cherry-pick -x` onto the upgrade branch, so every
    upgrade-branch commit names its source.
  - Check a topic with `git cherry -v <its base> <topic>`, which should list exactly one `+`.
  - A topic that must be re-cut for a new upstream base gets a new name,
    `<topic>-v<upstream version>`. The old branch stays as it was.
- **Version:** `major.minor.P`, with `P = 1000 * (upstream_patch + 1) + n`, where `n` (1 to
  999) counts Portal's releases on that upstream version. Upstream 0.20.3 plus the first Portal
  release is `0.20.4001`. A re-pin without a code change keeps the version and takes the tag
  suffix `-p<n>`.
- **Tags:** `portal-labwc-v<version>`, created only after the Portal consumer trial passes against
  that exact commit, because tags cannot be moved. The trial is the container image build and its
  live checks.
- **Remotes:** `origin` is `https://github.com/emrul/labwc`; `upstream` is
  `https://github.com/labwc/labwc`, read-only.
- **Earlier branches:** `portal` (on 0.9.7) and `portal-0.20` (on 0.20.3, from portal-agent) are
  historical and kept unchanged. Their `PORTAL_PATCHES.md` described the same patches; this
  ledger replaces it.
- Portal does not submit patches upstream.

## Current release

| Field | Value |
|---|---|
| Upstream base | `0.20.3` |
| Integration branch | `upgrade/labwc-v0.20.3` |
| Pinned commit | `3b73d47ad39433084a8642d3dc2723bbf20d6f21` (the packaging commit) |
| Version | `0.20.4006` |
| Tag | `portal-labwc-v0.20.4006` (annotated). Consumer trial passed on 9 December 2026 on K2 with Portal `2297645f3`: the X11 desktop window stayed below Chrome and covered the layout after 1920 → 1600 → 1920 modesets, focus and typing held, the lease on Intel RC_CCS showed no green frame with one HEVC recreation per resize, an AV1-floor round trip, and a four-session comparison against `d4f468828`. The one partly black first frame after a resize up is the compositor's own output for newly exposed area: byte-identical on DMA-BUF screencopy and on `0.20.4004` |
| Candidate | `0.20.4009` (adds LABWC-P28 and LABWC-P29), pinned commit `5931e131ab201bdd1d243989f5cce3cd304105b7` (the packaging commit). Built and checked headless on Linbox; consumer trial pending, so not tagged and not yet the current release |
| Consumer | `container/flake.nix` in Portal Desktop (`labwc-portal`, built against the Portal wlroots fork, `wlroots-headless` in that flake: upstream 0.20.2 plus its WLR patches; P20 and P23 rely on its swapchain internals) |

The integration line is upstream `0.20.3`, then LABWC-P01..P19 in ID order, each a `cherry-pick -x`
of its topic, then the packaging commit `78f2145735` (`0.20.4001`), then LABWC-P20..P23, the
packaging commit `9b26204e24` (`0.20.4002`), LABWC-P24, the packaging commit `49177a0dad`
(`0.20.4003`), LABWC-P25, the packaging commit `f73aeb88f1` (`0.20.4004`), LABWC-P26, the packaging
commit `1e165c8613` (`0.20.4005`), LABWC-P27, the packaging commit `3b73d47ad3` (`0.20.4006`), LABWC-P28, the packaging commit
`183bcc5f81` (`0.20.4007`), the first P29 commit, the packaging commit `dc9c9e81e1` (`0.20.4008`),
the second P29 commit, and last the packaging commit `5931e131ab`, which sets labwc's meson version
to `0.20.4009`. Packaging commits are kept
separate from the patches, as fory does. nixpkgs' version check and `labwc --version`
then name the Portal build.

### Earlier releases on this branch

| Version | Pinned commit | Tag | Consumer trial |
|---|---|---|---|
| `0.20.4001` | `78f21457352a23c5165d235611fe46bfeab8f3bb` | `portal-labwc-v0.20.4001` (annotated) | Passed on 10 November 2026: the Ubuntu 26.04 session image, with German keys, cursor shapes and native touch |
| `0.20.4002` | `9b26204e241f09e8fe77ea50469d21b60ac3a394` | None | Never tried: superseded by `0.20.4003` before its trial, for the modeset fault P24 fixes |
| `0.20.4003` | `49177a0dad6652ee56a05b49326e7efefca1f434` | None | Built on Linbox, never tried in the image: superseded by `0.20.4004` after review, for the unmeasured Y-tiled pin P25 removes |
| `0.20.4004` | `f73aeb88f161531863aabb36b16b85bcebd81fe2` | `portal-labwc-v0.20.4004` (annotated) | Passed on 9 December 2026 on K2 with Portal `a6f77b191`: the output-buffer lease on Intel RC_CCS, an AV1-floor round trip, bounded busy retirement to DMA-BUF screencopy, modesets with a request parked, a forced key and a four-session comparison |
| `0.20.4005` | `1e165c8613085327d47569cfbea6556f5b0e3963` | None (superseded, never tagged) | Tried on K2 on 9 December 2026 with Portal `06dc37392`: the desktop stayed below Chrome and focus held across modesets, but the desktop window kept its 1600 × 869 size after the return to 1920 × 1080; superseded by `0.20.4006` for the P27 fix |
| `0.20.4007` | `183bcc5f811e27c4d35310ea642e371dddcb43f0` | None | Never tried: superseded by `0.20.4009` after review, for the synchronous X round trips P29 removes from P28 |
| `0.20.4008` | `dc9c9e81e1cde93254e0a2c1578ba367439d27e6` | None | Never tried: does not build (P29's first commit used an identifier before its declaration in `src/xwayland.c`); superseded by `0.20.4009` |

## Patches

| ID | Topic branch | Base | Topic commit | Upgrade commit | What and why |
|---|---|---|---|---|---|
| LABWC-P01 | `feat/portal-content-type` | `0.20.3` | `9e186ad23e` | `d400c1416f` | `wp_content_type_v1` (staging), so clients can hint a surface's content type; drives the host's per-surface encoder choice. |
| LABWC-P02 | `feat/portal-cursor-shape` | `0.20.3` | `1d2200b89a` | `908c6b4f0e` | Private `portal_cursor_shape_v1`: forwards the current cursor shape (client `wp_cursor_shape_v1` requests and labwc's own) so the viewer paints the cursor. |
| LABWC-P03 | `feat/portal-csd-margin` | `0.20.3` | `4e5370bc04` | `92c668e85f` | `portal_any_view_window_contains_cursor()`, used by the CSD resize guard (LABWC-P17). |
| LABWC-P04 | `feat/portal-toplevel-positioning` | `0.20.3` | `002b391b5d` | `9173f614ec` | Private `portal_toplevel_positioning_v1`: per-toplevel, popup and menu geometry, stacking and visibility. |
| LABWC-P05 | `feat/csd-shadow-clip` | `0.20.3` | `1b68ce4fac` | `ff5ee7bb9d` | Clips client-side-decoration shadows while keeping their resize hit zones (`desktop.c`, `xdg.c`). Upstream quality. |
| LABWC-P06 | `hook/portal-managers-on-server` | the line below it | `0e1e9a02ec` | `bc2be76319` | Hook: the portal managers on `struct server` (`include/labwc.h`). |
| LABWC-P07 | `hook/view-new-geometry-signal` | the line below it | `ddb4e25d03` | `793a37a539` | Hook: `view.events.new_geometry` signal (`include/view.h`). |
| LABWC-P08 | `hook/portal-meson-sources` | the line below it | `9b298c5037` | `801d5d20e6` | Hook: portal sources and protocol XML in meson. |
| LABWC-P09 | `hook/portal-managers-init` | the line below it | `8fda9f3450` | `9606738b9c` | Hook: create the portal managers in `server_init()`. |
| LABWC-P10 | `hook/emit-new-geometry` | the line below it | `c82a5de625` | `b8f5eca278` | Hook: initialise and emit `new_geometry`. |
| LABWC-P11 | `hook/foreign-toplevel-positioning` | the line below it | `02d811a87a` | `bc34c9dc51` | Hook: foreign-toplevel map and unmap reach toplevel positioning. |
| LABWC-P12 | `hook/surface-damage-forwarding` | the line below it | `e88eb59cd4` | `12c1120b2d` | Hook: forward `surface_damage` from xdg and Xwayland surfaces. |
| LABWC-P13 | `hook/menu-visibility-events` | the line below it | `dbbb1eb9eb` | `b346471faa` | Hook: compositor menu visibility events. |
| LABWC-P14 | `hook/xdg-popup-positioning` | the line below it | `b2aad0bcad` | `86890fcf0c` | Hook: xdg popup map reaches positioning. |
| LABWC-P15 | `hook/client-cursor-shapes` | the line below it | `25facd8d7f` | `b0c2cbfcdd` | Hook: forward client cursor shapes from `cursor.c` to P02. |
| LABWC-P16 | `hook/hide-cursor` | the line below it | `12d318f708` | `9a02c34f30` | Hook: `PORTAL_HIDE_CURSOR=1` silences the compositor's cursor sprite (the viewer paints it from P02). |
| LABWC-P17 | `hook/csd-margin-occlusion-guard` | the line below it | `97b8374bc9` | `0a591514f2` | Hook: guard CSD-margin resize with an occlusion check (uses P03). |
| LABWC-P18 | `hook/csd-resize-grip-hitbox` | the line below it | `db642a45d4` | `bc5bf6b7ec` | Hook: keep the CSD resize-grip hit box when shadows are clipped (with P05). |
| LABWC-P19 | `feat/portal-virtual-touch` | the line below it | `3001b40c78` | `9394c236a6` | Private `portal_virtual_touch_v1`: a client-made `wlr_touch` on the seat, driven by down/motion/up/cancel/frame, so a viewer's touchscreen reaches clients as `wl_touch`. wlroots has no virtual-touch protocol. |
| LABWC-P20 | `feat/portal-output-buffer` | `0.20.3` | `827cbdce39` | `ea96c1dfdb` | Private `portal_output_buffer_v1`: lends the host the buffer labwc rendered for an output (DMA-BUF planes, locked until the host returns it), so VA-API imports it with no compositor blit. A request parks until damage; a client bootstraps on first use, after a mode change, and after damage it missed while it had no request parked. At most two leases per output. Also `portal_output_buffer_prepare_swapchain()`, which pins a headless output's swapchain to Intel Y-tiled render compression (iHD cannot import the clear-colour variant wlroots' allocator picks). Replaces Portal's two benchmark `LD_PRELOAD` shims. |
| LABWC-P21 | `hook/portal-output-buffer-meson` | the line below it | `a843ccbf02` | `4a104e3037` | Hook: the output-buffer source and protocol XML in meson. |
| LABWC-P22 | `hook/portal-output-buffer-init` | the line below it | `3027f8f89f` | `06a3832964` | Hook: create the output-buffer manager in `server_init()`. |
| LABWC-P23 | `hook/portal-output-buffer-swapchain` | the line below it | `7f8aed1747` | `9b2e910ecd` | Hook: `lab_wlr_scene_output_commit()` calls the swapchain pin (P20) before `wlr_scene_output_build_state()`. |
| LABWC-P24 | `fix/portal-output-buffer-modeset` | the line below it | `f3293c9296` | `4d9f6542ac` | Fix for P20: a request parked across a modeset ignores the modeset commit, whose buffer is the empty one wlroots attaches from the default (unpinned) swapchain, and completes on the first render at the new mode. Before it, a resize answered the host with a black picture or, on Intel, `unavailable`. |
| LABWC-P25 | `fix/portal-output-buffer-rc-ccs-only` | the line below it | `7561b388c7` | `e1f231167a` | Fix for P20: the swapchain pin takes only Intel RC_CCS, the measured layout, and leaves the swapchain untouched where the renderer offers none (a lease there answers `unavailable`). Drops P20's unmeasured plain Y-tiled fallback, which would have changed rendering on Intel before Gen12. Logs the outcome once per swapchain at `WLR_INFO`. |
| LABWC-P26 | `hook/xwayland-desktop-bottom` | the line below it | `3f08910dfa` | `2d0ae152b0` | Hook: an X11 window of type `_NET_WM_WINDOW_TYPE_DESKTOP` goes to the always-on-bottom view layer (the `ToggleAlwaysOnBottom` layer) at map and on a window-type change, is not focused or raised by its map or its activation requests, and gets no server-side decoration. Pointer input is unchanged, so desktop icons and menus still work. Before it, an output modeset raised XFCE's wallpaper window (`xfdesktop` under Xwayland) over the full-screen application and gave it keyboard focus. Upstream labwc had no desktop-type handling as of December 2026. |
| LABWC-P27 | `fix/xwayland-desktop-cover-layout` | the line below it | `05f3dabdfc` | `ee558eeb86` | Fix for P26: an X11 desktop window covers the whole layout (the X11 root, panels included) on every layout change, configure request and re-map, with no usable-area clamp and no last placement. Before it, a desktop window mapped at a smaller mode kept that size (clamped below the panel) after the output grew, leaving black margins. |
| LABWC-P28 | `feat/xwayland-ewmh-desktops` | the line below it | `84f7623c41` | `b198bce5a4` | Publishes labwc's workspaces on the X11 root as `_NET_NUMBER_OF_DESKTOPS`, `_NET_CURRENT_DESKTOP`, `_NET_DESKTOP_NAMES`, `_NET_DESKTOP_GEOMETRY` and `_NET_DESKTOP_VIEWPORT`, adds them to `_NET_SUPPORTED`, and gives `_NET_WORKAREA` one entry per workspace. Set when the XWM is ready, then on every workspace switch and reconfigure and on an output layout change. Client requests to change the current desktop and `_NET_WM_DESKTOP` on windows are not handled. Before it, libwnck saw no workspace and `xfdesktop` 4.18 under Xwayland never created or mapped its backdrop, leaving a black desktop. Upstream labwc master (82813b6d) and wlroots (0.20.2 and master) publish only `_NET_WORKAREA`; labwc's source says it does not report virtual desktops to XWayland. |
| LABWC-P29 | `fix/xwayland-ewmh-no-round-trips` | the line below it | `505c427e6d`, `13f13478a9` | `177c4eb3e3`, `4e917c8ebc` | Fix for P28: its updates made synchronous X replies (seven `xcb_intern_atom_reply` and a `_NET_SUPPORTED` read) on the main thread on every workspace switch and layout change, which can deadlock against an Xwayland blocked on labwc. The atoms are interned once per XWM in `handle_xwm_ready()` and cached with their connection, `_NET_SUPPORTED` is extended once there with `XCB_PROP_MODE_APPEND`, and every later update is `xcb_change_property` plus `xcb_flush`. Two topic commits: the second fixes a declaration order the first got wrong. |

Three earlier commits on `portal-0.20` only edited `PORTAL_PATCHES.md`. They are not patches and
are not carried.

## Moving to a new upstream release

1. Merge `upstream/master` into `master`.
2. Cut `upgrade/labwc-v<new>` from the new upstream tag.
3. For each patch, in ID order, cherry-pick its topic onto the new line. Where it does not apply,
   re-cut it as `<topic>-v<new>` on the right base, then cherry-pick that with `-x`.
4. Update this ledger on `master`: the table above and the current release.
5. Pin the new commit in Portal's `container/flake.nix`, then run the consumer trial.
6. Tag only after the trial passes.
