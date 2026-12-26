# AGENTS — How to interact with this repository using AI assistants

Purpose
- Provide clear, repo-specific instructions and prompt templates so Claude, Gemini, GitHub Copilot (Copilot Chat) and similar assistants can work effectively on this project.

Supported assistants
- Claude (Anthropic) — use system + user instruction style
- Gemini (Google) — use system + user instruction style
- GitHub Copilot Chat — use repo-aware instructions and Copilot customization files where available

Repo quick pointers
- Read the high-level project info first: [README.md](README.md)
- Main firmware entry: [arrudeia/arrudeia.ino](arrudeia/arrudeia.ino)
- C sources and headers: [arrudeia/](arrudeia/)

- Audit and migration plan: [docs/audit/](docs/audit/)

Verified facts (audit of 2026-12-26)
- Owner decision: this repository is the home of ArrudeiaOS. Sibling project folders are read-only references.
- The Arduino build (`make firmware`) targets ESP32-S3 (K518/K718). The JC3636F118 board is an ESP32-S31 (RISC-V): never flash the S3 binary on it. Its port is [idf/jc3636f118](idf/jc3636f118/README.md) (`make firmware-s31`).
- `arrudeia/` is shared by the S3 build, the S31 port and the simulator. After changing it, build all three.
- Do not create a release tag until the R-01 fix (see [CURRENT_STATE.md](docs/audit/CURRENT_STATE.md)) has booted on a real S3. Never include `driver/i2c.h`: linking both I2C drivers aborts at boot. `scripts/check_firmware_elf.py` checks this.
- ArrudeiaOS is a generic platform. Magic is only an app and starts in phase 11, after explicit owner approval. Keep game rules and terms out of platform code.
- `idf/jc3636f118` is a prototype of the Magic counter, not ArrudeiaOS. Do not flash it or present it as the OS.
- Follow [MIGRATION_PLAN.md](docs/audit/MIGRATION_PLAN.md). The platform lives in [firmware/](firmware/README.md). Do not copy code from `arrudeia/` (GPL-3.0) into it before D3 (licence) is answered.
- After changing `firmware/`, run `make os-test` and `make os-firmware`. Apps may depend on `arrudeia_sdk` only.
- Do not flash the board before the owner approves the screens and confirms.
- A successful compile is not proof that a feature works. Label results as measured, calculated or inferred.
- Do not guess pins or silently fall back to another board. See [HARDWARE_VALIDATION.md](docs/audit/HARDWARE_VALIDATION.md).
- Only the UI context may call LVGL.
- Player names are personal data: keep them out of logs and do not add new unauthenticated broadcasts.
- eFuses, Secure Boot and Flash Encryption need explicit owner approval.

General rules for all agents
- Always open and reference the files linked in “Repo quick pointers” before proposing changes.
- Prefer minimal, focused edits (fix root cause, don't patch around).
- Respect the LICENSE and CONTRIBUTING guidelines.
- When suggesting commands, use the exact `arduino-cli` commands from [CONTRIBUTING.md](CONTRIBUTING.md) for build/flash.
- Do not invent or assume hardware specifics beyond what's in README and source headers.

Suggested system prompts / personas

- Claude / Gemini (system message)
  You are a concise, repo-aware embedded firmware assistant. Prioritize safety and minimal changes. Always cite the files you read and include file links. When proposing code, give a small patch or a git-style diff and explain why it fixes the root cause. Use the repository's build instructions from [README.md](README.md) to validate commands.

- Copilot Chat
  Use this repository as the single source of truth. Follow existing code style and keep changes minimal. When asked to implement a feature or fix, list steps, produce code snippets, and show how to compile with `arduino-cli` from the README.

Task request template (user → agent)
- Title: short summary
- Goal: one-sentence acceptance criteria
- Context: files you reviewed (list links)
- Constraints: e.g., memory, performance, avoid external libs
- Tests: how to verify (compile, manual device steps)

Example user prompt to the agent
- "Fix the display rotation issue: files I checked: [arrudeia/scr_st77916.h](arrudeia/scr_st77916.h), [arrudeia/arrudeia.ino](arrudeia/arrudeia.ino). Acceptance: project compiles and UI renders upright. Propose minimal change and show compile steps."

Deliverables for code tasks
- Short plan (2–4 steps)
- Patch (unified diff or file snippet)
- Build commands to reproduce
- Short testing/verification steps

Commit & PR guidance
- Branch name: `fix/<short-desc>` or `feat/<short-desc>`
- Commit message: one-line summary + short body explaining rationale
- Include `arduino-cli compile` command used and result (success/failure)
- Small PRs are preferred; include screenshots or device-verified notes when applicable

Coding conventions & constraints
- Follow existing C style in repo (no one-letter non-trivial names)
- Prefer root-cause fixes; do not add heavy dependencies
- Keep flash/PSRAM settings consistent with README build flags

Security & safety
- Do not publish device access tokens or private keys.
- Avoid recommending unaudited third-party binary firmware.

Maintainers / contact
- Use the GitHub repo issues for discussion. Mention maintainers in PRs if available.

Notes
- The platform has tests (`make os-test`). `arrudeia/` has none; its primary verification is `arduino-cli compile` and manual device verification per README.