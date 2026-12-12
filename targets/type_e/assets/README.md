# Type E assets

`g3026-port-test-864x480.jpg` is the start-up image from the 2026-12-09 G3026 T-mode repack
(`reels-type-d/out/g3026-test/FW96658T.BIN`, raw SHA256 `47737912…d9e7`). The repack replaced both
adjacent 864x480 slots (file offsets `0x333780` and `0x336f20`, `0x37a0` each) with copies of this
14,240-byte JPEG and updated the image checksum.

Keeping the exact slot bytes lets the first `type-e` build reproduce the shared artifact:

```bash
python3 build.py --target type-e --build 1 --no-mod --card
# FW96658T.BIN sha256 must be aa2bbab8626fa90003a4bfbdde80950db34b114f5be935ca552438ab5ac1f837
```

Replace this asset when the Type E splash generator (build number/date/features) is ready.
