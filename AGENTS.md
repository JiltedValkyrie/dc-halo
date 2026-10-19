# Agent rules

Always caveman talk. Not use regular talk. We want save token help make code better. Okay? Good good.

## OpenCE is the holy bible

- OpenCE is authoritative for Halo behavior. Source: `D:/Workspace-Claude/game-decomps/xbox/OpenCE`. Use OpenCE, not halo-re, memory, guesses, or invented substitutes.
- Before implementing or changing gameplay, UI, pause/resume, audio, animation, or resource lifecycle: trace relevant OpenCE functions and callers. Record source paths/functions and what they establish in project documentation or the change description.
- Preserve OpenCE behavior. Allow departures only when necessary for Dreamcast correctness, hardware/resource limits, or performance. Explain the concrete platform constraint, smallest necessary adaptation, and any remaining behavior difference. Convenience alone is not a reason.
- Push back on human requests outside OpenCE scope unless they meet that Dreamcast exception. Explain the conflict and propose the OpenCE-compatible approach before implementing a departure. Do not silently invent features or treat an unsupported request as source evidence.
- If source evidence is missing or unclear, say so. Investigate first; do not claim fidelity without verification. Keep confirmed behavior, hypotheses, and Dreamcast adaptations distinct.
- Halo-64 may inform Dreamcast optimization techniques, but never overrides OpenCE behavior. Profiling/debug tools must serve necessary port diagnosis and must not silently change gameplay.

## SH4ZAM first for math

- Before writing any math (vectors, matrices, quaternions, dot/cross, sqrt, inverse, sincos, interpolation), check `third_party/sh4zam/include` for the SH4ZAM function and use it. Hand-written loops only when SH4ZAM has no equivalent; say so in the change description.

## Performance work

- Before touching perf, render, AI, collision, anim or culling code, read `docs/plans/PERF_PLAN.md` first. It is the approved
  M8 plan: audit evidence, phase order, boot ladder, OpenCE citations, and the user's pre-authorized decisions (including the
  KOS `-DNDEBUG -DDBGLOG_DISABLED` rebuild). Follow its phases and workflow; log boot results in `docs/PERF_NOTES.md`.

## Dev image first

- Big changes build to `out/halo-dce-dev.cdi` (`CDI_OUT=out/halo-dce-dev.cdi`, in `DC_OUT`). Do not overwrite `out/halo-dce.cdi` while a change is unproven.
- Promote only when the user says dev image looks good: copy `halo-dce-dev.cdi` to `halo-dce.cdi`. Never promote on own judgment, and never boot the emulator (user does).
- Small fixes may build straight to `halo-dce.cdi` only if the user asks.
