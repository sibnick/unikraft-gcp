# Testing

## Host tests

Run the full host set:

```bash
make test-host
make test-sanitize
make format-check
make license-check
make lint
```

`make test-host` runs these groups:

| Group | Coverage |
| :-- | :-- |
| `tests/test_gve.c` | Descriptor layouts, ring accounting, DMA checks, recovery, AdminQ timeout handling, and checksum helpers |
| `tests/test_http_close.c` | HTTP connection close behavior |
| `tests/test_tfb_http.c` | Host-only request parsing, response composition, split reads, and pipelined reads |
| `tests/test_respq.c` | Fixed-pool reuse, queue caps, send order, pool exhaustion, and deep-pipeline flow control |
| Shell tests | Evidence storage, gate logic, and A/B report parsing |

`make test-sanitize` adds ASan and UBSan at `-O0` with frame pointers and debug
information. `make format-check` checks the new host-test sources. The legacy
driver and sample sources are not rewritten in this ticket. `make
license-check` covers project-owned C and header files.

Run the multicore host gate:

```bash
scripts/host_run_mc.sh samples/httpreply-mc 2 60
```

The gate requires four workers online in each KVM boot. It uses KVM when
available and can use single-thread TCG with `UKG_HOST_FORCE_TCG=1`.

## GCP gates

Set the local values in `.env`. Do not commit `.env`.

Run the default AdminQ and RSS smoke gate:

```bash
UKG_RUN="ukg-$(date +%m%d-%H%M%S)-$$" \
UKG_TICKET=df05a4407d \
UKG_IMAGE_PUSH=1 \
UKG_CSUM=0 \
scripts/gcp_run_rss.sh "$UKG_RUN" 2
```

Run the seeded UDP checksum gate:

```bash
UKG_RUN="ukg-$(date +%m%d-%H%M%S)-$$" \
UKG_TICKET=dec38ff6bc \
UKG_IMAGE_PUSH=1 \
UKG_CSUM=1 \
scripts/gcp_run_rss.sh "$UKG_RUN" 2
```

The checksum gate requires `GATE_CSUM_PASS` on both VMs. The normal gate
requires `GATE_RSS_PASS` and `GATE_RSS_TRAFFIC`. A `GATE_FAIL` marker fails the
run. Keep one cloud run at a time.

## Evidence contract

The runner installs its teardown trap before creating resources. It deletes
the instances, images, disks, firewall rules, and storage objects for the run.
It then checks for leaked resources.

Store host logs and cloud serial logs in `fossil uv` under `reports/`:

```bash
fossil uv add /tmp/opencode/host-tests.log --as reports/host-tests.log
fossil uv ls -l
fossil uv cat reports/<run-id>-serial.log
```

Add the gate result and check-in hash to the mapped Fossil ticket. Do not close
a ticket without the stored evidence and a clean leak audit.

## Coverage limits

Host tests do not replace real gVNIC hardware validation. The cloud smoke gates
cover probe, AdminQ, queue creation, RSS, traffic, and the checksum path. They
do not prove scatter-gather, jumbo frames, TSO4, ARM64, or the deferred TFB
endpoints.
