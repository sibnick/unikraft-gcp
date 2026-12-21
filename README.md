# Unikraft on Google Cloud

This repository runs Unikraft unikernels as native Google Cloud VMs. It uses
the KVM platform on x86_64 and the gVNIC driver on third generation and newer
machine sizes. The guest talks to the network device directly. It does not need
Linux.

The main parity target is `netkraft`. The `lib-lwip` pin migration is deferred.

## Current feature matrix

| Area | Status | Notes |
| :-- | :-- | :-- |
| PCI and AdminQ | Supported | Device probe, queue setup, bounded commands, and timeout recovery |
| DQO and GQI | Supported | TX and RX descriptor paths |
| RSS | Supported | Device-configured queue steering |
| MSI-X | Supported | Configurable LCPU targets for DQO RX interrupts |
| Checksum offload | Supported | TX partial checksums and RX validation flags |
| Recovery | Supported | Generation-safe reset and queue rebuild |
| Host quality gates | Supported | Host tests, sanitizers, format check, and license check |
| Scatter-gather and jumbo | Deferred | Ticket `9cf4a02096` |
| TSO4 | Deferred | Ticket `5010e263e7` |
| TFB endpoints | Deferred | Ticket `ad41ad59dd` |
| ARM64 | Deferred | The current target is x86_64 KVM |

Checksum switches default to `n`. Enable `CONFIG_LIBGVE_TX_CHECKSUM` and
`CONFIG_LIBGVE_RX_CHECKSUM` only when you want hardware offload.

## Build a sample

Prepare the pinned core and libraries:

```bash
make prepare
```

Build one sample after generating its configuration:

```bash
make -C samples/httpreply-mc defconfig
make -C samples/httpreply-mc -j"$(nproc)"
```

The root `make build` target builds the core sample set. Generate each
sample's defconfig before a full build matrix.

## Host quality gates

Run the complete host set:

```bash
make test-host
make test-sanitize
make format-check
make license-check
make lint
```

`make test-sanitize` uses ASan and UBSan at `-O0`. The formatter checks the
new host-test sources. The license check covers project-owned C and header
files. See [docs/testing.md](docs/testing.md) for the coverage and limits.

## GCP validation

Copy `.env.example` to `.env` and set the local Google Cloud values. Do not
commit `.env` or any project ID, bucket, or image name.

Run one serial RSS gate:

```bash
UKG_RUN="ukg-$(date +%m%d-%H%M%S)-$$" \
UKG_TICKET=df05a4407d \
UKG_IMAGE_PUSH=1 \
UKG_CSUM=0 \
scripts/gcp_run_rss.sh "$UKG_RUN" 2
```

Use `UKG_CSUM=1` for the seeded UDP checksum gate. The runner builds images,
launches a VM pair, checks the serial markers, tears down resources, and runs
the leak audit. Keep runs serial across checkouts.

## Documentation and evidence

- [docs/roadmap.md](docs/roadmap.md) lists completed phases and deferred work.
- [docs/testing.md](docs/testing.md) describes host and cloud gates.
- [docs/security_audit.md](docs/security_audit.md) records the current threat
  model and controls.
- The Fossil wiki page `Plan-ENA-Parity` holds the current parity plan.
- Validation logs live in `fossil uv` under `reports/`. List them with
  `fossil uv ls -l` and read one with `fossil uv cat reports/<run-id>-serial.log`.

## License

This project uses the BSD-3-Clause license. `make license-check` fails when a
project-owned C or header file lacks the required SPDX identifier.
