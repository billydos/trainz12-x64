# Kernel — JFP1.7

Offsets are RVAs in the archived `Kernel_7c.dll` (`86d24cfc14132b8a…`) unless marked
otherwise. The controls use retail KernelStandard (`cc6c944c233824e2…`) and the JFP0
replacement Kernel (`7d31a82af73dfdfd…`). No engine change.

## D001 — fixture bug, resolved

`UId::Write`, ordinal 246, `17d0` takes the identifier and buffer on the stack, uses a
plain return and calls imported `DynamicBuffer::Write` overloads at `17df` (32-bit),
`17f0` and `1801` (16-bit), then `1815` (8 bytes, alignment 1). The typed calls test AL
and short-circuit. Both `181b` and local `e046` test for a **nonzero** block result, not
equality to eight. The replacement at `e000`
(`src/jet/core/Kernel_7c/UId.cpp:108`) makes the same four writes and checks. No direct
caller was found by REA inside Kernel, or by import name in the other 18 primary modules,
Trainz, TNI or TADDaemon; this does not exclude dynamic lookup or inline copies.
`diff_kernel_uid_version` uses `GetProcAddress`, not a static import.

In **KernelStandard**, `DynamicBuffer` construction at `2e230` stores the requested capacity
at `+8`, clears `+4` and `+c`, and allocates storage without clearing the payload. Accessors
`GetLength` (`2e060`), `GetSize` (`1a4f0`) and `GetCurrentPos` (`4610`) return `+8`, `+c`
and `+4` respectively. The old comparator used **64 bytes** after writing **16**. It compared
48 bytes of unrelated heap contents. Changing the environment changed the unwritten bytes,
not the serialized identifier.

A diagnostic captured both tails before and after each write. Of 20,000 pairs each with a
minimal, padded, deliberately different fill and inherited environment, the former comparator
would have reported 20,000, 0, 20,000 and 0 mismatches respectively. The first difference was
byte 17 in the minimal run and byte 16 with distinct fills. There were **zero** changes to
either tail and zero return, size, position, capacity or payload failures across all 80,000
pairs. The checked-in test now uses
different guards on both sides, compares each payload to the input and checks both tails
against their own initial values. It retains short reads and the rest of the original suite.

Run `python -B tools/jfp_run.py diff_kernel_uid_version diff_ks_dynbuf` after rebuilding the
probe. JFP1-UID additionally runs the same executable with relative bin in minimal, padded
(`JFP_PAD` = 4,096 `X`s) and inherited environments, and absolute bin in the minimal one.
Each ran 621,000 rounds without a mismatch. The stream probe made 649,420 checks.
Private evidence: `.scratch/jfp1/{natural,padded,different-init,inherited}.txt`, `uid/*.log`,
`uid-evidence.json`, REA instructions `ev_0605aaa3fb9c69e4996fee330e74b439fa4f4cafc7ee602383ffe44f9cf496b9`,
callers `ev_101b7096223da769811520a0e325eff8a01b9f4932005aeaabbedb80bd6e4251`.

## D002 — keep the unequal result

`plugin_probe.cpp:166–183` selects `LZSS` and calls the block API on a deterministic 20,000-byte
input. `Compress::DecompressBlock` at `2a10` constructs two memory streams (`2a50`, `2a66`),
loads vtable slot 1 at `2a70`, calls it at `2a7f`, returns zero on false (`2a81–2a85`), and
otherwise returns the destination's `Tell` (`2aa0`). Compare `CompressEncrypt.cpp:40–46`.
RTTI and the historical `Jet::LZSSCompress` rename both point to `7150` for slot 1. This
is not an ordinary direct call in `edges.tsv`.

Retail accesses the source through a cursor (`7194`, `719e`, `71aa`), can copy directly
(`71d5`), and uses a write cursor (`7202`, `7383`). `CompressEncrypt.cpp:97–105` reads the
full input before decoding to a vector and writing the output. A matching final block cannot
prove equal partial writes, failed-read positions or error order. In JFP0-A lines 2723–2724
both sides reported matching packed sizes and hashes at levels 1 and 5 but retail returned
zero and local restored the input; levels 0 and 9 round-tripped. A hash is not a byte diff.
The failure location within the decoder remains open; do not infer a short write solely from
the zero return. Keep corrupt-input behavior separate from valid round trips.
