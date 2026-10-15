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
