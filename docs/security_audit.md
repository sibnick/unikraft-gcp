# Security audit

Date: 2026-12-21. Scope: `drivers/gve`, the GCP run scripts, and the host-test
helpers.

## Threat model

Treat the gVNIC device as untrusted input. A faulty or malicious device can
return invalid register values, descriptor fields, lengths, queue IDs, and
completion statuses. The driver must not turn those values into out-of-bounds
memory access, use-after-free, or an unbounded wait.

The host also runs scripts with Google Cloud credentials. A run must not delete
another run's resources or expose project secrets in tracked files.

## Current controls

| Area | Control |
| :-- | :-- |
| BAR mapping | Validate BAR windows and map only the required regions |
| DMA translation | Reject invalid or non-contiguous device addresses |
| Ring limits | Require nonzero power-of-two ring sizes and bounded queue counts |
| AdminQ waits | Use a time bound and invoke recovery on timeout |
| Timeout cleanup | Preserve buffers that a timed-out command can still access |
| Recovery | Use generation checks and a single active recovery pass |
| RX lengths | Check packet length against device buffer and netbuf capacity |
| Checksum metadata | Validate packet geometry and reject malformed or fragmented offload |
| RX validation | Set `DATA_VALID` only for supported hardware-validated packets |
| Cloud cleanup | Use run-scoped names and labels, teardown, and a leak audit |
| Evidence | Store serial logs in `fossil uv` and link them to tickets |

## Findings and limits

This is a current review, not a claim that every risk is closed.

- Scatter-gather and jumbo support remain deferred. Do not advertise them.
- TSO4 remains deferred until capability gating and wire capture exist.
- The deferred TFB endpoints remain unwired. Host-only parser tests do not
  change the sample's network behavior.
- The current cloud gates are smoke tests. They do not prove every malformed
  device response or every recovery interleaving.
- ARM64 remains outside the current platform scope.

## Review actions

Keep the bounds checks next to the device input that needs them. Add a host
fault-injection test for each new parser or recovery path. Run
`make test-sanitize` after host changes. Run a serial GCP smoke gate after a
production AdminQ or datapath change. Store the result in `fossil uv` and keep
the teardown audit empty.

See [docs/testing.md](testing.md) for the commands and evidence contract. The
Fossil wiki page `Plan-ENA-Parity` records the related tickets and scope
decisions.
