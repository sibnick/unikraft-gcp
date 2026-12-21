# Changelog

This file records the current development snapshot. The `Kraftfile` version is
`0.1.0`. Entries describe code changes and their verification limits.

## 0.1.0 - 2026-12-21

### Added

- **GVE driver lifecycle.** Add PCI probe, AdminQ commands, queue setup,
  reporting, stop, and generation-safe recovery.
- **DQO and GQI datapaths.** Add multi-queue TX and RX rings, RSS steering,
  MSI-X targets, and bounded buffer handling.
- **Checksum offload.** Add partial TX checksums and RX `DATA_VALID` handling
  for DQO and GQI. Both Kconfig switches default to `n`.
- **Host quality gates.** Add `test-sanitize`, `format-check`, and
  `license-check`. Add AdminQ timeout, TFB parser, and response-queue tests.
- **Validation tooling.** Add the raw UDP checksum mode to `gate-rss` and
  require its markers when `UKG_CSUM=1`.
- **Documentation.** Add this README, the changelog, the roadmap, the testing
  guide, and the security audit.

### Known limits

- Scatter-gather TX/RX and jumbo frames remain deferred in ticket
  `9cf4a02096`.
- TSO4 remains deferred in ticket `5010e263e7`.
- TFB `/plaintext`, `/json`, and EPOLLOUT retry remain deferred in ticket
  `ad41ad59dd`. Host-only parser tests do not enable those endpoints.
- The `lib-lwip` pin migration and lwIP-specific ARP synchronization remain
  deferred. The main stack target is `netkraft`.
- ARM64 remains deferred. The current platform target is x86_64 KVM.

### Verified with

- `make test-host`, `make test-sanitize`, `make format-check`,
  `make license-check`, and `make lint`.
- All eight sample defconfig and full-build matrices.
- Host MC boots with four workers.
- GCP checksum run `ukg-1221-192418-2025848` and default AdminQ smoke run
  `ukg-1221-194131-2098498`. Both runs passed teardown and leak audits.

The evidence is stored in `fossil uv` under `reports/`. The Fossil wiki page
`Plan-ENA-Parity` links the completed tickets and the current plan.
