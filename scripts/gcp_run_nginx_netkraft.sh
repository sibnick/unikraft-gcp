#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# NetKraft nginx smoke gate on Google Cloud gVNIC (ticket c58abf025418).
# The target is net-stack/samples/nginx-gcp. It uses the NetKraft POSIX
# stack and a polled gVNIC RX path. No lwIP sample or dispatcher thread
# is involved. One Ubuntu client VM fetches GET / with curl.
#
# The gate needs two markers:
#   server: GATE_NETKRAFT_BOOT_PASS
#     NetKraft initialized the gVNIC device and IPv4 stack.
#   client: GATE_NGINX_SMOKE_PASS status=200 marker=ok
#     nginx returned the expected page through NetKraft.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

# shellcheck source=./lib/gcp_lib.sh
source "${SCRIPT_DIR}/lib/gcp_lib.sh"

if [ -f "${ROOT_DIR}/.env" ]; then
    # shellcheck source=/dev/null
    source "${ROOT_DIR}/.env"
fi

GCP_PROJECT="${GCP_PROJECT:-$(gcloud config get-value project 2>/dev/null || true)}"
GCP_ZONE="${GCP_ZONE:-$(gcloud config get-value compute/zone 2>/dev/null || true)}"
UKG_RUN="${1:-${UKG_RUN:-$(ukg_default_run_id)}}"
ukg_validate_run_id "${UKG_RUN}"

# The run uploads a disk image to Cloud Storage. Require the bucket
# before any billable call. Same rule as the other run scripts.
if [ -z "${GCP_BUCKET:-}" ]; then
    echo "[ERROR] GCP_BUCKET is not set." >&2
    echo "[ERROR] The run uploads a disk image." >&2
    echo "[ERROR] Set GCP_BUCKET in .env." >&2
    exit 1
fi

# Locate the NetKraft sample. NETSTACK_ROOT can select an isolated
# per-ticket checkout. The default works in the sibling main layout.
if [ -z "${NETSTACK_ROOT:-}" ]; then
    for candidate in "${ROOT_DIR}/../net-stack" "${ROOT_DIR}/../../net-stack"; do
        if [ -d "${candidate}/samples/nginx-gcp" ]; then
            NETSTACK_ROOT="$(realpath "${candidate}")"
            break
        fi
    done
fi
if [ -z "${NETSTACK_ROOT:-}" ] || [ ! -d "${NETSTACK_ROOT}/samples/nginx-gcp" ]; then
    echo "[ERROR] Set NETSTACK_ROOT to a net-stack checkout with samples/nginx-gcp." >&2
    exit 1
fi
APP_DIR="${NETSTACK_ROOT}/samples/nginx-gcp"
INITRD="${APP_DIR}/initrd.cpio"
if [ ! -s "${INITRD}" ] && [ "${UKG_DIAG:-0}" != "1" ]; then
    echo "[ERROR] ${INITRD} is missing or empty." >&2
    echo "[ERROR] Run samples/nginx-gcp/build_initrd.sh first." >&2
    exit 1
fi

# This gate uses NetKraft with polled gVNIC RX. Reject a config that
# would silently select lwIP or the APIC/dispatcher path.
DEFCONFIG="${APP_DIR}/defconfig"
if [ ! -f "${DEFCONFIG}" ]; then
    echo "[ERROR] ${DEFCONFIG} is missing." >&2
    exit 1
fi
for required in CONFIG_LIBGVE=y CONFIG_LIBNETKRAFT=y; do
    if ! grep -q "^${required}" "${DEFCONFIG}"; then
        echo "[ERROR] ${DEFCONFIG} lacks ${required}." >&2
        exit 1
    fi
done
if grep -q "^CONFIG_LIBLWIP=y" "${DEFCONFIG}"; then
    echo "[ERROR] ${DEFCONFIG} enables lwIP. This gate requires NetKraft." >&2
    exit 1
fi
if grep -q "^CONFIG_LIBUKINTCTLR_APIC=y" "${DEFCONFIG}"; then
    echo "[ERROR] ${DEFCONFIG} enables APIC. This gate requires polled RX." >&2
    exit 1
fi
export GCP_ROOT="${GCP_ROOT:-${ROOT_DIR}}"
export UK_ROOT="${UK_ROOT:-${ROOT_DIR}/.unikraft/unikraft}"
export UKG_RUN

# gVNIC is the default NIC on third generation machine sizes and newer
# (Path B). The gate uses the same c3-standard-4 size that the RSS and
# MC gates proved. The client is a cheap e2 host: curl ships with the
# Ubuntu GCE image.
UKG_BENCH="${UKG_BENCH:-0}"
if [ "${UKG_BENCH}" != "0" ] && [ "${UKG_BENCH}" != "1" ]; then
    echo "[ERROR] UKG_BENCH must be 0 or 1." >&2
    exit 2
fi
UKG_DIAG="${UKG_DIAG:-0}"
if [ "${UKG_DIAG}" != "0" ] && [ "${UKG_DIAG}" != "1" ]; then
    echo "[ERROR] UKG_DIAG must be 0 or 1." >&2
    exit 2
fi
if [ "${UKG_DIAG}" = "1" ] && [ "${UKG_BENCH}" != "1" ]; then
    echo "[ERROR] UKG_DIAG requires UKG_BENCH=1." >&2
    exit 2
fi
export NETKRAFT_DIAG=0
MACHINE_TYPE="${MACHINE_TYPE:-c3-standard-4}"
if [ "${UKG_BENCH}" = "1" ]; then
    CLIENT_MACHINE="${UKG_CLIENT_MACHINE:-c3-standard-4}"
    if [ "${UKG_DIAG}" = "1" ]; then
        export ROOTFS_DIR="${APP_DIR}/diag-rootfs"
        export NETKRAFT_DIAG=1
        export UK_BUILD="${APP_DIR}/build-diag"
        export UK_CONFIG="${UK_BUILD}/.config"
        # The image builder checks INITRD_SRC before it runs make.
        # Build the diagnostic archive first instead of removing it.
        "${APP_DIR}/build_initrd.sh"
    else
        export ROOTFS_DIR="${APP_DIR}/bench-rootfs"
    fi
else
    CLIENT_MACHINE="${UKG_CLIENT_MACHINE:-e2-small}"
fi
WRK_THREADS="${UKG_WRK_THREADS:-8}"
WRK_CONNS="${UKG_WRK_CONNS:-256}"
WRK_DURATION="${UKG_WRK_DURATION:-45}"
WRK_WARM="${UKG_WRK_WARM:-15}"
WRK_COOLDOWN="${UKG_WRK_COOLDOWN:-30}"
WRK_TIMEOUT="${UKG_WRK_TIMEOUT:-2s}"
if ! printf '%s\n' "${WRK_TIMEOUT}" | grep -Eq '^[0-9]+[smh]$'; then
    echo "[ERROR] UKG_WRK_TIMEOUT must use s, m, or h units." >&2
    exit 2
fi
WRK_VERSION="${UKG_WRK_VERSION:-4.1.0-4build2}"
UBUNTU_FAMILY="${UKG_UBUNTU_FAMILY:-ubuntu-2404-lts-amd64}"
UBUNTU_PROJECT="${UKG_UBUNTU_PROJECT:-ubuntu-os-cloud}"
UBUNTU_IMAGE="${UKG_UBUNTU_IMAGE:-}"

# If UKG_UBUNTU_IMAGE is not set, resolve the latest image from the family.
# This records the exact base image version for the run.
if [ -z "${UBUNTU_IMAGE}" ] && command -v gcloud >/dev/null 2>&1; then
    RESOLVED_IMAGE="$(gcloud compute images describe-from-family "${UBUNTU_FAMILY}" --project="${UBUNTU_PROJECT}" --format="value(name)" 2>/dev/null || true)"
    if [ -n "${RESOLVED_IMAGE}" ]; then
        UBUNTU_IMAGE="${RESOLVED_IMAGE}"
    fi
fi

# Pinned guest package version for the smoke client and libcurl.
# The install branch runs only when the image ships no curl, so
# pinning never fights a preinstalled newer curl. Sibling package
# libcurl4t64 must match the curl version. The defaults are Ubuntu
# 24.04 LTS (noble) release versions. Update them together with
# UKG_UBUNTU_FAMILY, or pass a per-run override. The client prints
# the installed version to the serial log, so the stored evidence
# names the exact package. Acquire::Retries keeps a flaky apt mirror
# from failing the gate after billable time.
# Tickets 1a21e263ad and ca3a596670.
CURL_VERSION="${UKG_CURL_VERSION:-8.5.0-2ubuntu10}"
LIBCURL_VERSION="${UKG_LIBCURL_VERSION:-${CURL_VERSION}}"

SRV_NAME="${UKG_RUN}-srv"
CLI_NAME="${UKG_RUN}-cli"
SRV_IMG="${UKG_RUN}-srv-img"
FIREWALL_NAME="${UKG_RUN}-allow-internal"

# IP plan for the run subnet, same contract as the A3 and C1 scripts.
SRV_IP="${UKG_SRV_IP:-10.150.0.10}"
CLI_IP="${UKG_CLI_IP:-10.150.0.11}"
NETMASK="${UKG_NETMASK:-20}"
GATEWAY="${UKG_GATEWAY:-10.150.0.1}"
SUBNET="${UKG_SUBNET:-10.150.0.0/20}"

# Marker the client greets in the served page. Keep in sync with
# samples/nginx-gcp/rootfs/nginx/html/index.html.
SMOKE_MARKER="Unikraft nginx on Google Cloud"

SRV_LOG="$(ukg_mk_serial_log "${UKG_RUN}-srv")"
CLI_LOG="$(ukg_mk_serial_log "${UKG_RUN}-cli")"
COMBINED_LOG="$(ukg_mk_serial_log "${UKG_RUN}")"

# Client startup script, rendered below and passed through instance
# metadata. The helper places it in the private per-user log
# directory.
CLI_SCRIPT="$(ukg_mk_startup_script "${UKG_RUN}" cli)"

# Evidence contract wiring, same as the other run scripts.
# shellcheck disable=SC2034
if [ "${UKG_BENCH}" = "1" ]; then
    if [ "${UKG_DIAG}" = "1" ]; then
        UKG_GATE="NGINX_NETKRAFT_DIAG"
    else
        UKG_GATE="NGINX_NETKRAFT_BENCH"
    fi
else
    UKG_GATE="NGINX_NETKRAFT"
fi
# shellcheck disable=SC2034
UKG_EVIDENCE_LOG="${COMBINED_LOG}"
UKG_TICKET="${UKG_TICKET:-c58abf025418}"

if [ -z "${GCP_PROJECT}" ] || [ -z "${GCP_ZONE}" ]; then
    echo "[ERROR] GCP_PROJECT and GCP_ZONE must be set." >&2
    exit 1
fi

echo "=================================================="
if [ "${UKG_BENCH}" = "1" ]; then
    echo "NetKraft nginx on GCP gVNIC wrk Benchmark Run"
else
    echo "NetKraft nginx on GCP gVNIC Smoke Gate Run"
fi
echo "Project:      ${GCP_PROJECT}"
echo "Zone:         ${GCP_ZONE}"
echo "Machine Type: ${MACHINE_TYPE} (client: ${CLIENT_MACHINE})"
echo "Run ID:       ${UKG_RUN}"
echo "Server:       ${SRV_NAME} (${SRV_IP}/${NETMASK}) image: ${SRV_IMG}"
echo "Client:       ${CLI_NAME} (${CLI_IP})"
echo "Gateway:      ${GATEWAY}"
echo "Subnet:       ${SUBNET}"
echo "Image:        family=${UBUNTU_FAMILY} project=${UBUNTU_PROJECT} image=${UBUNTU_IMAGE:-latest}"
echo "Packages:     curl=${CURL_VERSION} libcurl4t64=${LIBCURL_VERSION}"
if [ "${UKG_BENCH}" = "1" ]; then
    echo "wrk:          -t${WRK_THREADS} -c${WRK_CONNS} -d${WRK_DURATION}s --latency --timeout ${WRK_TIMEOUT}"
    if [ "${UKG_DIAG}" = "1" ]; then
        echo "Diagnostic:   NETKRAFT_DIAG=1, ROOTFS_DIR=${ROOTFS_DIR}"
    fi
fi
echo "Logs:         ${SRV_LOG} ${CLI_LOG} ${COMBINED_LOG}"
echo "=================================================="

# Install the teardown trap before the first resource create. The
# image build below already creates billable objects. Export KEEP_RES=1
# to keep resources and print the teardown command.
ukg_install_teardown_trap

# 1. Target image: the NetKraft nginx unikernel plus its initrd module.
# gve.intr=0 keeps the initial smoke run on the polled RX path. The
# sample's runtime.d seeds the GCP gateway and peer ARP entries itself.
echo "[INFO] Building server image ${SRV_IMG}..."
"${SCRIPT_DIR}/gcp_build_image.sh" "${APP_DIR}" "${SRV_IMG}" \
    "unikraft gve.intr=0 --" "${INITRD}"

# Re-check the generated .config: gcp_build_image.sh keeps an existing
# .config, so the tracked defconfig alone does not prove what was built.
BUILT_CONFIG="${UK_BUILD:-${APP_DIR}/build}/.config"
if [ ! -f "${BUILT_CONFIG}" ]; then
    BUILT_CONFIG="${APP_DIR}/.config"
fi
if [ -f "${BUILT_CONFIG}" ]; then
    if grep -q "^CONFIG_LIBLWIP=y" "${BUILT_CONFIG}"; then
        echo "[ERROR] The built kernel carries lwIP." >&2
        exit 1
    fi
    if grep -q "^CONFIG_LIBUKINTCTLR_APIC=y" "${BUILT_CONFIG}"; then
        echo "[ERROR] The built kernel carries APIC; polled RX was required." >&2
        exit 1
    fi
    if ! grep -q "^CONFIG_LIBGVE=y" "${BUILT_CONFIG}" || \
       ! grep -q "^CONFIG_LIBNETKRAFT=y" "${BUILT_CONFIG}"; then
        echo "[ERROR] The built kernel lacks gVNIC or NetKraft." >&2
        exit 1
    fi
fi

# 2. Render the client startup script. The benchmark path uses wrk with
# the ticket's warmup, cooldown, and measured profile.
if [ "${UKG_BENCH}" = "1" ]; then
cat >"${CLI_SCRIPT}" <<'CLI_EOF'
#!/bin/bash
# NetKraft nginx wrk benchmark client for GCP gVNIC (run @@RUN@@).
exec > /dev/console 2>&1
echo "NGINXBENCH start run=@@RUN@@ target=@@TARGET@@ threads=@@THREADS@@ connections=@@CONNS@@ duration=@@DURATION@@s"
TARGET="@@TARGET@@"
PORT=80
READY=0
for i in $(seq 1 90); do
    if timeout 2 bash -c "exec 3<>/dev/tcp/${TARGET}/${PORT}" 2>/dev/null; then
        READY=1
        break
    fi
    sleep 2
done
if [ "${READY}" != "1" ]; then
    echo "GATE_NGINX_BENCH_FAIL: target ${TARGET} port ${PORT} never accepted a connection"
    poweroff
    exit 1
fi
export DEBIAN_FRONTEND=noninteractive
if ! apt-get update -qq -o Acquire::Retries=5; then
    echo "GATE_NGINX_BENCH_FAIL: apt-get update failed"
    poweroff
    exit 1
fi
if ! apt-get install -y -qq -o Acquire::Retries=5 "wrk=@@WRK_VERSION@@"; then
    echo "GATE_NGINX_BENCH_FAIL: could not install pinned wrk=@@WRK_VERSION@@"
    poweroff
    exit 1
fi
dpkg-query -W -f='PKG wrk ${Version}\n' wrk
echo "WRK_WARM_BEGIN"
wrk -t4 -c@@CONNS@@ -d@@WARM@@s --timeout @@TIMEOUT@@ "http://${TARGET}:${PORT}/" 2>&1 | tee /tmp/ukg-warm.txt
echo "WRK_WARM_END"
sleep @@COOLDOWN@@
echo "WRK_MEASURE_BEGIN"
DIAG_SAMPLE_PID=""
if [ "@@DIAG@@" = "1" ] && command -v vmstat >/dev/null 2>&1; then
    vmstat 1 60 > /tmp/ukg-vmstat.txt 2>&1 &
    DIAG_SAMPLE_PID=$!
fi
wrk -t@@THREADS@@ -c@@CONNS@@ -d@@DURATION@@s --latency --timeout @@TIMEOUT@@ "http://${TARGET}:${PORT}/" 2>&1 | tee /tmp/ukg-wrk-report.txt
if [ -n "${DIAG_SAMPLE_PID}" ]; then
    kill "${DIAG_SAMPLE_PID}" 2>/dev/null || true
    wait "${DIAG_SAMPLE_PID}" 2>/dev/null || true
    cat /tmp/ukg-vmstat.txt
fi
if [ "@@DIAG@@" = "1" ]; then
    cat /proc/loadavg
fi
echo "WRK_MEASURE_END"
RPS=$(awk '/Requests\/sec:/ { v=$2 } END { print v }' /tmp/ukg-wrk-report.txt)
if ! printf '%s' "${RPS}" | grep -Eq '^[0-9]+(\.[0-9]+)?$'; then
    echo "GATE_NGINX_BENCH_FAIL: no Requests/sec value in the wrk report"
elif grep -E 'Socket errors:' /tmp/ukg-wrk-report.txt | grep -q '[1-9]'; then
    echo "GATE_NGINX_BENCH_FAIL: wrk reported socket errors"
elif grep -q 'Non-2xx responses:' /tmp/ukg-wrk-report.txt; then
    echo "GATE_NGINX_BENCH_FAIL: wrk reported non-2xx responses"
else
    echo "GATE_NGINX_BENCH_PASS requests_sec=${RPS}"
fi
poweroff
CLI_EOF
else
# 2. Render the curl client startup script. It is the nginx smoke
# client from ticket 4ecf9dcedf, unchanged: HTTP 200 plus the test page
# marker is GATE_NGINX_SMOKE_PASS.
cat >"${CLI_SCRIPT}" <<'CLI_EOF'
#!/bin/bash
# NetKraft nginx smoke client for GCP gVNIC (run @@RUN@@). Ticket c58abf025418.
exec > /dev/console 2>&1
echo "NGINXSMOKE start run=@@RUN@@ target=@@TARGET@@"
GCP_IMAGE="unknown"
if command -v curl >/dev/null 2>&1; then
    GCP_IMAGE="$(curl -s -H "Metadata-Flavor: Google" http://metadata.google.internal/computeMetadata/v1/instance/image 2>/dev/null || echo "unknown")"
elif command -v wget >/dev/null 2>&1; then
    GCP_IMAGE="$(wget -qO- --header="Metadata-Flavor: Google" http://metadata.google.internal/computeMetadata/v1/instance/image 2>/dev/null || echo "unknown")"
fi
OS_RELEASE="unknown"
if [ -f /etc/os-release ]; then
    OS_RELEASE="$(. /etc/os-release && echo "${VERSION:-unknown}")"
fi
echo "BASE_IMAGE family=@@UBUNTU_FAMILY@@ project=@@UBUNTU_PROJECT@@ image=@@UBUNTU_IMAGE@@ actual=${GCP_IMAGE} os=${OS_RELEASE}"
TARGET="@@TARGET@@"
MARKER="@@MARKER@@"
PORT=80
READY=0
for i in $(seq 1 90); do
    if timeout 2 bash -c "exec 3<>/dev/tcp/${TARGET}/${PORT}" 2>/dev/null; then
        READY=1
        break
    fi
    sleep 2
done
if [ "${READY}" != "1" ]; then
    echo "GATE_NGINX_SMOKE_FAIL: target ${TARGET} port ${PORT} never accepted a connection"
    poweroff
    exit 1
fi
if ! command -v curl >/dev/null 2>&1; then
    export DEBIAN_FRONTEND=noninteractive
    if ! apt-get update -qq -o Acquire::Retries=5 ||
       ! apt-get install -y -qq -o Acquire::Retries=5 "curl=@@CURL_VERSION@@" "libcurl4t64=@@LIBCURL_VERSION@@"; then
        echo "GATE_NGINX_SMOKE_FAIL: could not install pinned curl=@@CURL_VERSION@@ libcurl4t64=@@LIBCURL_VERSION@@. Set UKG_CURL_VERSION to a version this image offers."
        poweroff
        exit 1
    fi
fi
dpkg-query -W -f='PKG curl ${Version}\n' curl
dpkg-query -W -f='PKG libcurl4t64 ${Version}\n' libcurl4t64 2>/dev/null || true
STATUS1="$(curl -sS -m 10 -o /tmp/ukg-body-1 -w '%{http_code}' "http://${TARGET}:${PORT}/" 2>/dev/null || echo 000)"
echo "NGINX_SMOKE_RESULT status=${STATUS1}"
echo "NGINX_BODY_BEGIN"
head -c 600 /tmp/ukg-body-1 2>/dev/null
echo ""
echo "NGINX_BODY_END"
MARK=missing
if grep -q "${MARKER}" /tmp/ukg-body-1 2>/dev/null; then
    MARK=ok
fi
STATUS2="$(curl -sS -m 10 -o /dev/null -w '%{http_code}' "http://${TARGET}:${PORT}/" 2>/dev/null || echo 000)"
STATUS404="$(curl -sS -m 10 -o /dev/null -w '%{http_code}' "http://${TARGET}:${PORT}/missing-page" 2>/dev/null || echo 000)"
if [ "${STATUS1}" = "200" ] && [ "${MARK}" = "ok" ]; then
    echo "GATE_NGINX_SMOKE_PASS status=${STATUS1} marker=${MARK} conn2=${STATUS2} http404=${STATUS404}"
else
    echo "GATE_NGINX_SMOKE_FAIL status=${STATUS1} marker=${MARK} conn2=${STATUS2} http404=${STATUS404}"
fi
poweroff
CLI_EOF
fi
sed -i \
    -e "s|@@RUN@@|$(ukg_escape_sed "${UKG_RUN}")|g" \
    -e "s|@@TARGET@@|$(ukg_escape_sed "${SRV_IP}")|g" \
    -e "s|@@MARKER@@|$(ukg_escape_sed "${SMOKE_MARKER}")|g" \
    -e "s|@@CURL_VERSION@@|$(ukg_escape_sed "${CURL_VERSION}")|g" \
    -e "s|@@LIBCURL_VERSION@@|$(ukg_escape_sed "${LIBCURL_VERSION}")|g" \
    -e "s|@@UBUNTU_FAMILY@@|$(ukg_escape_sed "${UBUNTU_FAMILY}")|g" \
    -e "s|@@UBUNTU_PROJECT@@|$(ukg_escape_sed "${UBUNTU_PROJECT}")|g" \
    -e "s|@@UBUNTU_IMAGE@@|$(ukg_escape_sed "${UBUNTU_IMAGE}")|g" \
    -e "s|@@THREADS@@|$(ukg_escape_sed "${WRK_THREADS}")|g" \
    -e "s|@@CONNS@@|$(ukg_escape_sed "${WRK_CONNS}")|g" \
    -e "s|@@DURATION@@|$(ukg_escape_sed "${WRK_DURATION}")|g" \
    -e "s|@@WARM@@|$(ukg_escape_sed "${WRK_WARM}")|g" \
    -e "s|@@COOLDOWN@@|$(ukg_escape_sed "${WRK_COOLDOWN}")|g" \
    -e "s|@@WRK_VERSION@@|$(ukg_escape_sed "${WRK_VERSION}")|g" \
    -e "s|@@TIMEOUT@@|$(ukg_escape_sed "${WRK_TIMEOUT}")|g" \
    -e "s|@@DIAG@@|$(ukg_escape_sed "${UKG_DIAG}")|g" \
    "${CLI_SCRIPT}"

# 3. Internal firewall rule. Open only what the gate needs: TCP 80 for
# the GET, ICMP for debug. Source range is the run subnet.
if ! gcloud compute firewall-rules describe "${FIREWALL_NAME}" --project="${GCP_PROJECT}" &>/dev/null; then
    echo "[INFO] Creating internal firewall rule ${FIREWALL_NAME}..."
    gcloud compute firewall-rules create "${FIREWALL_NAME}" \
        --project="${GCP_PROJECT}" \
        --network=default \
        --direction=INGRESS \
        --allow=icmp,tcp:80 \
        --source-ranges="${SUBNET}" \
        --target-tags=ukg-vm
    # Firewall rules support no labels (verified on SDK 591.0.0). The
    # teardown delete filter covers this rule through the anchored
    # name branch. Ticket 3a59523e76.
fi

ZONE_LIST="$(ukg_zone_list)"

# 4. Delete existing instances if present in any candidate zone
# (rerunnable requirement).
for z in ${ZONE_LIST}; do
    if gcloud compute instances describe "${SRV_NAME}" --zone="${z}" --project="${GCP_PROJECT}" &>/dev/null; then
        echo "[INFO] Instance ${SRV_NAME} already exists in ${z}. Deleting..."
        gcloud compute instances delete "${SRV_NAME}" --zone="${z}" --project="${GCP_PROJECT}" --quiet
    fi
    if gcloud compute instances describe "${CLI_NAME}" --zone="${z}" --project="${GCP_PROJECT}" &>/dev/null; then
        echo "[INFO] Instance ${CLI_NAME} already exists in ${z}. Deleting..."
        gcloud compute instances delete "${CLI_NAME}" --zone="${z}" --project="${GCP_PROJECT}" --quiet
    fi
done

# Create helper for the target VM. The NIC is an explicit GVNIC with
# no address: third generation sizes default to gVNIC anyway, and the
# flag records the intent in the instance spec. The gVNIC device is
# 1ae0:0042, which the gve driver binds.
ukg_nginx_gve_create_srv() {
    local z="$1"
    gcloud compute instances create "${SRV_NAME}" \
        --zone="${z}" \
        --project="${GCP_PROJECT}" \
        --machine-type="${MACHINE_TYPE}" \
        --boot-disk-type=pd-balanced \
        --network-interface="nic-type=GVNIC,no-address,private-network-ip=${SRV_IP}" \
        --image="${SRV_IMG}" \
        --tags=ukg-vm \
        --labels="run=${UKG_RUN}"
}

# Create helper for the client VM. It may need to install curl through
# apt, so it takes an external IPv4 like the nginx and C1 clients.
# Canonical's GCE Ubuntu mirrors are public-internet, not
# Google-internal. Our own firewall rules stay internal-only; the
# ukg-vm tag matches no public ingress rule.
ukg_nginx_gve_create_cli() {
    local z="$1"
    local image_args=()
    if [ -n "${UBUNTU_IMAGE}" ]; then
        image_args=(--image="${UBUNTU_IMAGE}" --image-project="${UBUNTU_PROJECT}")
    else
        image_args=(--image-family="${UBUNTU_FAMILY}" --image-project="${UBUNTU_PROJECT}")
    fi
    gcloud compute instances create "${CLI_NAME}" \
        --zone="${z}" \
        --project="${GCP_PROJECT}" \
        --machine-type="${CLIENT_MACHINE}" \
        --boot-disk-type=pd-balanced \
        --network-interface="nic-type=GVNIC,private-network-ip=${CLI_IP}" \
        "${image_args[@]}" \
        --metadata-from-file="startup-script=${CLI_SCRIPT}" \
        --tags=ukg-vm \
        --labels="run=${UKG_RUN}"
}

# 5. Launch both instances in the candidate zone.
SELECTED_ZONE=""
for z in ${ZONE_LIST}; do
    echo "[INFO] Attempting to launch VM pair in zone ${z}..."
    if ukg_nginx_gve_create_srv "${z}"; then

        sleep 8

        if ukg_nginx_gve_create_cli "${z}"; then
            SELECTED_ZONE="${z}"
            GCP_ZONE="${z}"
            break
        else
            # A create can report failure after the instance actually
            # exists. Re-describe the client for an orphan before the
            # cleanup and the next zone. Ticket 021cb7256c.
            echo "[WARN] Client creation failed in ${z}. Checking for an orphan client..."
            if gcloud compute instances describe "${CLI_NAME}" --zone="${z}" --project="${GCP_PROJECT}" &>/dev/null; then
                echo "[WARN] Orphan client ${CLI_NAME} found in ${z}. Deleting..."
                gcloud compute instances delete "${CLI_NAME}" --zone="${z}" --project="${GCP_PROJECT}" --quiet \
                    || echo "[WARN] Orphan client delete failed. Teardown later with: ${SCRIPT_DIR}/gcp_teardown.sh ${UKG_RUN}" >&2
            fi
            echo "[WARN] Cleaning up server ${SRV_NAME} in ${z}..."
            gcloud compute instances delete "${SRV_NAME}" --zone="${z}" --project="${GCP_PROJECT}" --quiet \
                || echo "[WARN] Server cleanup delete failed. Teardown later with: ${SCRIPT_DIR}/gcp_teardown.sh ${UKG_RUN}" >&2
        fi
    else
        echo "[WARN] Server creation failed in ${z}. Checking for an orphan server..."
        if gcloud compute instances describe "${SRV_NAME}" --zone="${z}" --project="${GCP_PROJECT}" &>/dev/null; then
            echo "[WARN] Orphan server ${SRV_NAME} found in ${z}. Deleting..."
            gcloud compute instances delete "${SRV_NAME}" --zone="${z}" --project="${GCP_PROJECT}" --quiet \
                || echo "[WARN] Orphan server delete failed. Teardown later with: ${SCRIPT_DIR}/gcp_teardown.sh ${UKG_RUN}" >&2
        fi
    fi
    echo "[WARN] Failed to launch VM pair in ${z}, trying next zone..."
done

if [ -z "${SELECTED_ZONE}" ]; then
    echo "[ERROR] Could not launch VM pair in any candidate zone." >&2
    exit 1
fi

# The metadata now lives in the instance specs. The local copy is no
# longer needed.
rm -f "${CLI_SCRIPT}"

echo "[INFO] Both instances launched in ${GCP_ZONE}."
echo "[INFO] Polling serial console output for the NetKraft gate markers..."

# The server must prove NetKraft initialization. The client must prove
# HTTP 200 with the expected page. A stray marker cannot pass.
ukg_nginx_netkraft_verdict() {
    grep -q "GATE_NETKRAFT_BOOT_PASS" "${SRV_LOG}" 2>/dev/null || return 1
    if [ "${UKG_BENCH}" = "1" ]; then
        grep -q "GATE_NGINX_BENCH_PASS" "${CLI_LOG}" 2>/dev/null || return 1
    else
        grep -q "GATE_NGINX_SMOKE_PASS status=200 marker=ok" "${CLI_LOG}" 2>/dev/null || return 1
    fi
    if grep -q "GATE_FAIL" "${CLI_LOG}" 2>/dev/null; then
        return 1
    fi
    if grep -q "GATE_FAIL" "${SRV_LOG}" 2>/dev/null; then
        return 1
    fi
    if grep -q "GATE_NGINX_SMOKE_FAIL\|GATE_NGINX_BENCH_FAIL" "${CLI_LOG}" 2>/dev/null; then
        return 1
    fi
    return 0
}

GATE_PASS=0

# Poll budget: client boot, target boot plus nginx start from the
# initrd, the curl checks, and the serial propagation. Same budget as
# the nginx gate.
for i in $(seq 1 120); do
    sleep 3

    ukg_serial_capture "${SRV_NAME}" "${SRV_LOG}" || true

    ukg_serial_capture "${CLI_NAME}" "${CLI_LOG}" || true

    if ukg_nginx_netkraft_verdict; then
        GATE_PASS=1
        echo ""
        echo "[SUCCESS] NetKraft and nginx gate markers detected after attempt ${i}!"
        break
    fi

    # A client FAIL marker is final: the client prints it and powers
    # off. Stop the poll early so the run reports fast on failure.
    if grep -q "GATE_NGINX_SMOKE_FAIL\|GATE_NGINX_BENCH_FAIL" "${CLI_LOG}" 2>/dev/null; then
        echo ""
        echo "[WARN] Client reported a gate failure. Stopping the poll."
        break
    fi

    echo -n "."
done
echo ""

# Final capture before the verdict. A failure marker can appear after
# the pass marker, so re-read the logs and re-evaluate. The combined
# evidence log then also carries the final state. Ticket 06ea1706a7.
if [ "${GATE_PASS}" -eq 1 ]; then
    sleep 3
    ukg_serial_capture "${SRV_NAME}" "${SRV_LOG}" || true
    ukg_serial_capture "${CLI_NAME}" "${CLI_LOG}" || true
    GATE_PASS=0
    if ukg_nginx_netkraft_verdict; then
        GATE_PASS=1
    fi
fi

# Combine logs for the evidence contract. The teardown trap stores the
# file as reports/<run-id>-serial.log in fossil uv after the leak
# audit. Ticket c16353731a.
{
    echo "=== SERVER SERIAL CONSOLE OUTPUT (${SRV_NAME}, target: NetKraft nginx on gVNIC) ==="
    cat "${SRV_LOG}" 2>/dev/null || true
    echo ""
    echo "=== CLIENT SERIAL CONSOLE OUTPUT (${CLI_NAME}) ==="
    cat "${CLI_LOG}" 2>/dev/null || true
} > "${COMBINED_LOG}"
echo "[INFO] Combined evidence log: ${COMBINED_LOG}"

echo "--- Server Serial Console Output ---"
cat "${SRV_LOG}" 2>/dev/null || true
echo "------------------------------------"

echo "--- Client Serial Console Output ---"
cat "${CLI_LOG}" 2>/dev/null || true
echo "------------------------------------"

if [ "${GATE_PASS}" -eq 1 ]; then
    echo "[PASS] Gate ${UKG_GATE} completed successfully."
    exit 0
else
    echo "[FAIL] Missing ${UKG_GATE} markers in serial console output!" >&2
    echo "GATE_PASS=${GATE_PASS}" >&2
    echo "The teardown trap now deletes this run's resources. Export KEEP_RES=1 before the next run to keep them." >&2
    exit 1
fi
