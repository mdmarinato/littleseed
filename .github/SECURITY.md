# Security and privacy

## Report a security concern

**[Report a vulnerability privately](https://github.com/mdmarinato/littleseed/security/advisories/new)** through GitHub. Include the version, board or browser, and the commands involved. Describe the impact and the shortest safe reproduction. Remove secrets, personal paths and identifying data.

If you cannot access the form, [request a private channel](https://github.com/mdmarinato/littleseed/issues/new?title=Private%20contact%20request) with the title alone. Public issues must contain no vulnerability details, logs or attachments.

## Protect your project

[Check the SHA-256 digest](../docs/install.md#verify-the-files) before installing firmware. Match the digest to the exact file name and release tag. If it differs, stop and download a fresh copy from the official release.

Back up your sessions before updating. Erasing flash can remove Cardputer NVS slots. Avoid sharing full flash dumps or serial logs that contain private commands.

Clearing browser storage can remove local slots. Exported projects include the mix and keyboard shortcuts. Review bindings before using a shared project and keep credentials out of commands. Grant MIDI input access only when you plan to use a controller.

[Latest release](https://github.com/mdmarinato/littleseed/releases/latest) · [Report an ordinary bug](https://github.com/mdmarinato/littleseed/issues/new?template=bug_report.md) · [Contributing](CONTRIBUTING.md)
