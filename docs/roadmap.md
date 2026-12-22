# Roadmap

## Objective

Bring the GCP gVNIC driver and its validation harness to parity with the ENA
reference where the platforms match. Use the actual GCP mechanisms. Do not
port EC2-only features.

The main TCP/IP stack target is `netkraft`. The `lib-lwip` migration is
deferred. The current platform is x86_64 KVM on Google Cloud.

## Completed phases

| Phase | Status | Work and evidence |
| :-- | :-- | :-- |
| Core pin and compatibility | Complete | `integration/smp-scalability` at `b89b6518ed996b9c0887911c9e5d90f8e6068a74`, with the approved lwIP link-state patch |
| GVE controls and lifecycle | Complete | Queue, RSS, MSI-X, reporting, stop, and recovery operations |
| Reliability and recovery | Complete | Guarded reset, generation-safe cleanup, and queue rebuild |
| AP boot and multicore | Complete | BSP pre-allocation, failed-AP cleanup, and scheduler mapping |
| Checksum offload | Complete | DQO and GQI TX/RX support and `UK_NETDEV_F_PARTIAL_CSUM` reporting |
| Host quality gates | Complete | Sanitizers, format check, license check, AdminQ timeout tests, TFB parser tests, and response-queue tests |
| Documentation | Complete | README, changelog, roadmap, testing guide, and security audit |

The Fossil wiki page `Plan-ENA-Parity` tracks the ticket-level plan. Validation
logs are in `fossil uv` under `reports/`.

## Deferred work

| Item | Ticket | Current decision |
| :-- | :-- | :-- |
| Scatter-gather TX/RX and jumbo frames | `9cf4a02096` | Deferred |
| Capability-gated TSO4 | `5010e263e7` | Deferred until hardware and wire verification exist |
| TFB plaintext, JSON, and EPOLLOUT retry | `ad41ad59dd` | Deferred for `lib-lwip`. Revisit on `netkraft` |
| `lib-lwip` migration and ARP synchronization | Plan scope | Deferred |
| ARM64 | Plan scope | Deferred |

## Next order

1. Keep the current host and cloud gates green after each driver change.
2. Reassess scatter-gather and jumbo support only with a complete buffer and
   completion design.
3. Reassess TSO4 only with capability gating and wire-capture evidence.
4. Revisit TFB endpoints on `netkraft`, not on the deferred lwIP path.

Do not start a cloud run while another run owns resources. Store every serial
log and benchmark result in `fossil uv` under `reports/`.
