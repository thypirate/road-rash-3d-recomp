# AGENTS.md

Guidance for coding agents (Codex, GitHub Copilot, OpenCode and others) working in this repository. `CLAUDE.md` has the
full detail: disc facts, build commands, test runs, layout and rules. Where the two differ, `CLAUDE.md` wins. The
owner's instructions and the current task come before both.

Roles: Claude and Codex plan and review. Only Codex refines. Claude, Codex, GitHub Copilot and OpenCode can implement.
Other agents work only from a brief that names them. The owner tests and gives every OK for a commit, push, merge or
release.

## What this repo is

A static-recompilation port of **Road Rash 3D (USA)** (one disc: SLUS-00524, 1998, Electronic Arts) on
[PSXRecomp](https://github.com/mstan/psxrecomp) (PolyForm Noncommercial 1.0.0). The framework is the `psxrecomp/`
submodule on the owner's fork `thypirate/psxrecomp`, branch `main`. The launcher is `recomp-ui/` on the fork
`thypirate/recomp-ui`, branch `master`. The repo is private for now, `VERSION` is 0.1.0, and nothing is released.

All game code is in `SLUS_005.24`: there are no overlays, and the game does not change its own code. The disc has one
data track and no CD audio. The engine is related to the later *Road Rash: Jailbreak*, but no address from that game
applies here, and no code was copied from its public projects. Races run to the results page, and Smooth Motion
(`src/rr3d_smooth.c`) shows them at 60 pictures a second. Widescreen (`src/rr3d_widescreen.c`) shows them at 16:9 or 21:9.
Distant Models (`src/rr3d_models.c`) keeps far riders, cars and towns detailed. Steady Geometry
(`src/rr3d_geometry.c`) keeps road lines and textures steady, and bikes free of flicker
(`src/rr3d_sort.c`). Analog Controls (`src/rr3d_controls.c`) let a gamepad steer with the stick and use the triggers.
Quick Attack (`src/rr3d_attack.c`) shortens the attacks of the player's rider. The game menu
(`src/rr3d_game_menu.c`) takes its look from the submodule `port-common/` (`thypirate/psx-port-common`, public).
Do not reuse hook sites or byte patterns from other ports.

The generator's first local commit must never be pushed: it holds a local path. `main` starts as a new first commit.

`psxrecomp/AGENTS.md` belongs to the upstream framework author; its machine setup and build rules do not apply here.
The engineering rules in `psxrecomp/CLAUDE.md` do apply.

## Hard rules

- Never commit disc-derived or proprietary data: disc images, the BIOS, extracted files, runtime dumps, savestates,
  `generated/`, `evidence/`, `analysis/`, build trees, zips. Never commit `scratchpad.md`, `plan.md`, `why.md` or
  `SKILL-FEEDBACK.md`. All are gitignored; keep it that way. No absolute paths in committed config.
- Never hand-edit `generated/`. Fix the recompiler or the config instead.
- Framework fixes go only to the fork `thypirate/psxrecomp`, on their own branch, never upstream.
- One new branch per task, from `main`. Commit only after the owner has tested and OK'd the change. Push only when
  the owner asks. Subjects `feat: …`, `fix: …`, `chore: …`.
- Don't post issues or PRs anywhere without explicit approval.
- Evidence over inference: a finding cites an address plus a debug-server observation or disassembly reference.
  Static analysis never counts as observed execution.
- Same feel: no new effects, no AI art or upscales, no change to the handling, no official art. 60 fps is the limit.
- **Public source only for outside agents.** GitHub Copilot, OpenCode and every other outside agent get public source
  only: no disc, BIOS, savestates, `generated/` or `analysis/`. Claude does all work that needs the disc.

## Privacy

These rules apply to every agent. Where they differ from `CLAUDE.md` or a brief, the stricter rule wins.

- **Secrets.** Do not read, print, copy or send `.env` files, key files, tokens, credentials or an agent's own login
  file. If you find a secret in the project, stop and report the file and line, never the value. If one leaks, the owner
  rotates it first: removing a commit does not unsend it.
- **Personal data.** No personal email, home folder path or absolute local path in commits, issues, PRs, kits or web
  requests. Commits use the GitHub noreply address.
- **Owner's files.** Recordings, screenshots, saves and local notes are private. Do not publish one, or quote it in a
  public place, unless the owner names it.
- **Outside services.** Do not upload project files, disc data, BIOS files, savestates or decompiled code to a website,
  converter, paste site or AI tool. The agent the owner started is the only one that reads the project.
- **Scope.** Stay in your worktree and the paths your brief names. Do not change global settings or install packages
  without asking.
- **Before a push or a release**, check the diff and the kit for the points above, and report what you checked.

## Working alongside other agents

Claude and Codex also work in this repo, often at the same time. To avoid stepping on each other:

- Work in your own git worktree and branch (`git worktree add ../rr3d-<task>-tree -b <type>/<task> main`), with your
  own build folder inside it.
- Use your own debug port. The project uses **5500-5599**. Codex: **5550-5569**. Copilot: **5570-5579**. OpenCode:
  **5580-5589**. Claude uses the rest. Freebuff starts no game and has no port. Duke Nukem: Land of the Babes uses
  5200-5299, Spider-Man 4900-4999, Circuit Breakers 4800-4899, Porsche Challenge 4700-4799, SF1 4600-4699,
  SF2 4500-4599, SF3 43xx/44xx.
- Each task comes with a brief from Claude, Codex or the owner: goal, files you own, done criteria. Don't edit files
  outside your brief; if you must, say so in your report.
- Deliverable: the diff, a short report (findings with evidence, before/after numbers, open questions) and, for
  runtime changes, what the owner must test. Claude or Codex reviews the diff; the owner OKs it.
- Write findings into a report file in your worktree's `analysis/<task>/`, not into the shared `scratchpad.md`.
- Only kill processes you started. Run the game muted and with the controller blocked (see `CLAUDE.md`).
