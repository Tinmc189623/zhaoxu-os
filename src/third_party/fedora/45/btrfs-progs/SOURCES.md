# Fedora 45 btrfs-progs source

Vendored unchanged (rule 39) so the installer root image can be built
offline. `tools/fedora-fetch.py` verified the SRPM against the Fedora 45
repodata; the tarball below is the pristine source archive inside it.

- source RPM: `btrfs-progs-7.1-1.fc45.src.rpm`
  - sha256 `1d855ebdfc845d8f761318a2dd73c40f8a27dcaa9467792ea321661b19ea0cd6`
  - https://mirrors.kernel.org/fedora/releases/45/Everything/source/tree/Packages/b/btrfs-progs-7.1-1.fc45.src.rpm
- vendored tarball: `btrfs-progs-v7.1.tar.xz`
  - sha256 `d1f55cc2971398c9142eaa79d203e63d586a3b4b867f956664a1d68322cd4e34`

`tools/btrfs-host/build.sh` extracts it into the git-ignored
`build/btrfs-progs/` and builds `mkfs.btrfs`/`btrfs` for the host.
