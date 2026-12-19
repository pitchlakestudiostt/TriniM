### What

<!-- One sentence. What does this PR change? -->

### Why

<!-- The motivation. Reference an issue if there is one. -->

### How

<!-- Short tour of the implementation. Mention anything surprising. -->

### Checks

- [ ] `tsc -b && vite build` clean
- [ ] `cargo check --release` clean
- [ ] `cmake --build --preset msvc-release` clean
- [ ] Launcher opens without a crash and the changed flow works end-to-end
- [ ] New permission grants or TOML keys are reflected in `CONTRIBUTING.md` and the
      docs they belong to
