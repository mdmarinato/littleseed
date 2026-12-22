# Agent workflow — LittleSeed

Read this file and the README before changing the repository. LittleSeed is live-coding groovebox firmware for the M5Stack Cardputer ADV; do not confuse it with ADV-emu, which is an emulator and browser testing environment.

## Non-negotiable rules
- Preserve the Cardputer ADV target, live-coding workflow, track/scene behavior, audio timing, and existing control mappings.
- Do not claim device validation from browser, emulator, or CI tests. Name the actual hardware used.
- Never commit credentials, private keys, Wi-Fi passwords, tokens, personal data, or local build artifacts.
- Public documentation, commits, and PRs must be in English.

## Git and review
- Inspect branch, working tree, main, open PRs, and recent commits before editing. Never discard or overwrite user work.
- Make focused changes on descriptive branches. Keep commits small and avoid unrelated churn.
- Inspect the full diff and run documented checks plus relevant firmware/build tests before opening or merging a PR.
- Never bypass failing checks or force-push shared branches.
- Do not alter release tags, published releases, assets, or version numbers unless explicitly requested.

## Documentation and releases
- Keep README concise and link to maintained task-specific docs.
- Update changelog and version metadata consistently for an explicitly prepared release.
- Do not publish or delete releases without explicit authorization.
- Report exact checks, results, commit SHA, and hardware limitations.
