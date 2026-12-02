# rom/

Put your own dump of the US release here. It is ignored by git and must never be committed.

Expected file: any name ending in `.bin`, `.gen` or `.md`, 524,288 bytes; or an `.smd` copier dump (a 512-byte header, then the ROM in 16 KB interleaved blocks), which the port puts back in order as it loads.

| Hash  | Value                                      |
|-------|--------------------------------------------|
| SHA-1 | `4ac3687634a5acc55ac7f156c6de9749158713e4` |
| MD5   | `24863151abd5baf28c9386d49ffe3c09`         |
| CRC32 | `BA4E9FD0`                                 |

Header serial: `Gk 00001015-00` (sic), internal checksum `0x4270`, region `US`.
