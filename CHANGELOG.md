# Changelog

## 0.1.0 (unreleased)

- Lists git repos below a directory that need attention, as a colored table or
  as `--porcelain` records.
- Examines repos in parallel (`-j`), 177 repos in under a second.
- `--fetch` updates remote-tracking refs first, with a timeout and no prompts.
- `--fetch` keeps the repository's ssh command (`core.sshCommand`) and only adds
  `-o BatchMode=yes`; Ctrl-C and SIGTERM stop every running git and ssh.
- Names are shown with control, zero-width and bidirectional characters replaced by `?`.
- Memory comes from the vendored va_arena allocator (MPL-2.0): no malloc or free in the code.
- `--depth`, `--all`, `--color`, `REPO_STATUS_ROOT`; exit status 0, 1 or 2.
