# JFP3 — Task startup, callbacks and factory lifetime

[Probe](../../tools/jfp_scheduler.cpp), Win32 Release 61388. **One mode, no arguments.**
Use the [JFP0 VC80 control](../JFP.md#vc80-control), `KernelStandard_7c.lib` and
`Kernel_7c.lib`. Run the same EXE in two fresh bins, once with the archived pair of
normal-name DLLs and once with the JFP0 replacements. Include archived `ijl10.dll`,
`Microsoft.VC80.CRT/` and **`plugins.ini`** (Compress and LZSS at lines 91–92). No
other Jet modules needed. Use the bin as cwd, private TEMP/TMP and System32-only PATH.
The OS uses an empty command line, no parent window and no AutoPlugin option.

Focused pair: both exited 0 with the same 21-line trace ending in `complete`. Each
child checks the sequence and live state independently, including failure returns.
This extends `task_probe.cpp:82–137` (late failure; deletes the suspended peer before
resume) and `plugin_probe.cpp:139–187` (broad lookups, no library-count witness).
The probe uses only the attached manager and external-control API. RVAs below are
hex offsets in the archived `Kernel_7c.dll` unless specified; local source paths
are relative to `src/jet/core/Kernel_7c/`.

## What the manager actually did

`+` = Init, `>` = Update, `-` = Done, `~` = probe destructor. Only probe callbacks
are counted. The ordinary frame delta is exactly 0.25, the nested call 0.5.

- **Initial failure.** Construct C, F, U before Start. Start succeeds without
  invoking them. First Update initializes C (including a plugin), then F returns
  false. U never initializes. C is still listed, neither F nor U is. No task
  updates. `IsRunning` stays true, another Start returns true without clearing
  shutdown and another Update returns false. Stop delivers `-U-F-C`, even for U
  and F. Each Done sees the manager running but its own name already removed and
  its list flag clear. Stop removes Frame End and clears running. Only then do
  the caller's objects destruct (`~U~F~C`).
- **Fresh tasks, same manager and OS.** Register B and C at priority 1, inactive
  I at 0, T at 4 and D at −1. Init is `B C I T D` in registration order. Updates
  are `D I C B T`: D suspends B and calls `UpdateTask` on I. I returns EXIT to
  D, not to the loop. D constructs J at priority 1, immediately findable but not
  listed. C runs before older B. B still runs with updating false but listed;
  T returns STOP and ends the frame updating but **not** listed.
- **Deferred changes.** Next frame initializes J and runs `D J C`. D resumes B
  after its removal. Resume sets updating but does not relist B inside D. Resume
  T between frames. The third frame runs `D B J C`: B now precedes both ties;
  C returns EXIT before the relisted T. Both C and T remain listed. Update and
  the following Update return false. Two Stops together produce `-J-D-T-I-C-B`
  just once. Caller destruction follows in `J D T I C B` order.

Instruction checks against the archive (JFP2.9 Kernel C lines 12693–12771,
12897–12967 and 13086–13229 locate the bodies):

| Retail RVA | Local source | Reason for the witness |
|---|---|---|
| `d390`, `cb80`, `d3c0`, `ccf0` | `Task.cpp:170–185,222–230,258–272,151–168` | Start builds Frame End. Update calls change processing at `d3eb`; Init slot `+8` at `cd3e`, false branch `cd45`, shutdown set at `d3f6`. |
| `cd74–cd7d`, `c910`, `c940`, `cee0` | `../..` from this module: `include/jet/Task.h:91–97`; `Task.cpp:68–78,143–164` | Compare new priority against current, branch on below **or equal** to insert before it. Suspend/Resume enqueue changes. |
| `cad0`, `d45e–d46d`, `d4e1–d510` | `Task.cpp:114–122,273–289` | Named dispatch calls slot `+10` at `caf0` and returns the code directly. Only the frame loop interprets STOP (clear bit 1) and EXIT (set shutdown and append). |
| `d540`, `d080` | `Task.cpp:211–220,232–238` | Remove from the array tail at `d100–d10d` before calling Done at `d138`; running cleared only at `d552`. |

## Same registry, two factory generations

A `PluginCollection` keeps the registry and its config alive, **not** a factory
reference. Unknown zero ID and unknown name below Compress return 1 and 3 with
null outputs. C first acquires the LZSS type by ID and creates via name. After
the failed run's Stop, a fresh C acquires by name and creates via ID. Each time:

| Checkpoint | Library refs | Types in first chunk | Recorded module |
|---|---:|---:|---|
| Before lookup | 0 | absent | null |
| Held type | 1 | 2 | Kernel |
| Plus named or ID-created instance | 2 | 2 | Kernel |
| Release type; instance AddReference and nonfinal ReleaseReference | 1 | 2 | Kernel |
| Final instance release in Done | 0 | absent | null |

The instance count moves `1 → 2 → 1` independently of the library, then its
final release returns true. The probe reads config `+18` and library `+8/+c/+10`
while the collection still owns the config. It does not read a released factory.

- Lookup `7a40/7ab0` → `a020/a140`, load `9920` (`PluginSystem.cpp:150–217,383–417,536–552`).
  Entry `5230` calls both built-in registration helpers at `5236/523b`
  (`CompressEncrypt.cpp:140–148`). Type constructor `c4f0` reaches `9fb0`;
  `9fd5–9feb` binds config to library and adds to its type list
  (`PluginSystem.cpp:115–134,424–437`). `2820/2780` create through the factory
  (`CompressEncrypt.cpp:174–198`).
- KS `3d3d0/3d3e0` (`../KernelStandard_7c/Memory.cpp:755–764`) manages the
  virtual base. Kernel `1c40/9440` assigns and retires the instance, with deletion
  at `945c` before factory release at `9468`. `c747` decrements library refs;
  zero calls unload at `c753`. `97d0` clears the module field at `9808` and
  removes types before their deleting destructors (`989d/98ae`). `c600` calls
  unregister `9f20` at `c685` (`PluginSystem.cpp:41–55,451–461,472–482,625–638`).

An empty library record and successful reacquisition are not proof of OS DLL
unmapping, heap reclamation or complete index integrity. No codec data path,
external plugin, group-as-type lookup, concurrent release, recursive whole-frame
Update, destruction of a dispatching task, paced Main loop or game run is covered.
