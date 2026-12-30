## Summary

Describe what changed, why, and any related issue.

Closes #(issue)

## Type of change

- [ ] Bug fix
- [ ] New feature
- [ ] Performance or UI polish
- [ ] Documentation / Branding / Website
- [ ] Packaging or CI/CD

## Checklist

- [ ] Builds cleanly on macOS (`bash scripts/build-mac.sh`) and/or Windows (`pwsh scripts/build-win.ps1`), and relevant `ctest` suites pass.
- [ ] Verified manually in the app (note anything not tested below).
- [ ] User-visible UI text provides Vietnamese (`I18n.t(vi, en)`) and English strings.
- [ ] MCP security invariants preserved (`127.0.0.1` only, Keychain token, mandatory in-app approval for `send_message`).
- [ ] Objective-C++ `.mm` files retain `-fobjc-arc` and `SKIP_PRECOMPILE_HEADERS ON`.
- [ ] Test fixtures and screenshots contain synthetic data only (no real contacts, tokens, or chats).
