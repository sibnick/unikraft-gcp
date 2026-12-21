/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Host unit tests for Google Virtual Ethernet (gVNIC) protocol structures,
 * Admin Queue command builders, GQI/DQO descriptor ring logic, TX free-slot
 * accounting, chain bound checks, RX tailroom decisions, refill doorbell
 * thresholds, the MSI-X marker decision and unwind flags, and the device
 * DMA translation checks.
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <gve.h>
#include <recovery.h>

struct recovery_mock;
struct gve_device {
	struct recovery_mock *mock;
};

/*
 * Struct layout stays verified by the _Static_assert checks in
 * gve.h. They fire at compile time on every build that includes the
 * header, this test included. A runtime copy repeated them without
 * adding coverage. Ticket c1a76baff0 N3.
 */

static void test_adminq_configure_resources(void)
{
	union gve_adminq_command cmd;

	gve_adminq_fill_configure_resources(&cmd, 0x100000ULL, 0x200000ULL,
					    8U, 2U, GVE_DQO_RDA_FORMAT);

	assert(__builtin_bswap32(cmd.opcode) ==
	       GVE_ADMINQ_CONFIGURE_DEVICE_RESOURCES);
	assert(cmd.status == GVE_ADMINQ_COMMAND_UNSET);
	assert(__builtin_bswap64(cmd.configure_device_resources.counter_array) ==
	       0x100000ULL);
	assert(__builtin_bswap64(cmd.configure_device_resources.irq_db_addr) ==
	       0x200000ULL);
	assert(__builtin_bswap32(cmd.configure_device_resources.num_counters) == 8U);
	assert(__builtin_bswap32(cmd.configure_device_resources.num_irq_dbs) == 2U);
	assert(__builtin_bswap32(cmd.configure_device_resources.irq_db_stride) == 64U);
	assert(cmd.configure_device_resources.queue_format == GVE_DQO_RDA_FORMAT);
}

static void test_adminq_create_queues(void)
{
	union gve_adminq_command tx_cmd;
	union gve_adminq_command rx_cmd;

	gve_adminq_fill_create_tx_queue(&tx_cmd, 0U, 0x300000ULL, 0x301000ULL,
					GVE_RAW_ADDRESSING_QPL_ID, 0U,
					0x305000ULL, 1024U, 1024U);

	assert(__builtin_bswap32(tx_cmd.opcode) == GVE_ADMINQ_CREATE_TX_QUEUE);
	assert(__builtin_bswap32(tx_cmd.create_tx_queue.queue_id) == 0U);
	assert(__builtin_bswap64(tx_cmd.create_tx_queue.queue_resources_addr) ==
	       0x300000ULL);
	assert(__builtin_bswap64(tx_cmd.create_tx_queue.tx_ring_addr) ==
	       0x301000ULL);
	assert(__builtin_bswap32(tx_cmd.create_tx_queue.queue_page_list_id) ==
	       GVE_RAW_ADDRESSING_QPL_ID);
	assert(__builtin_bswap32(tx_cmd.create_tx_queue.ntfy_id) == 0U);
	assert(__builtin_bswap64(tx_cmd.create_tx_queue.tx_comp_ring_addr) ==
	       0x305000ULL);
	assert(__builtin_bswap16(tx_cmd.create_tx_queue.tx_ring_size) == 1024U);
	assert(__builtin_bswap16(tx_cmd.create_tx_queue.tx_comp_ring_size) == 1024U);

	gve_adminq_fill_create_rx_queue(&rx_cmd, 0U, 0U, 1U, 0x400000ULL,
					0x401000ULL, 0x410000ULL,
					GVE_RAW_ADDRESSING_QPL_ID,
					1024U, GVE_DEFAULT_RX_BUFFER_SIZE,
					1024U);

	assert(__builtin_bswap32(rx_cmd.opcode) == GVE_ADMINQ_CREATE_RX_QUEUE);
	assert(__builtin_bswap32(rx_cmd.create_rx_queue.queue_id) == 0U);
	assert(__builtin_bswap32(rx_cmd.create_rx_queue.index) == 0U);
	assert(__builtin_bswap32(rx_cmd.create_rx_queue.ntfy_id) == 1U);
	assert(__builtin_bswap64(rx_cmd.create_rx_queue.queue_resources_addr) ==
	       0x400000ULL);
	assert(__builtin_bswap64(rx_cmd.create_rx_queue.rx_desc_ring_addr) ==
	       0x401000ULL);
	assert(__builtin_bswap64(rx_cmd.create_rx_queue.rx_data_ring_addr) ==
	       0x410000ULL);
	assert(__builtin_bswap32(rx_cmd.create_rx_queue.queue_page_list_id) ==
	       GVE_RAW_ADDRESSING_QPL_ID);
	assert(__builtin_bswap16(rx_cmd.create_rx_queue.rx_ring_size) == 1024U);
	assert(__builtin_bswap16(rx_cmd.create_rx_queue.packet_buffer_size) ==
	       GVE_DEFAULT_RX_BUFFER_SIZE);
	assert(__builtin_bswap16(rx_cmd.create_rx_queue.rx_buff_ring_size) == 1024U);
	assert(rx_cmd.create_rx_queue.enable_rsc == 0U);
}

static void test_adminq_report_commands(void)
{
	union gve_adminq_command cmd;

	gve_adminq_fill_report_stats(&cmd, 1544, 0x123456789ULL, 20000);
	assert(__builtin_bswap32(cmd.opcode) == GVE_ADMINQ_REPORT_STATS);
	assert(__builtin_bswap64(cmd.report_stats.stats_report_len) == 1544);
	assert(__builtin_bswap64(cmd.report_stats.stats_report_addr) ==
	       0x123456789ULL);
	assert(__builtin_bswap64(cmd.report_stats.interval) == 20000);

	gve_adminq_fill_report_link_speed(&cmd, 0x987654321ULL);
	assert(__builtin_bswap32(cmd.opcode) == GVE_ADMINQ_REPORT_LINK_SPEED);
	assert(__builtin_bswap64(cmd.report_link_speed.link_speed_address) ==
	       0x987654321ULL);

	assert(gve_stats_report_size(0) == sizeof(struct gve_stats_report));
	assert(gve_stats_report_size(1) == 200);
	assert(gve_stats_report_size(8) == 1544);
}

struct recovery_mock {
	int calls[16];
	int count;
	int fail_at;
};

#define MOCK_RECOVERY_OP(name, id) \
	static int name(struct gve_device *gdev) \
	{ \
		struct recovery_mock *mock = gdev->mock; \
		mock->calls[mock->count++] = id; \
		return mock->fail_at == id ? -ETIMEDOUT : 0; \
	}

MOCK_RECOVERY_OP(mock_save, 1)
MOCK_RECOVERY_OP(mock_reset_wait, 2)
MOCK_RECOVERY_OP(mock_free, 3)
MOCK_RECOVERY_OP(mock_reinit, 4)
MOCK_RECOVERY_OP(mock_configure, 5)
MOCK_RECOVERY_OP(mock_msix_probe, 6)
MOCK_RECOVERY_OP(mock_msix_configure, 7)
MOCK_RECOVERY_OP(mock_recreate, 8)
MOCK_RECOVERY_OP(mock_start, 9)

static void test_recovery_coordinator(void)
{
	struct recovery_mock mock;
	struct gve_device dev;
	struct gve_recovery_ops ops = {
		.save = mock_save,
		.reset_wait = mock_reset_wait,
		.free_resources = mock_free,
		.reinit = mock_reinit,
		.configure = mock_configure,
		.msix_probe = mock_msix_probe,
		.msix_configure = mock_msix_configure,
		.recreate = mock_recreate,
		.start = mock_start,
	};
	int active = 0;
	int recovery_rc = 0;
	uint32_t generation = 10;
	int i;

	memset(&mock, 0, sizeof(mock));
	dev.mock = &mock;
	assert(gve_recovery_run(&ops, &dev, &active, &generation,
				&recovery_rc, 1) == 0);
	assert(mock.count == 9);
	for (i = 0; i < mock.count; i++)
		assert(mock.calls[i] == i + 1);
	assert(generation == 11);
	assert(active == 0);
	assert(recovery_rc == 0);

	active = 1;
	mock.count = 0;
	assert(gve_recovery_run(&ops, &dev, &active, &generation,
				&recovery_rc, 1) == -EBUSY);
	assert(mock.count == 0);
	active = 0;

	mock.fail_at = 2;
	mock.count = 0;
	generation = 20;
	assert(gve_recovery_run(&ops, &dev, &active, &generation,
				&recovery_rc, 1) == -ETIMEDOUT);
	assert(generation == 20);
	assert(active == 0);
	assert(recovery_rc == -ETIMEDOUT);
	assert(mock.count == 2);

	mock.fail_at = 6;
	mock.count = 0;
	generation = 30;
	assert(gve_recovery_run(&ops, &dev, &active, &generation,
				&recovery_rc, 1) == -ETIMEDOUT);
	assert(generation == 31);
	assert(mock.count == 6);
	assert(recovery_rc == -ETIMEDOUT);

	mock.fail_at = 0;
	mock.count = 0;
	assert(gve_recovery_run(&ops, &dev, &active, &generation,
				&recovery_rc, 0) == 0);
	assert(mock.count == 8);
}

static void test_recovery_guard(void)
{
	int active = 0;
	uint32_t before = 7;
	uint32_t after = 8;

	assert(gve_recovery_enter(&active) == 0);
	assert(active == 1);
	assert(gve_recovery_enter(&active) != 0);
	gve_recovery_exit(&active);
	assert(active == 0);
	assert(gve_recovery_enter(&active) == 0);
	gve_recovery_exit(&active);
	assert(!gve_recovery_generation_changed(before, before));
	assert(gve_recovery_generation_changed(before, after));
}

struct adminq_wait_mock {
	uint32_t events[4];
	int reads;
	int expire_after;
	int timeouts;
};

static uint32_t mock_adminq_event(void *arg)
{
	struct adminq_wait_mock *m = arg;
	uint32_t event = m->events[m->reads < 4 ? m->reads : 3];

	m->reads++;
	return event;
}

static int mock_adminq_expired(void *arg)
{
	struct adminq_wait_mock *m = arg;

	return m->reads >= m->expire_after;
}

static int mock_adminq_timeout(void *arg)
{
	struct adminq_wait_mock *m = arg;

	m->timeouts++;
	return -EIO;
}

static void test_adminq_wait(void)
{
	struct adminq_wait_mock mock;
	struct gve_adminq_wait_ops ops = {
		.event_count = mock_adminq_event,
		.expired = mock_adminq_expired,
		.timeout = mock_adminq_timeout,
	};

	memset(&mock, 0, sizeof(mock));
	mock.events[0] = 3U;
	mock.events[1] = 7U;
	mock.expire_after = 99;
	assert(gve_adminq_wait(7U, &ops, &mock) == 0);
	assert(mock.reads == 2);
	assert(mock.timeouts == 0);

	memset(&mock, 0, sizeof(mock));
	mock.events[0] = 3U;
	mock.expire_after = 2;
	assert(gve_adminq_wait(7U, &ops, &mock) == -ETIMEDOUT);
	assert(mock.reads == 2);
	assert(mock.timeouts == 1);

	/* Completion wins even when the deadline is already expired. */
	memset(&mock, 0, sizeof(mock));
	mock.events[0] = 7U;
	mock.expire_after = 1;
	assert(gve_adminq_wait(7U, &ops, &mock) == 0);
	assert(mock.timeouts == 0);

	assert(gve_adminq_wait(7U, NULL, &mock) == -EINVAL);
	ops.event_count = NULL;
	assert(gve_adminq_wait(7U, &ops, &mock) == -EINVAL);
	ops.event_count = mock_adminq_event;
	ops.expired = NULL;
	assert(gve_adminq_wait(7U, &ops, &mock) == -EINVAL);
}

static void test_gqi_datapath_descriptors(void)
{
	union gve_tx_desc tx_desc;
	uint8_t seq = 1U;
	int i;

	gve_gqi_fill_tx_pkt_desc(&tx_desc, 0x4000ULL, 64U);
	assert(tx_desc.pkt.type_flags == GVE_TXD_STD);
	assert(tx_desc.pkt.desc_cnt == 1U);
	assert(__builtin_bswap16(tx_desc.pkt.len) == 64U);
	assert(__builtin_bswap16(tx_desc.pkt.seg_len) == 64U);
	assert(__builtin_bswap64(tx_desc.pkt.addr) == 0x4000ULL);

	/* Verify 3-bit GQI sequence number cycles 1..7 and never hits 0 */
	for (i = 0; i < 14; i++) {
		uint16_t raw_flags_seq = __builtin_bswap16((uint16_t)seq);

		assert(GVE_SEQNO(raw_flags_seq) == seq);
		assert(seq >= 1U && seq <= 7U);
		seq = gve_next_seqno(seq);
	}
	assert(seq == 1U);
}

static void test_dqo_datapath_descriptors(void)
{
	struct gve_tx_pkt_desc_dqo tx_desc;
	struct gve_tx_general_context_desc_dqo ctx_desc;
	struct gve_rx_compl_desc_dqo rx_ring[4];
	uint32_t head = 0;
	uint8_t cur_gen = 1;
	int step;

	gve_dqo_fill_tx_general_ctx_desc(&ctx_desc);
	assert(ctx_desc.cmd_dtype.dtype == GVE_TX_GENERAL_CTX_DESC_DTYPE_DQO);

	gve_dqo_fill_tx_pkt_desc(&tx_desc, 0xdeadbeef000ULL, 1U, 1514U);
	assert(tx_desc.buf_addr == 0xdeadbeef000ULL);
	assert(tx_desc.dtype == GVE_TX_PKT_DESC_DTYPE_DQO);
	assert(tx_desc.end_of_packet == 1U);
	assert(tx_desc.report_event == 1U);
	assert(tx_desc.compl_tag == 1U);
	assert(tx_desc.buf_size == 1514U);

	gve_dqo_fill_tx_pkt_desc(&tx_desc, 0xdeadbeef000ULL, 42U, 1514U);
	assert(tx_desc.report_event == 0U);
	assert(tx_desc.compl_tag == 42U);

	/* Simulate DQO completion ring generation-bit flip across wrap-around */
	memset(rx_ring, 0, sizeof(rx_ring));
	for (step = 0; step < 8; step++) {
		uint8_t hw_gen = (step < 4) ? 1U : 0U;

		rx_ring[head].generation = hw_gen;
		rx_ring[head].packet_len = 60U;
		rx_ring[head].buf_id = (uint16_t)head;

		assert(rx_ring[head].generation == cur_gen);
		head = (head + 1U) & 3U;
		if (head == 0U)
			cur_gen ^= 1U;
	}
	assert(head == 0U);
	assert(cur_gen == 1U);
}

/*
 * Pin the DQO TX completion word layout: queue id bits 10:0, type
 * bits 13:11, generation bit 15, bit 14 reserved. The device writes
 * this word in little-endian order. The layout matches the struct
 * gve_tx_compl_desc bitfields in the Linux gve driver.
 * Regression for the Path B3 freeze on run ukg-1027-224408-b3f: a
 * struct with type at bits 14:12 misreads a DESC completion (type
 * 4) as PKT (type 2), so the driver never reclaims TX slots and the
 * ring wedges at capacity.
 */
static void test_dqo_tx_compl_layout(void)
{
	union {
		struct gve_tx_compl_desc c;
		uint16_t w[4];
	} u;

	memset(&u, 0, sizeof(u));
	u.c.id = 0x2a5U;
	u.c.type = GVE_COMPL_TYPE_DQO_DESC;
	u.c.generation = 1U;
	/* gen bit 15, type 4 at bits 13:11 (0x2000), id 0x2a5. */
	assert(u.w[0] == (uint16_t)0xa2a5U);
	assert(u.c.id == 0x2a5U);
	assert(u.c.type == GVE_COMPL_TYPE_DQO_DESC);
	assert(u.c.generation == 1U);

	/*
	 * A DESC completion as the device writes it: type 4 at bits
	 * 13:11, queue id 3. The old struct read bits 14:12 and saw
	 * type 2 (PKT), which skipped reclaim.
	 */
	memset(&u, 0, sizeof(u));
	u.w[0] = (uint16_t)((GVE_COMPL_TYPE_DQO_DESC << 11) | 3U);
	assert(((u.w[0] >> 12) & 7U) == GVE_COMPL_TYPE_DQO_PKT);
	assert(u.c.type == GVE_COMPL_TYPE_DQO_DESC);
	assert(u.c.id == 3U);

	/* Device value with type PKT (0x2 << 11) and id 1. */
	memset(&u, 0, sizeof(u));
	u.w[0] = (uint16_t)0x1001U;
	assert(u.c.generation == 0U);
	assert(u.c.type == GVE_COMPL_TYPE_DQO_PKT);
	assert(u.c.id == 1U);

	/* REINJECTION (0x3) must land in bits 13:11, not 14:12. */
	memset(&u, 0, sizeof(u));
	u.c.type = GVE_COMPL_TYPE_DQO_REINJECTION;
	assert(u.w[0] == (uint16_t)0x1800U);

	/*
	 * A DESC completion reports the device head in tx_head, the
	 * little-endian second word. The id stays a queue number and
	 * must never be used as a ring index.
	 */
	memset(&u, 0, sizeof(u));
	u.c.type = GVE_COMPL_TYPE_DQO_DESC;
	u.c.tx_head = 77U;
	assert(u.w[1] == 77U);
	assert(u.c.tx_head == 77U);
	assert(u.c.completion_tag == 77U);
	assert(u.c.id == 0U);
}

static void make_test_ipv4(uint8_t *frame, uint8_t proto,
			   uint16_t l4_len, uint8_t ihl_words)
{
	uint16_t total_len = (uint16_t)(ihl_words * 4U + l4_len);

	memset(frame, 0, 128);
	frame[12] = 0x08U;
	frame[13] = 0x00U;
	frame[14] = (uint8_t)(0x40U | ihl_words);
	frame[16] = (uint8_t)(total_len >> 8);
	frame[17] = (uint8_t)total_len;
	frame[14U + 9U] = proto;
}

static void make_test_ipv6(uint8_t *frame, uint8_t proto, uint16_t l4_len)
{
	memset(frame, 0, 128);
	frame[12] = 0x86U;
	frame[13] = 0xddU;
	frame[14] = 0x60U;
	frame[18] = (uint8_t)(l4_len >> 8);
	frame[19] = (uint8_t)l4_len;
	frame[20] = proto;
}

static void test_checksum_tx_descriptors(void)
{
	union gve_tx_desc gqi;
	struct gve_tx_pkt_desc_dqo dqo;

	gve_gqi_fill_tx_pkt_desc_ex(&gqi, 0x4000ULL, 64U, 1, 34U, 16U);
	assert(gqi.pkt.type_flags == (GVE_TXD_STD | GVE_TXF_L4CSUM));
	assert(gqi.pkt.l4_hdr_offset == 17U);
	assert(gqi.pkt.l4_csum_offset == 8U);

	gve_gqi_fill_tx_pkt_desc_ex(&gqi, 0x4000ULL, 64U, 0, 34U, 16U);
	assert(gqi.pkt.type_flags == GVE_TXD_STD);
	assert(gqi.pkt.l4_hdr_offset == 0U);
	assert(gqi.pkt.l4_csum_offset == 0U);

	gve_dqo_fill_tx_pkt_desc_ex(&dqo, 0x4000ULL, 1U, 64U, 1);
	assert(dqo.checksum_offload_enable == 1U);
	gve_dqo_fill_tx_pkt_desc_ex(&dqo, 0x4000ULL, 1U, 64U, 0);
	assert(dqo.checksum_offload_enable == 0U);
}

static void test_checksum_packet_geometry(void)
{
	uint8_t frame[128];
	struct gve_tx_csum_geom geom;

	make_test_ipv4(frame, 6U, 20U, 5U);
	assert(gve_packet_csum_geometry(frame, 54U, &geom));
	assert(geom.l4_hdr_off == 34U && geom.l4_csum_off == 16U);

	make_test_ipv4(frame, 17U, 8U, 5U);
	assert(gve_packet_csum_geometry(frame, 42U, &geom));
	assert(geom.l4_hdr_off == 34U && geom.l4_csum_off == 6U);

	make_test_ipv4(frame, 1U, 8U, 5U);
	assert(gve_packet_csum_geometry(frame, 42U, &geom));
	assert(geom.l4_hdr_off == 34U && geom.l4_csum_off == 2U);

	/* IPv4 options move the transport header by four bytes. */
	make_test_ipv4(frame, 6U, 20U, 6U);
	assert(gve_packet_csum_geometry(frame, 58U, &geom));
	assert(geom.l4_hdr_off == 38U && geom.l4_csum_off == 16U);

	make_test_ipv6(frame, 6U, 20U);
	assert(gve_packet_csum_geometry(frame, 74U, &geom));
	assert(geom.l4_hdr_off == 54U && geom.l4_csum_off == 16U);

	make_test_ipv6(frame, 58U, 8U);
	assert(gve_packet_csum_geometry(frame, 62U, &geom));
	assert(geom.l4_hdr_off == 54U && geom.l4_csum_off == 2U);

	make_test_ipv4(frame, 99U, 20U, 5U);
	assert(!gve_packet_csum_geometry(frame, 54U, &geom));
	assert(!gve_packet_csum_geometry(frame, 10U, &geom));
	make_test_ipv4(frame, 6U, 20U, 5U);
	frame[20] = 0x20U; /* More Fragments: reject TX offload. */
	assert(!gve_packet_csum_geometry(frame, 54U, &geom));
	frame[12] = 0U;
	assert(!gve_packet_csum_geometry(frame, 54U, &geom));
}

static void test_checksum_rx_validation(void)
{
	uint8_t frame[128];
	struct gve_ptype_lut lut;
	struct gve_rx_compl_desc_dqo desc;
	uint16_t raw;
	uint32_t i;

	make_test_ipv4(frame, 6U, 20U, 5U);
	raw = __builtin_bswap16(GVE_RXF_IPV4 | GVE_RXF_TCP);
	assert(gve_gqi_rx_data_valid(raw, 0x1234U, frame, 54U));
	assert(!gve_gqi_rx_data_valid(raw, 0U, frame, 54U));
	assert(!gve_gqi_rx_data_valid(__builtin_bswap16(
			GVE_RXF_IPV4 | GVE_RXF_TCP | GVE_RXF_FRAG),
			0x1234U, frame, 54U));
	assert(!gve_gqi_rx_data_valid(__builtin_bswap16(
			GVE_RXF_IPV4 | GVE_RXF_TCP | GVE_RXF_ERR),
			0x1234U, frame, 54U));

	make_test_ipv4(frame, 1U, 8U, 5U);
	raw = __builtin_bswap16(GVE_RXF_IPV4);
	assert(gve_gqi_rx_data_valid(raw, 0x1234U, frame, 42U));
	frame[23] = 99U;
	assert(!gve_gqi_rx_data_valid(raw, 0x1234U, frame, 42U));

	make_test_ipv6(frame, 6U, 20U);
	raw = __builtin_bswap16(GVE_RXF_IPV6 | GVE_RXF_TCP);
	assert(gve_gqi_rx_data_valid(raw, 0x1234U, frame, 74U));

	memset(&lut, 0, sizeof(lut));
	memset(&desc, 0, sizeof(desc));
	desc.l3_l4_processed = 1U;
	for (i = 1; i <= 5U; i++) {
		desc.packet_type = (uint16_t)i;
		if (i <= 3U) {
			lut.ptypes[i].l3_type = GVE_L3_TYPE_IPV4;
			lut.ptypes[i].l4_type = (uint8_t)i + 1U;
		} else {
			lut.ptypes[i].l3_type = GVE_L3_TYPE_IPV6;
			lut.ptypes[i].l4_type = (i == 4U) ?
				GVE_L4_TYPE_TCP : GVE_L4_TYPE_ICMP;
		}
		assert(gve_dqo_rx_data_valid(&desc, &lut));
	}

	desc.packet_type = 1U;
	desc.csum_l4_err = 1U;
	assert(!gve_dqo_rx_data_valid(&desc, &lut));
	desc.csum_l4_err = 0U;
	desc.csum_ip_err = 1U;
	assert(!gve_dqo_rx_data_valid(&desc, &lut));
	desc.csum_ip_err = 0U;
	desc.raw_cs_invalid = 1U;
	assert(!gve_dqo_rx_data_valid(&desc, &lut));
	desc.raw_cs_invalid = 0U;
	desc.l3_l4_processed = 0U;
	assert(!gve_dqo_rx_data_valid(&desc, &lut));
	desc.l3_l4_processed = 1U;
	assert(!gve_dqo_rx_data_valid(&desc, NULL));

	desc.packet_type = 4U;
	desc.ipv6_ex_add = 1U;
	assert(!gve_dqo_rx_data_valid(&desc, &lut));
}

static void test_ring_size_validation(void)
{
	/* Real GCP devices report 1024 for every ring. */
	assert(gve_ring_size_valid(1024U));
	assert(gve_ring_size_valid(1U));
	assert(gve_ring_size_valid(2U));
	assert(gve_ring_size_valid(32U));
	assert(gve_ring_size_valid(32768U));

	/* Zero and non-power-of-two sizes must be rejected. Ticket 9d1de75d2c. */
	assert(!gve_ring_size_valid(0U));
	assert(!gve_ring_size_valid(3U));
	assert(!gve_ring_size_valid(100U));
	assert(!gve_ring_size_valid(1023U));
	assert(!gve_ring_size_valid(1025U));
	assert(!gve_ring_size_valid(0xffffU));

	/* With cnt = 0 the mask becomes 0xffff. Show the hazard we reject. */
	assert((uint16_t)(0U - 1U) == 0xffffU);
}

/*
 * DQO writes two entries per packet: one context plus one packet.
 * The producer keeps the Linux gve reserve: two entries plus the
 * four-entry cache-overlap gap, against a capacity of cnt - 1.
 */
static void test_tx_ring_full_refusal_dqo(void)
{
	const uint16_t cnt = 16;
	const uint32_t cap = (uint32_t)cnt - 1U;
	uint32_t head = 0;
	uint32_t tail = 0;
	int sent = 0;

	/* Fill the ring. Entries up to 9 outstanding allow 5 sends. */
	while (gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE, cap)) {
		assert(sent < 5);
		tail += 2U;
		sent++;
	}
	assert(sent == 5);
	assert(tail == 10U);
	/* No room: tail + 6 must stay inside the cnt - 1 window. */
	assert(!gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE, cap));

	/*
	 * The device consumed the whole ring and reports tx_head 0.
	 * That report is congruent with the current head, so the
	 * driver keeps head at 0 and still refuses. Safe-side policy.
	 */
	head = gve_ring_advance_head(head, tail, cnt, 0U);
	assert(head == 0U);
	assert(!gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE, cap));

	/* Device consumed two entries: one packet slot pair frees up. */
	head = gve_ring_advance_head(head, tail, cnt, 2U);
	assert(head == 2U);
	assert(gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE, cap));
	tail += 2U;
	assert(!gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE, cap));

	/* A report at ring index 4 reclaims linearly: head 2 -> 4. */
	head = gve_ring_advance_head(head, tail, cnt, 4U);
	assert(head == 4U);
	/* A legal lagging report: head 4 -> 11, still behind tail 12. */
	head = gve_ring_advance_head(head, tail, cnt, 11U);
	assert(head == 11U);
	/* Bogus report far ahead: congruence puts it past tail. Clamp. */
	head = gve_ring_advance_head(head, tail, cnt, 10U);
	assert(head == tail);
}

/*
 * Soak model of the DQO TX ring. The device consumes a pseudo-random
 * number of entries and reports DESC completions. Assert the driver
 * never writes a slot whose previous occupant is still in flight.
 */
static void test_dqo_tx_ring_soak(void)
{
	const uint16_t cnt = 16;
	const uint32_t mask = cnt - 1U;
	uint32_t head = 0;
	uint32_t tail = 0;
	uint32_t dev_done = 0;
	int32_t writer[16];
	uint32_t rnd = 12345U;
	int round;
	uint32_t s0;
	uint32_t s1;

	for (round = 0; round < (int)cnt; round++)
		writer[round] = -1;

	for (round = 0; round < 5000; round++) {
		/* Device drains zero to three entries. */
		rnd = rnd * 1103515245U + 12345U;
		if (dev_done < tail) {
			uint32_t drain = (rnd >> 16) & 3U;

			if (drain > tail - dev_done)
				drain = tail - dev_done;
			dev_done += drain;
			/* Device reports tx_head in a DESC completion. */
			head = gve_ring_advance_head(head, tail, cnt,
						     dev_done & mask);
			assert(head <= tail);
		}

		if (!gve_ring_has_space(head, tail, GVE_TX_DQO_WRITE_RESERVE,
					(uint32_t)cnt - 1U))
			continue;	/* full ring: refuse the send */

		/* Both target slots must be reclaimed before the write. */
		s0 = tail & mask;
		s1 = (tail + 1U) & mask;
		assert(writer[s0] < 0 || (uint32_t)writer[s0] < head);
		assert(writer[s1] < 0 || (uint32_t)writer[s1] < head);
		writer[s0] = (int32_t)tail;
		writer[s1] = (int32_t)(tail + 1U);
		tail += 2U;
	}
	assert(tail > 500U);	/* forward progress despite random drains */
}

/*
 * GQI posts one descriptor per packet. The window is bounded by the
 * ring size and, for GQI_QPL, also by the QPL page count. A shared
 * page must not be rewritten while its older packet is still in
 * flight.
 */
static void test_gqi_tx_ring_window(void)
{
	uint32_t cnt = 8;
	uint32_t nqp = 2;
	uint32_t cap = gve_gqi_tx_capacity(cnt, nqp, 1);
	uint32_t req = 0;
	uint32_t done = 0;
	int sent = 0;

	assert(cap == 2U);
	while (gve_ring_has_space(done, req, 1U, cap)) {
		assert(sent < 2);
		req++;
		sent++;
	}
	assert(sent == 2);
	assert(!gve_ring_has_space(done, req, 1U, cap));

	/* Counter reports one completed packet: window opens by one. */
	done = 1U;
	assert(gve_ring_has_space(done, req, 1U, cap));
	req++;
	assert(!gve_ring_has_space(done, req, 1U, cap));

	/* Ring-sized window when the format owns private buffers. */
	cap = gve_gqi_tx_capacity(cnt, nqp, 0);
	assert(cap == 8U);
	req = 0;
	done = 0;
	sent = 0;
	while (gve_ring_has_space(done, req, 1U, cap)) {
		req++;
		sent++;
	}
	assert(sent == 8);
	done = 1U;
	assert(gve_ring_has_space(done, req, 1U, cap));

	/* QPL window sizing. Real devices report 64 pages with 1024 slots. */
	assert(gve_gqi_tx_capacity(1024U, 64U, 1) == 64U);
	/* More pages than slots: the ring bound wins. */
	assert(gve_gqi_tx_capacity(8U, 16U, 1) == 8U);
	/* Zero or non-power-of-two page counts serialize the sends. */
	assert(gve_gqi_tx_capacity(1024U, 0U, 1) == 1U);
	assert(gve_gqi_tx_capacity(8U, 3U, 1) == 1U);

	/* Free-running counters stay correct across the 2^32 wrap. */
	assert(gve_ring_has_space(0xfffffff0U, 0x00000006U, 1U, 32U));
	assert(!gve_ring_has_space(0xfffffff0U, 0x00000012U, 1U, 32U));
}

/* Ethernet minimum-frame padding around the 60-byte boundary. */
static void test_tx_pad_len(void)
{
	assert(gve_tx_pad_len(1U) == 60U);
	assert(gve_tx_pad_len(59U) == 60U);
	assert(gve_tx_pad_len(60U) == 60U);
	assert(gve_tx_pad_len(61U) == 61U);
	assert(gve_tx_pad_len(GVE_DEFAULT_RX_BUFFER_SIZE) ==
	       GVE_DEFAULT_RX_BUFFER_SIZE);
}

/*
 * Chain totals must not wrap. Ticket 816c608e68: a chain of 33 x
 * 2048 bytes totals 2048 + 65536. A uint16 accumulator wraps to 2048
 * and passes the old bound check. The uint32 accumulator rejects it.
 */
static void test_chain_total_wrap(void)
{
	struct gve_chain_acc acc;
	uint32_t i;

	/* Show the historic 16-bit wrap that passed the check. */
	assert((uint16_t)(2048U + 65536U) == 2048U);

	/* 64 x 1056 = 67584 = 2048 + 65536. Reject at the second segment. */
	gve_chain_acc_init(&acc, GVE_DEFAULT_RX_BUFFER_SIZE);
	for (i = 0; i < 64U; i++) {
		if (gve_chain_acc_add(&acc, 1056U) != 0)
			break;
	}
	assert(i == 1U);
	assert(acc.total == 1056U);

	/* A chain that totals exactly 65536 would wrap to 0. Reject early. */
	gve_chain_acc_init(&acc, GVE_DEFAULT_RX_BUFFER_SIZE);
	for (i = 0; i < 64U; i++) {
		if (gve_chain_acc_add(&acc, 1024U) != 0)
			break;
	}
	assert(i == 2U);

	/* Segment bounds: max passes, max + 1 fails, zero fails. */
	gve_chain_acc_init(&acc, GVE_DEFAULT_RX_BUFFER_SIZE);
	assert(gve_chain_acc_add(&acc, GVE_DEFAULT_RX_BUFFER_SIZE) == 0);
	assert(gve_chain_acc_add(&acc, 1U) != 0);
	assert(acc.total == GVE_DEFAULT_RX_BUFFER_SIZE);
	gve_chain_acc_init(&acc, GVE_DEFAULT_RX_BUFFER_SIZE);
	assert(gve_chain_acc_add(&acc, GVE_DEFAULT_RX_BUFFER_SIZE + 1U) != 0);
	assert(gve_chain_acc_add(&acc, 60000U) != 0);
	assert(gve_chain_acc_add(&acc, 0U) != 0);
	assert(acc.total == 0U);

	/* A valid small chain still passes. */
	gve_chain_acc_init(&acc, GVE_DEFAULT_RX_BUFFER_SIZE);
	assert(gve_chain_acc_add(&acc, 10U) == 0);
	assert(gve_chain_acc_add(&acc, 20U) == 0);
	assert(gve_chain_acc_add(&acc, 1500U) == 0);
	assert(acc.total == 1530U);
}

/*
 * The RX copy must respect the netbuf tailroom, not the 2048-byte
 * device buffer. The driver advertises max_mtu up to 8892.
 * Ticket 2c87f0d431.
 */
static void test_rx_fits_netbuf(void)
{
	assert(gve_rx_fits_netbuf(60U, 2048U));
	assert(gve_rx_fits_netbuf(1514U, 1514U));
	assert(gve_rx_fits_netbuf(2048U, 2048U));

	/* Frame one byte past the usable data area: drop decision. */
	assert(!gve_rx_fits_netbuf(1515U, 1514U));
	assert(!gve_rx_fits_netbuf(2048U, 2047U));
	assert(!gve_rx_fits_netbuf(2048U, 1514U));

	/* Zero-length frame is never delivered. */
	assert(!gve_rx_fits_netbuf(0U, 2048U));
}

/*
 * The advertised MTU must never exceed one receive buffer minus the
 * Ethernet header. Jumbo advertisements are clipped; smaller ones
 * pass through. Ticket 7d17e44863 item M4.
 */
static void test_max_mtu_cap(void)
{
	/* Jumbo 8892 clipped to 2048 - 14. */
	assert(gve_max_mtu_capped(8892U, 2048U) == 2034U);
	/* Exactly at the cap and below: unchanged. */
	assert(gve_max_mtu_capped(2034U, 2048U) == 2034U);
	assert(gve_max_mtu_capped(1410U, 2048U) == 1410U);
	/* Degenerate buffer sizes cap to zero, never to a large value. */
	assert(gve_max_mtu_capped(1500U, 14U) == 0U);
	assert(gve_max_mtu_capped(1500U, 0U) == 0U);
}

/*
 * TLV region bound checks. A parser must read a fixed struct only
 * when it is covered by the body length and stays inside the region.
 * Ticket 7d17e44863 item M3.
 */
static void test_tlv_bounds(void)
{
	const uint32_t region = 152U;	/* real device total_length */

	/* Header at the very end of the region still fits exactly. */
	assert(gve_tlv_hdr_fits(region - 8U, region, 8U));
	/* One byte short of a header: refuse. */
	assert(!gve_tlv_hdr_fits(region - 7U, region, 8U));
	/* Offset past the region: refuse, no wraparound. */
	assert(!gve_tlv_hdr_fits(region + 1U, region, 8U));

	/* Body fully covered: 8 bytes of body with a 4-byte struct. */
	assert(gve_tlv_body_fits(48U, 8U, 4U, region));
	/* Struct bigger than declared body: refuse. */
	assert(!gve_tlv_body_fits(48U, 2U, 4U, region));
	/* Struct would cross the region end: refuse. */
	assert(!gve_tlv_body_fits(region - 8U, 16U, 12U, region));
	/* Declared body past the region, struct inside the region: the
	 * read is safe, so it passes. The walk stops at the next header
	 * check. */
	assert(gve_tlv_body_fits(region - 4U, 64U, 4U, region));
}

/*
 * Queue size requests: only the driver default (0) or the fixed
 * device size pass. Ticket 7d17e44863 item M6.
 */
static void test_ring_request(void)
{
	assert(gve_ring_request_ok(0U, 1024U));	/* driver default */
	assert(gve_ring_request_ok(1024U, 1024U));
	assert(!gve_ring_request_ok(32U, 1024U));
	assert(!gve_ring_request_ok(2048U, 1024U));
	assert(!gve_ring_request_ok(1U, 0U));
}

/*
 * Regression for the Path B3 failure on run ukg-1027-221230. The lwIP
 * glue (lwip_alloc_netbuf) presets len to buflen minus headroom, so
 * uk_netbuf_tailroom() returns 0 on every RX netbuf. A tailroom-based
 * guard drops all received traffic. The driver must pass the capacity
 * from the data pointer to the end of the buffer instead.
 */
static void test_rx_fits_netbuf_lwip_glue(void)
{
	uint32_t buflen = 2048U;
	uint32_t headroom = 0U;
	uint32_t len = buflen - headroom;   /* glue preset */
	uint32_t tailroom = buflen - headroom - len;
	uint32_t cap = buflen - headroom;   /* what the driver passes */

	assert(tailroom == 0U);
	/* The old tailroom check would drop a 60-byte echo reply. */
	assert(!gve_rx_fits_netbuf(60U, tailroom));
	/* The capacity check accepts it. */
	assert(gve_rx_fits_netbuf(60U, cap));
	assert(gve_rx_fits_netbuf(2048U, cap));
	assert(!gve_rx_fits_netbuf(2049U, cap));
}

/*
 * DQO RX refill doorbell policy. Ring at GVE_RX_BUF_THRESH_DQO and
 * flush unnotified reposts at the end of the receive call.
 * Ticket 4181b38c69.
 */
static void test_rx_refill_doorbell(void)
{
	uint32_t pending = 0;
	uint32_t rings = 0;
	int i;

	/* 31 reposts stay below the threshold. No threshold doorbell. */
	for (i = 0; i < 31; i++) {
		pending++;
		if (gve_rx_refill_should_ring(pending, GVE_RX_BUF_THRESH_DQO)) {
			rings++;
			pending = 0;
		}
	}
	assert(rings == 0U);
	assert(pending == 31U);

	/* End-of-call flush must notify the remainder. */
	if (pending != 0U) {
		rings++;
		pending = 0;
	}
	assert(rings == 1U);
	assert(pending == 0U);

	/* Exactly 32 reposts ring once via the threshold path. */
	pending = 0;
	rings = 0;
	for (i = 0; i < 32; i++) {
		pending++;
		if (gve_rx_refill_should_ring(pending, GVE_RX_BUF_THRESH_DQO)) {
			rings++;
			pending = 0;
		}
	}
	assert(rings == 1U);
	assert(pending == 0U);

	/* 33 reposts: one threshold ring plus one pending for the flush. */
	pending = 0;
	rings = 0;
	for (i = 0; i < 33; i++) {
		pending++;
		if (gve_rx_refill_should_ring(pending, GVE_RX_BUF_THRESH_DQO)) {
			rings++;
			pending = 0;
		}
	}
	assert(rings == 1U);
	assert(pending == 1U);

	assert(!gve_rx_refill_should_ring(0U, GVE_RX_BUF_THRESH_DQO));
	assert(gve_rx_refill_should_ring(31U, GVE_RX_BUF_THRESH_DQO) == 0);
	assert(gve_rx_refill_should_ring(32U, GVE_RX_BUF_THRESH_DQO) != 0);
	assert(gve_rx_refill_should_ring(33U, GVE_RX_BUF_THRESH_DQO) != 0);
}

/*
 * Link state gate for GATE_GVE_PASS in netdev_start. The caller
 * passes the host-endian BAR0 device_status value. Passing cloud
 * runs report 0x00000004 with the link up. Only
 * GVE_DEVICE_STATUS_LINK_STATUS_MASK decides. Ticket c1a76baff0 L3.
 */
static void test_msix_targets(void)
{
	uint32_t out[GVE_MSIX_MAX_IRQS];
	int count;
	int i;

	count = gve_msix_targets(9, "", 4, out);
	assert(count == 0);
	for (i = 0; i < 8; i++)
		assert(out[i] == (uint32_t)(i % 4));
	assert(out[8] == 0);

	count = gve_msix_targets(9, "0,2, 3", 4, out);
	assert(count == 3);
	assert(out[0] == 0 && out[1] == 2 && out[2] == 3);
	assert(out[3] == 0 && out[4] == 0 && out[5] == 2);
	assert(out[6] == 3 && out[7] == 0 && out[8] == 0);

	assert(gve_msix_targets(9, "0,4", 4, out) < 0);
	assert(gve_msix_targets(9, "0,", 4, out) < 0);
	assert(gve_msix_targets(9, "x", 4, out) < 0);
	assert(gve_msix_targets(8, "", 4, out) < 0);
	assert(gve_msix_address_from_id(3) ==
	       (0xFEE00000ULL | (3ULL << 12)));
}

static void test_msix_range(void)
{
	assert(gve_msix_range_fits(0, 16, 16));
	assert(gve_msix_range_fits(16, 16, 32));
	assert(gve_msix_range_fits(32, 0, 32));
	assert(!gve_msix_range_fits(17, 16, 32));
	assert(!gve_msix_range_fits(0, 33, 32));
}

static void test_link_state(void)
{
	assert(gve_link_is_up(0x00000004U));	/* passing cloud runs */
	assert(gve_link_is_up(0x0000000CU));	/* link plus other bits */
	assert(!gve_link_is_up(0x00000000U));	/* link down */
	assert(!gve_link_is_up(0x00000001U));	/* done bit only */
	assert(!gve_link_is_up(0x00000002U));	/* reset bit only */
}

/*
 * QPL page budget enforcement before REGISTER_PAGE_LIST. The
 * passing c3 device reports 16384 pages. A device that reports 0
 * sets no limit. Ticket c1a76baff0 L4.
 */
static void test_qpl_limit(void)
{
	/* Driver worst case: 1024 RX pages plus 64 TX pages. */
	assert(gve_qpl_within_limit(0ULL, 1024ULL, 16384ULL));
	assert(gve_qpl_within_limit(1024ULL, 64ULL, 16384ULL));
	/* The last page inside the budget passes. */
	assert(gve_qpl_within_limit(16320ULL, 64ULL, 16384ULL));
	/* One page over the budget fails. */
	assert(!gve_qpl_within_limit(16321ULL, 64ULL, 16384ULL));
	assert(!gve_qpl_within_limit(16384ULL, 1ULL, 16384ULL));
	/* max_pages 0 means the device set no limit. */
	assert(gve_qpl_within_limit(0xFFFFFFFFFFFFFFFFULL, 1ULL, 0ULL));
}

static void test_bar_window(void)
{
	/* Real values from cloud run ukg-1029-003609: both BARs sit
	   fully inside the 0xc0000000 1 GiB window. */
	assert(gve_bar_fits_window(0xc0203000ULL, 65536ULL));
	assert(gve_bar_fits_window(0xc0100000ULL, 1048576ULL));
	/* A missing BAR (base 0) or a size of 0 fails. */
	assert(!gve_bar_fits_window(0ULL, 4096ULL));
	assert(!gve_bar_fits_window(0xc0200000ULL, 0ULL));
	/* Exactly one window fits; one byte more is refused. */
	assert(gve_bar_fits_window(0xc0000000ULL, 1ULL << 30));
	assert(!gve_bar_fits_window(0xc0000000ULL, (1ULL << 30) + 1ULL));
	/* A BAR that crosses a 1 GiB boundary is refused: the driver
	   maps only one window per slot. */
	assert(!gve_bar_fits_window(0xbfffffffULL, 2ULL));
	assert(!gve_bar_fits_window(0xc0000000ULL - 4096ULL, 8192ULL));
	/* The last byte is inclusive: a BAR that ends exactly on the
	   window boundary fits. */
	assert(gve_bar_fits_window(0xc0000000ULL + (1ULL << 30) - 4096ULL,
				   4096ULL));
}

static void test_bar_size_decode(void)
{
	/* 64 KiB memory BAR: mask holds the inverse size, low four
	   bits hold the BAR type. */
	assert(gve_bar_size_from_mask(0xffff0004U) == 65536ULL);
	/* 1 MiB with other type bits set: the type must not change
	   the size. */
	assert(gve_bar_size_from_mask(0xfff0000cU) == 1048576ULL);
	assert(gve_bar_size_from_mask(0xfff00000U) == 1048576ULL);
	/* 4 MiB. */
	assert(gve_bar_size_from_mask(0xffc00000U) == 4194304ULL);
	/* An unimplemented BAR reads back all ones and decodes to 16
	   bytes, below every valid register layout, so the probe
	   rejects it. */
	assert(gve_bar_size_from_mask(0xffffffffU) == 16ULL);
}

static void test_doorbell_range(void)
{
	/* Device truth from every passing cloud run: GCP gVNIC
	   allocates sparse doorbell indexes far above num_ntfy_blks,
	   for example RX0 db=132096 and TX0 db=133120 with
	   num_ntfy_blks=2. Both fit the 1 MiB BAR2 window. */
	assert(gve_doorbell_in_range(132096U, 1048576ULL));
	assert(gve_doorbell_in_range(133120U, 1048576ULL));
	assert(gve_doorbell_in_range(0U, 1048576ULL));
	assert(gve_doorbell_in_range(1U, 2U * 4096ULL));
	/* The 4-byte write must end inside BAR2: the last valid index
	   of a 4-byte BAR2 is 0, and of a 1 MiB BAR2 is 262143. */
	assert(gve_doorbell_in_range(0U, 4ULL));
	assert(!gve_doorbell_in_range(0U, 3ULL));
	assert(!gve_doorbell_in_range(0U, 0ULL));
	assert(gve_doorbell_in_range(262143U, 1048576ULL));
	assert(!gve_doorbell_in_range(262144U, 1048576ULL));
	/* A huge device value cannot steer a write outside the window. */
	assert(!gve_doorbell_in_range(0xFFFFFFFFU, 1048576ULL));
}

static void test_ntfy_cap(void)
{
	/* Cloud device: 64 counters, requested 2 or 8 (max_tx 4 plus
	   max_rx 4). Both stay uncapped. */
	assert(gve_ntfy_cap(2U, 64U) == 2U);
	assert(gve_ntfy_cap(8U, 64U) == 8U);
	/* A request above the counter budget is capped to it. */
	assert(gve_ntfy_cap(2048U, 64U) == 64U);
	assert(gve_ntfy_cap(64U, 64U) == 64U);
	/* Below two blocks the driver cannot run one queue pair. */
	assert(gve_ntfy_cap(2U, 1U) == 0U);
	assert(gve_ntfy_cap(2U, 0U) == 0U);
	assert(gve_ntfy_cap(1U, 64U) == 0U);
}

static void test_queue_pairs_budget(void)
{
	/* Device maxima bind first. */
	assert(gve_queue_pairs_budget(2U, 8U, 8U) == 2U);
	assert(gve_queue_pairs_budget(8U, 3U, 8U) == 3U);
	/* Half the event counters binds second: one block per queue. */
	assert(gve_queue_pairs_budget(8U, 8U, 8U) == 4U);
	assert(gve_queue_pairs_budget(4U, 4U, 6U) == 3U);
	assert(gve_queue_pairs_budget(4U, 4U, 1U) == 0U);
	assert(gve_queue_pairs_budget(0U, 4U, 8U) == 0U);
	/* The real GCP c3 device: max 4/4 with 8 counters. */
	assert(gve_queue_pairs_budget(4U, 4U, 8U) == 4U);
}

static void test_adminq_configure_rss(void)
{
	union gve_adminq_command cmd;
	uint16_t types = (uint16_t)((1U << GVE_RSS_HASH_TCPV4) |
				    (1U << GVE_RSS_HASH_UDPV4) |
				    (1U << GVE_RSS_HASH_TCPV6) |
				    (1U << GVE_RSS_HASH_UDPV6));

	gve_adminq_fill_configure_rss(&cmd, types, GVE_RSS_HASH_ALG_TOEPLITZ,
				      0x1000ULL, 40U, 0x2000ULL, 128U);
	assert(__builtin_bswap32(cmd.opcode) == GVE_ADMINQ_CONFIGURE_RSS);
	assert(__builtin_bswap16(cmd.configure_rss.hash_types) == types);
	assert(types == 0xD2U); /* Linux default: TCP/UDP over v4 and v6 */
	assert(cmd.configure_rss.hash_alg == 1U); /* ETH_RSS_HASH_TOP */
	assert(__builtin_bswap16(cmd.configure_rss.hash_key_size) == 40U);
	assert(__builtin_bswap16(cmd.configure_rss.hash_lut_size) == 128U);
	assert(__builtin_bswap64(cmd.configure_rss.hash_key_addr) == 0x1000ULL);
	assert(__builtin_bswap64(cmd.configure_rss.hash_lut_addr) == 0x2000ULL);
	assert(cmd.configure_rss.reserved == 0U);

	/* Zero buffers mean "keep the device value": size and address
	 * both stay zero, the field semantics Linux documents. */
	gve_adminq_fill_configure_rss(&cmd, types, GVE_RSS_HASH_ALG_TOEPLITZ,
				      0ULL, 40U, 0x2000ULL, 128U);
	assert(__builtin_bswap16(cmd.configure_rss.hash_key_size) == 0U);
	assert(__builtin_bswap64(cmd.configure_rss.hash_key_addr) == 0ULL);
	assert(__builtin_bswap16(cmd.configure_rss.hash_lut_size) == 128U);
	gve_adminq_fill_configure_rss(&cmd, types, GVE_RSS_HASH_ALG_TOEPLITZ,
				      0x1000ULL, 40U, 0ULL, 128U);
	assert(__builtin_bswap16(cmd.configure_rss.hash_lut_size) == 0U);
	assert(__builtin_bswap64(cmd.configure_rss.hash_lut_addr) == 0ULL);

	/* A zero size also drops a non-zero address. */
	gve_adminq_fill_configure_rss(&cmd, types, GVE_RSS_HASH_ALG_TOEPLITZ,
				      0x1000ULL, 0U, 0x2000ULL, 0U);
	assert(__builtin_bswap64(cmd.configure_rss.hash_key_addr) == 0ULL);
	assert(__builtin_bswap64(cmd.configure_rss.hash_lut_addr) == 0ULL);
}

static void test_rss_lut_fill(void)
{
	uint32_t lut[8];
	uint32_t i;

	gve_rss_fill_lut(lut, 8U, 3U);
	for (i = 0; i < 8U; i++)
		assert(__builtin_bswap32(lut[i]) == i % 3U);

	/* One queue: every entry selects queue 0. */
	gve_rss_fill_lut(lut, 8U, 1U);
	for (i = 0; i < 8U; i++)
		assert(__builtin_bswap32(lut[i]) == 0U);

	/* Zero queues: no division by zero, everything lands on 0. */
	gve_rss_fill_lut(lut, 4U, 0U);
	for (i = 0; i < 4U; i++)
		assert(__builtin_bswap32(lut[i]) == 0U);

	/* More queues than entries: entries stay below the queue count. */
	gve_rss_fill_lut(lut, 8U, 16U);
	for (i = 0; i < 8U; i++)
		assert(__builtin_bswap32(lut[i]) == i);
}

static void test_rss_key_fill(void)
{
	uint8_t key[128];
	uint32_t i;

	gve_rss_fill_key(key, 40U);
	for (i = 0; i < 40U; i++)
		assert(key[i] == (uint8_t)(0xffU - i));

	/* The pattern wraps at 64 bytes, so a longer key repeats. */
	gve_rss_fill_key(key, 64U);
	for (i = 0; i < 64U; i++)
		assert(key[i] == (uint8_t)(0xffU - i));
	gve_rss_fill_key(key, 128U);
	for (i = 0; i < 128U; i++)
		assert(key[i] == (uint8_t)(0xffU - (i % 64U)));
}

static void test_itr_arm_value_dqo(void)
{
	/* Initial arm at the default 8 us: interval field (8 >> 1)
	   in bit 5, enable bit set. Linux gve uses the same value. */
	assert(gve_itr_arm_value_dqo(GVE_ITR_DEFAULT_USEC) == 0x81U);
	/* Re-arm with no interval update: NO_UPDATE field plus
	   enable. The device auto-masks the block on every event,
	   so this write is what re-enables delivery. */
	assert(GVE_ITR_REARM_DQO == 0x19U);
	/* Zero interval means "deliver as fast as possible": only
	   the enable bit remains. */
	assert(gve_itr_arm_value_dqo(0U) == GVE_ITR_ENABLE_BIT_DQO);
	/* The interval field is 12 bits: the value wraps, it does
	   not spill into the reserved or NO_UPDATE bits. */
	assert((gve_itr_arm_value_dqo(1U << 20) & GVE_ITR_NO_UPDATE_DQO)
	       == 0U);
	assert(gve_itr_arm_value_dqo(2U << 17) == GVE_ITR_ENABLE_BIT_DQO);
}

/*
 * MSI-X gate-marker decision. The ISR only counts events now:
 * printing from interrupt context can deadlock on the console lock.
 * The receive path consults this helper before claiming the one-shot
 * print. Ticket cc8e850241.
 */
static void test_msix_marker_due(void)
{
	/* No events yet: nothing to report. */
	assert(!gve_msix_marker_due(0U, 0U));
	/* Events and the marker not printed: report. */
	assert(gve_msix_marker_due(1U, 0U));
	assert(gve_msix_marker_due(4096U, 0U));
	/* Marker already printed: stay quiet even with events. */
	assert(!gve_msix_marker_due(1U, 1U));
	assert(!gve_msix_marker_due(100U, 1U));
	/* Zero events after the print: quiet. */
	assert(!gve_msix_marker_due(0U, 1U));
	/* Counters are plain uint32 event counts, so the helper must
	   not treat a power-of-two count specially any more. */
	assert(gve_msix_marker_due(2U, 0U));
	assert(gve_msix_marker_due(1024U, 0U));
}

/*
 * Device DMA translation checks. uk_paging_virt_to_phys cannot
 * report a failed walk in a release build: a missing mapping comes
 * back as the page offset alone, and non-contiguous heap frames
 * would make the device touch the wrong guest memory. The driver
 * rejects both cases before programming a descriptor. Ticket
 * dd5b22a059.
 */
static void test_dma_translation(void)
{
	/* The page constant is shared with the driver translation. */
	assert(GVE_PAGE_SIZE == 4096ULL);

	/* A translation below one page means the walk found nothing:
	   an absent entry reads zero, so the result is the offset. */
	assert(!gve_dma_paddr_is_valid(0ULL));
	assert(!gve_dma_paddr_is_valid(1ULL));
	assert(!gve_dma_paddr_is_valid(GVE_PAGE_SIZE - 1ULL));
	/* The all-ones word is the other bogus entry value. */
	assert(!gve_dma_paddr_is_valid(~0ULL));

	/* Frame 1 and above are usable device addresses. The unikraft
	   heap never lives in physical page 0. */
	assert(gve_dma_paddr_is_valid(GVE_PAGE_SIZE));
	assert(gve_dma_paddr_is_valid(GVE_PAGE_SIZE + 0x800ULL));
	/* The 16 GiB heap base translates into valid range. */
	assert(gve_dma_paddr_is_valid(0x400000000ULL));

	/* Adjacent frames: the only layout one DMA address may
	   describe. */
	assert(gve_dma_pages_adjacent(0x1000ULL, 0x2000ULL));
	assert(gve_dma_pages_adjacent(0x400000000ULL, 0x400001000ULL));
	/* Same frame twice, a gap, or a reversed pair: refuse. */
	assert(!gve_dma_pages_adjacent(0x1000ULL, 0x1000ULL));
	assert(!gve_dma_pages_adjacent(0x1000ULL, 0x3000ULL));
	assert(!gve_dma_pages_adjacent(0x3000ULL, 0x1000ULL));
	/* Bogus walk results (zero page, garbage) never sit exactly
	   one page after a valid address. */
	assert(!gve_dma_pages_adjacent(0x400001000ULL, 0x800ULL));
	assert(!gve_dma_pages_adjacent(0x400001000ULL, ~0ULL));
	/* Offsets inside a frame break adjacency the same way: the
	   device address of a page start is frame-aligned. */
	assert(!gve_dma_pages_adjacent(0x1000ULL, 0x2800ULL));
}

/*
 * MSI-X probe unwind flags. The reservation and the release must
 * match: the pool stores irq + 1, and the control-word flag tracks
 * the MSI-X enable bit. Ticket 0005e7ce7e.
 */
static void test_msix_unwind_flags(void)
{
	uint16_t pool[5];

	memset(pool, 0, sizeof(pool));
	/* Fresh probe: nothing taken, nothing to unwind. */
	assert(gve_msix_unwind_flags(pool, 5U, 0) == 0U);

	/* Enable bit written, no irq yet: the pool loop failed on the
	   first allocation, so only the control word needs a clear. */
	assert(gve_msix_unwind_flags(pool, 5U, 1) == GVE_MSIX_UNWIND_CTRL);

	/* Full pool: free the irqs and clear the bit. Entries store
	   irq + 1, so held entries hold at least one. */
	pool[0] = 18U;	/* irq 17 */
	pool[1] = 19U;
	pool[2] = 20U;
	pool[3] = 21U;
	pool[4] = 22U;
	assert(gve_msix_unwind_flags(pool, 5U, 1) ==
	       (GVE_MSIX_UNWIND_IRQS | GVE_MSIX_UNWIND_CTRL));

	/* Partial pool: the allocation stopped early. Both sides must
	   still unwind: the held irqs and the enable bit. */
	pool[4] = 0U;
	assert(gve_msix_unwind_flags(pool, 5U, 1) ==
	       (GVE_MSIX_UNWIND_IRQS | GVE_MSIX_UNWIND_CTRL));

	/* After the teardown zeroes the pool and clears the control
	   flag, a second unwind is a no-op. */
	memset(pool, 0, sizeof(pool));
	assert(gve_msix_unwind_flags(pool, 5U, 0) == 0U);

	/* Held irqs alone: the irq flag is independent of the
	   control-word state. */
	pool[2] = 18U;
	assert(gve_msix_unwind_flags(pool, 5U, 0) == GVE_MSIX_UNWIND_IRQS);
}

/*
 * MSI-X first-fit allocator reservation (ticket d9cdb2c635).
 * A first-fit allocator returns the lowest free IRQ.
 * Retain skipped low IRQs (< 17) during allocation to prevent
 * an infinite loop. Free them after the loop completes.
 */
struct mock_irq_allocator {
	uint64_t bitmap;
	uint32_t alloc_calls;
	uint32_t free_calls;
	uint32_t max_allocatable;
	uint32_t freed_irqs[64];
	uint32_t num_freed;
};

static int mock_first_fit_alloc(unsigned int *irq, void *arg)
{
	struct mock_irq_allocator *m = (struct mock_irq_allocator *)arg;
	uint32_t i;

	m->alloc_calls++;
	for (i = 0; i <= m->max_allocatable && i < 64U; i++) {
		if ((m->bitmap & (1ULL << i)) == 0ULL) {
			m->bitmap |= (1ULL << i);
			*irq = i;
			return 0;
		}
	}
	return -1;
}

static void mock_first_fit_free(unsigned int *irq, void *arg)
{
	struct mock_irq_allocator *m = (struct mock_irq_allocator *)arg;
	unsigned int val = *irq;

	m->free_calls++;
	assert(val < 64U);
	assert((m->bitmap & (1ULL << val)) != 0ULL);
	m->bitmap &= ~(1ULL << val);
	if (m->num_freed < 64U)
		m->freed_irqs[m->num_freed++] = val;
}

static void test_msix_first_fit_reservation(void)
{
	struct mock_irq_allocator mock;
	uint16_t pool[8];
	uint32_t k;

	/*
	 * Scenario 1: Low IRQs 0..16 are initially free.
	 * The allocator returns 0 first. The reservation holds
	 * 0..16, allocates 17..20, and frees 0..16 back.
	 */
	memset(&mock, 0, sizeof(mock));
	memset(pool, 0, sizeof(pool));
	mock.max_allocatable = 31U;

	assert(gve_msix_reserve_irqs(pool, 4U, mock_first_fit_alloc,
				     mock_first_fit_free, &mock) == 0);

	/* Pool holds IRQs 17, 18, 19, 20 stored as irq + 1. */
	assert(pool[0] == 18U);
	assert(pool[1] == 19U);
	assert(pool[2] == 20U);
	assert(pool[3] == 21U);
	assert(pool[4] == 0U);

	/* Exactly 17 static IRQs were skipped and then freed. */
	assert(mock.num_freed == 17U);
	for (k = 0; k < 17U; k++)
		assert((mock.bitmap & (1ULL << k)) == 0ULL);

	/* Only IRQs 17..20 remain allocated in the bitmap. */
	assert(mock.bitmap == ((1ULL << 17) | (1ULL << 18) |
			       (1ULL << 19) | (1ULL << 20)));

	/* Total alloc calls: 17 skipped plus 4 pool equals 21. */
	assert(mock.alloc_calls == 21U);
	assert(mock.free_calls == 17U);

	/*
	 * Scenario 2: Static IRQs 0..16 are already allocated.
	 * The allocator returns 17 immediately.
	 */
	memset(&mock, 0, sizeof(mock));
	memset(pool, 0, sizeof(pool));
	mock.max_allocatable = 31U;
	mock.bitmap = 0x1ffffULL;

	assert(gve_msix_reserve_irqs(pool, 2U, mock_first_fit_alloc,
				     mock_first_fit_free, &mock) == 0);
	assert(pool[0] == 18U);
	assert(pool[1] == 19U);
	assert(mock.num_freed == 0U);
	assert(mock.alloc_calls == 2U);
	assert(mock.free_calls == 0U);

	/*
	 * Scenario 3: Allocator runs out of IRQs during reservation.
	 * Both skipped and pool IRQs unwind cleanly.
	 */
	memset(&mock, 0, sizeof(mock));
	memset(pool, 0, sizeof(pool));
	mock.max_allocatable = 18U;

	assert(gve_msix_reserve_irqs(pool, 4U, mock_first_fit_alloc,
				     mock_first_fit_free, &mock) != 0);

	/* All IRQs unwound. The bitmap is completely clean. */
	assert(mock.bitmap == 0ULL);
	for (k = 0; k < 4U; k++)
		assert(pool[k] == 0U);

	/*
	 * Scenario 4: Bound check on static IRQ limit.
	 * An immediate free causes an infinite loop with first fit.
	 * Demonstrate the first-fit repeat behavior on immediate free.
	 */
	{
		unsigned int test_irq = 999U;

		mock.bitmap = 0ULL;
		mock.num_freed = 0U;
		assert(mock_first_fit_alloc(&test_irq, &mock) == 0);
		assert(test_irq == 0U);
		mock_first_fit_free(&test_irq, &mock);
		/* Immediate free returns 0 again on the next call. */
		assert(mock_first_fit_alloc(&test_irq, &mock) == 0);
		assert(test_irq == 0U);
		mock_first_fit_free(&test_irq, &mock);
	}
}

int main(void)
{
	test_adminq_configure_resources();
	test_adminq_create_queues();
	test_adminq_report_commands();
	test_recovery_coordinator();
	test_recovery_guard();
	test_adminq_wait();
	test_msix_targets();
	test_msix_range();
	test_gqi_datapath_descriptors();
	test_dqo_datapath_descriptors();
	test_checksum_tx_descriptors();
	test_checksum_packet_geometry();
	test_checksum_rx_validation();
	test_dqo_tx_compl_layout();
	test_ring_size_validation();
	test_tx_ring_full_refusal_dqo();
	test_dqo_tx_ring_soak();
	test_gqi_tx_ring_window();
	test_tx_pad_len();
	test_chain_total_wrap();
	test_rx_fits_netbuf();
	test_rx_fits_netbuf_lwip_glue();
	test_rx_refill_doorbell();
	test_max_mtu_cap();
	test_tlv_bounds();
	test_ring_request();
	test_link_state();
	test_qpl_limit();
	test_bar_window();
	test_bar_size_decode();
	test_doorbell_range();
	test_ntfy_cap();
	test_queue_pairs_budget();
	test_adminq_configure_rss();
	test_rss_lut_fill();
	test_rss_key_fill();
	test_itr_arm_value_dqo();
	test_msix_marker_due();
	test_dma_translation();
	test_msix_unwind_flags();
	test_msix_first_fit_reservation();
	printf("test_gve: all unit tests passed\n");
	return 0;
}
