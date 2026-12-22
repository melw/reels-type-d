# bin/: optional legacy Novatek tools

The build no longer needs any Novatek binaries. The normal cross-platform `build.py`:

- unpacks the base with `tools/ntk.py`,
- fixes checksums and packs with `tools/ntk.py` + `tools/bcl_lz.py`, and
- builds the card programs with the same pure-Python tools.

Those paths work on Linux and Windows/WSL with just Python and the cross-compiler; nothing in this
folder is required. These files are not committed here (`.gitignore` excludes `bin/*.exe`).

## When are the `.exe` files still used?

Only for the two legacy Windows paths that reproduce historical `.BIN` files byte-for-byte:

| file | used for |
|---|---|
| `bin/ntkcalcVS.exe` | writes the firmware checksum (`-cw`), before and after compression |
| `bin/bfc4ntkVS.exe` | compresses the raw image into `FWDV280.BIN` (`-c`), and unpacks the base (`-d`) |

`build.ps1` and `build.py --legacy-pack` use them. If you need that legacy path, copy both from
0dan0's repo (https://github.com/0dan0/4reels), where they are in `utils/` and `fw/`, and put them
directly in `bin\`.

Some antivirus products quarantine or kill `bfc4ntkVS.exe` because it is an unsigned packer. If the
legacy pack step fails or the file disappears, check your antivirus settings to allow it.
