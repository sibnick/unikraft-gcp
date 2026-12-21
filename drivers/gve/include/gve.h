/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Google Virtual Ethernet (gVNIC) driver definitions for Unikraft.
 */

#ifndef __UK_DRV_GVE_H__
#define __UK_DRV_GVE_H__

#include <stdint.h>
#include <stddef.h>
#include <errno.h>

#define GVE_PCI_VENDOR_ID		0x1ae0
#define GVE_PCI_DEVICE_ID		0x0042

/*
 * x86_64 base page size in bytes. The driver allocates and
 * translates device buffers at this granularity. gve_main.c uses
 * the same macro for its allocator and page-table arithmetic.
 */
#define GVE_PAGE_SIZE			4096ULL

/*
 * BAR0 register layout (big-endian fields). Natural alignment
 * already reproduces the hardware offsets, so the struct stays
 * unpacked: passing &reg_bar0->member to the mmio helpers then
 * causes no -Waddress-of-packed-member warning. The offsetof checks
 * below pin the layout against the device contract.
 */
struct gve_registers {
	uint32_t device_status;
	uint32_t driver_status;
	uint32_t max_tx_queues;
	uint32_t max_rx_queues;
	uint32_t adminq_pfn;
	uint32_t adminq_doorbell;
	uint32_t adminq_event_counter;
	uint8_t reserved[3];
	uint8_t driver_version;
	uint32_t adminq_base_address_hi;
	uint32_t adminq_base_address_lo;
	uint16_t adminq_length;
};

/* Driver status flags */
#define GVE_DRIVER_STATUS_RUN_MASK	(1U << 0)
#define GVE_DRIVER_STATUS_RESET_MASK	(1U << 1)

/* Device status flags */
#define GVE_DEVICE_STATUS_RESET_MASK		(1U << 1)
#define GVE_DEVICE_STATUS_LINK_STATUS_MASK	(1U << 2)
#define GVE_DEVICE_STATUS_REPORT_STATS_MASK	(1U << 3)
#define GVE_DEVICE_STATUS_DEVICE_IS_RESET	(1U << 4)

/* Admin Queue opcodes */
enum gve_adminq_opcodes {
	GVE_ADMINQ_DESCRIBE_DEVICE		= 0x1,
	GVE_ADMINQ_CONFIGURE_DEVICE_RESOURCES	= 0x2,
	GVE_ADMINQ_REGISTER_PAGE_LIST		= 0x3,
	GVE_ADMINQ_UNREGISTER_PAGE_LIST		= 0x4,
	GVE_ADMINQ_CREATE_TX_QUEUE		= 0x5,
	GVE_ADMINQ_CREATE_RX_QUEUE		= 0x6,
	GVE_ADMINQ_DESTROY_TX_QUEUE		= 0x7,
	GVE_ADMINQ_DESTROY_RX_QUEUE		= 0x8,
	GVE_ADMINQ_DECONFIGURE_DEVICE_RESOURCES	= 0x9,
	GVE_ADMINQ_CONFIGURE_RSS		= 0xA,
	GVE_ADMINQ_SET_DRIVER_PARAMETER		= 0xB,
	GVE_ADMINQ_REPORT_STATS			= 0xC,
	GVE_ADMINQ_REPORT_LINK_SPEED		= 0xD,
	GVE_ADMINQ_GET_PTYPE_MAP		= 0xE,
	GVE_ADMINQ_VERIFY_DRIVER_COMPATIBILITY	= 0xF,
};

/* Admin Queue status codes */
enum gve_adminq_statuses {
	GVE_ADMINQ_COMMAND_UNSET			= 0x0,
	GVE_ADMINQ_COMMAND_PASSED			= 0x1,
	GVE_ADMINQ_COMMAND_ERROR_ABORTED		= 0xFFFFFFF0U,
	GVE_ADMINQ_COMMAND_ERROR_ALREADY_EXISTS		= 0xFFFFFFF1U,
	GVE_ADMINQ_COMMAND_ERROR_CANCELLED		= 0xFFFFFFF2U,
	GVE_ADMINQ_COMMAND_ERROR_DATALOSS		= 0xFFFFFFF3U,
	GVE_ADMINQ_COMMAND_ERROR_DEADLINE_EXCEEDED	= 0xFFFFFFF4U,
	GVE_ADMINQ_COMMAND_ERROR_FAILED_PRECONDITION	= 0xFFFFFFF5U,
	GVE_ADMINQ_COMMAND_ERROR_INTERNAL_ERROR		= 0xFFFFFFF6U,
	GVE_ADMINQ_COMMAND_ERROR_INVALID_ARGUMENT	= 0xFFFFFFF7U,
	GVE_ADMINQ_COMMAND_ERROR_NOT_FOUND		= 0xFFFFFFF8U,
	GVE_ADMINQ_COMMAND_ERROR_OUT_OF_RANGE		= 0xFFFFFFF9U,
	GVE_ADMINQ_COMMAND_ERROR_PERMISSION_DENIED	= 0xFFFFFFFAU,
	GVE_ADMINQ_COMMAND_ERROR_UNAUTHENTICATED	= 0xFFFFFFFBU,
	GVE_ADMINQ_COMMAND_ERROR_RESOURCE_EXHAUSTED	= 0xFFFFFFFCU,
	GVE_ADMINQ_COMMAND_ERROR_UNAVAILABLE		= 0xFFFFFFFDU,
	GVE_ADMINQ_COMMAND_ERROR_UNIMPLEMENTED		= 0xFFFFFFFEU,
	GVE_ADMINQ_COMMAND_ERROR_UNKNOWN_ERROR		= 0xFFFFFFFFU,
};

/* Queue formats */
enum gve_queue_format {
	GVE_QUEUE_FORMAT_UNSPECIFIED	= 0x0,
	GVE_GQI_RDA_FORMAT		= 0x1,
	GVE_GQI_QPL_FORMAT		= 0x2,
	GVE_DQO_RDA_FORMAT		= 0x3,
	GVE_DQO_QPL_FORMAT		= 0x4,
};

/* Device option IDs */
enum gve_dev_opt_id {
	GVE_DEV_OPT_ID_GQI_RAW_ADDRESSING	= 0x1,
	GVE_DEV_OPT_ID_GQI_RDA			= 0x2,
	GVE_DEV_OPT_ID_GQI_QPL			= 0x3,
	GVE_DEV_OPT_ID_DQO_RDA			= 0x4,
	GVE_DEV_OPT_ID_MODIFY_RING		= 0x6,
	GVE_DEV_OPT_ID_DQO_QPL			= 0x7,
	GVE_DEV_OPT_ID_JUMBO_FRAMES		= 0x8,
	GVE_DEV_OPT_ID_BUFFER_SIZES		= 0xa,
	GVE_DEV_OPT_ID_FLOW_STEERING		= 0xb,
	GVE_DEV_OPT_ID_RSS_CONFIG		= 0xe,
};

/* Device option supported-features bit positions (option payload field 0) */
#define GVE_SUP_RSS_CONFIG_MASK			(1U << 7)

/* Driver capability bit positions in driver_capability_flags[0] */
enum gve_driver_capability {
	GVE_DRIVER_CAPABILITY_GQI_QPL		= 0,
	GVE_DRIVER_CAPABILITY_GQI_RDA		= 1,
	GVE_DRIVER_CAPABILITY_DQO_QPL		= 2,
	GVE_DRIVER_CAPABILITY_DQO_RDA		= 3,
	GVE_DRIVER_CAPABILITY_ALT_MISS_COMPL	= 4,
};

struct gve_driver_info {
	uint8_t os_type;
	uint8_t driver_major;
	uint8_t driver_minor;
	uint8_t driver_sub;
	uint32_t os_version_major;
	uint32_t os_version_minor;
	uint32_t os_version_sub;
	uint64_t driver_capability_flags[4];
	uint8_t os_version_str1[128];
	uint8_t os_version_str2[128];
} __attribute__((packed));

struct gve_device_descriptor {
	uint64_t max_registered_pages;
	uint16_t reserved1;
	uint16_t tx_queue_entries;
	uint16_t rx_queue_entries;
	uint16_t default_num_queues;
	uint16_t mtu;
	uint16_t counters;
	uint16_t tx_pages_per_qpl;
	uint16_t rx_pages_per_qpl;
	uint8_t mac[6];
	uint16_t num_device_options;
	uint16_t total_length;
	uint8_t reserved2[6];
} __attribute__((packed));

struct gve_device_option {
	uint16_t option_id;
	uint16_t option_length;
	uint32_t required_features_mask;
} __attribute__((packed));

struct gve_device_option_gqi_rda {
	uint32_t supported_features_mask;
} __attribute__((packed));

struct gve_device_option_gqi_qpl {
	uint32_t supported_features_mask;
} __attribute__((packed));

struct gve_device_option_dqo_rda {
	uint32_t supported_features_mask;
	uint16_t tx_comp_ring_entries;
	uint16_t rx_buff_ring_entries;
} __attribute__((packed));

struct gve_device_option_dqo_qpl {
	uint32_t supported_features_mask;
	uint16_t tx_pages_per_qpl;
	uint16_t rx_pages_per_qpl;
} __attribute__((packed));

struct gve_device_option_jumbo_frames {
	uint32_t supported_features_mask;
	uint16_t max_mtu;
	uint8_t padding[2];
} __attribute__((packed));

/*
 * RSS_CONFIG device option. The device advertises the RSS key length
 * and indirection-table length it accepts. The Linux gve driver reads
 * the same two fields. When this option is present the device owns the
 * RSS state; the driver sends the CONFIGURE_RSS admin command with a
 * key and LUT of exactly these sizes.
 */
struct gve_device_option_rss_config {
	uint32_t supported_features_mask;
	uint16_t hash_key_size;
	uint16_t hash_lut_size;
} __attribute__((packed));

struct gve_adminq_describe_device {
	uint64_t device_descriptor_addr;
	uint32_t device_descriptor_version;
	uint32_t available_length;
} __attribute__((packed));

struct gve_adminq_configure_device_resources {
	uint64_t counter_array;
	uint64_t irq_db_addr;
	uint32_t num_counters;
	uint32_t num_irq_dbs;
	uint32_t irq_db_stride;
	uint32_t ntfy_blk_msix_base_idx;
	uint8_t queue_format;
	uint8_t padding[7];
} __attribute__((packed));

struct gve_adminq_register_page_list {
	uint32_t page_list_id;
	uint32_t num_pages;
	uint64_t page_address_list_addr;
	uint64_t page_size;
} __attribute__((packed));

struct gve_adminq_unregister_page_list {
	uint32_t page_list_id;
} __attribute__((packed));

struct gve_adminq_create_tx_queue {
	uint32_t queue_id;
	uint32_t reserved;
	uint64_t queue_resources_addr;
	uint64_t tx_ring_addr;
	uint32_t queue_page_list_id;
	uint32_t ntfy_id;
	uint64_t tx_comp_ring_addr;
	uint16_t tx_ring_size;
	uint16_t tx_comp_ring_size;
	uint8_t padding[4];
} __attribute__((packed));

#define GVE_RAW_ADDRESSING_QPL_ID	0xFFFFFFFFU
#define GVE_DEFAULT_RX_BUFFER_SIZE	2048U
#define GVE_MAX_QUEUES			8U
#define GVE_MSIX_MAX_IRQS		(2U * GVE_MAX_QUEUES + 1U)
#define GVE_RX_PAD			2U
#define GVE_RX_BUF_THRESH_DQO		32U
#define GVE_NUM_PTYPES			1024U

struct gve_irq_db {
	uint32_t index;
	uint8_t reserved[60];
} __attribute__((packed, aligned(64)));

struct gve_queue_resources {
	uint32_t db_index;
	uint32_t counter_index;
	uint8_t reserved[56];
} __attribute__((packed, aligned(64)));

enum gve_l3_type {
	GVE_L3_TYPE_UNKNOWN = 0,
	GVE_L3_TYPE_OTHER,
	GVE_L3_TYPE_IPV4,
	GVE_L3_TYPE_IPV6,
};

enum gve_l4_type {
	GVE_L4_TYPE_UNKNOWN = 0,
	GVE_L4_TYPE_OTHER,
	GVE_L4_TYPE_TCP,
	GVE_L4_TYPE_UDP,
	GVE_L4_TYPE_ICMP,
	GVE_L4_TYPE_SCTP,
};

struct gve_ptype_entry {
	uint8_t l3_type;
	uint8_t l4_type;
} __attribute__((packed));

struct gve_ptype_lut {
	struct gve_ptype_entry ptypes[GVE_NUM_PTYPES];
} __attribute__((packed));

struct gve_adminq_create_rx_queue {
	uint32_t queue_id;
	uint32_t index;
	uint32_t reserved;
	uint32_t ntfy_id;
	uint64_t queue_resources_addr;
	uint64_t rx_desc_ring_addr;
	uint64_t rx_data_ring_addr;
	uint32_t queue_page_list_id;
	uint16_t rx_ring_size;
	uint16_t packet_buffer_size;
	uint16_t rx_buff_ring_size;
	uint8_t enable_rsc;
	uint8_t padding1;
	uint16_t header_buffer_size;
	uint8_t padding2[2];
} __attribute__((packed));

struct gve_adminq_destroy_tx_queue {
	uint32_t queue_id;
} __attribute__((packed));

struct gve_adminq_destroy_rx_queue {
	uint32_t queue_id;
} __attribute__((packed));

struct gve_adminq_set_driver_parameter {
	uint32_t parameter_type;
	uint8_t reserved[4];
	uint64_t parameter_value;
} __attribute__((packed));

struct gve_adminq_get_ptype_map {
	uint64_t ptype_map_len;
	uint64_t ptype_map_addr;
} __attribute__((packed));

struct gve_adminq_verify_driver_compatibility {
	uint64_t driver_info_len;
	uint64_t driver_info_addr;
} __attribute__((packed));

struct gve_adminq_report_stats {
	uint64_t stats_report_len;
	uint64_t stats_report_addr;
	uint64_t interval;
} __attribute__((packed));

struct gve_adminq_report_link_speed {
	uint64_t link_speed_address;
} __attribute__((packed));

struct gve_stats_entry {
	uint32_t stat_name;
	uint32_t queue_id;
	uint64_t value;
} __attribute__((packed));

struct gve_stats_report {
	uint64_t written_count;
	struct gve_stats_entry stats[];
} __attribute__((packed));

/*
 * RSS hash-type bit positions, matching the Linux gve driver. The
 * CONFIGURE_RSS hash_types field is a mask of these bits.
 */
enum gve_rss_hash_type {
	GVE_RSS_HASH_IPV4	= 0,
	GVE_RSS_HASH_TCPV4	= 1,
	GVE_RSS_HASH_IPV6	= 2,
	GVE_RSS_HASH_IPV6_EX	= 3,
	GVE_RSS_HASH_TCPV6	= 4,
	GVE_RSS_HASH_TCPV6_EX	= 5,
	GVE_RSS_HASH_UDPV4	= 6,
	GVE_RSS_HASH_UDPV6	= 7,
	GVE_RSS_HASH_UDPV6_EX	= 8,
};

/* Toeplitz hash algorithm value in CONFIGURE_RSS (ETH_RSS_HASH_TOP). */
#define GVE_RSS_HASH_ALG_TOEPLITZ	1U

/* RSS sizes used when the device advertises no RSS_CONFIG option. */
#define GVE_RSS_KEY_SIZE		40U
#define GVE_RSS_INDIR_SIZE		128U

/* Sizes a CONFIGURE_RSS command can carry. The device option may ask
 * for smaller values, never larger ones, so the driver pins buffers to
 * these bounds. */
#define GVE_RSS_KEY_SIZE_MAX		128U
#define GVE_RSS_INDIR_SIZE_MAX		1024U

struct gve_adminq_configure_rss {
	uint16_t hash_types;
	uint8_t hash_alg;
	uint8_t reserved;
	uint16_t hash_key_size;
	uint16_t hash_lut_size;
	uint64_t hash_key_addr;
	uint64_t hash_lut_addr;
} __attribute__((packed));

union gve_adminq_command {
	struct {
		uint32_t opcode;
		uint32_t status;
		union {
			struct gve_adminq_configure_device_resources configure_device_resources;
			struct gve_adminq_create_tx_queue create_tx_queue;
			struct gve_adminq_create_rx_queue create_rx_queue;
			struct gve_adminq_destroy_tx_queue destroy_tx_queue;
			struct gve_adminq_destroy_rx_queue destroy_rx_queue;
			struct gve_adminq_describe_device describe_device;
			struct gve_adminq_register_page_list reg_page_list;
			struct gve_adminq_unregister_page_list unreg_page_list;
			struct gve_adminq_set_driver_parameter set_driver_param;
			struct gve_adminq_get_ptype_map get_ptype_map;
			struct gve_adminq_verify_driver_compatibility verify_driver_compatibility;
			struct gve_adminq_configure_rss configure_rss;
			struct gve_adminq_report_stats report_stats;
			struct gve_adminq_report_link_speed report_link_speed;
		};
	} __attribute__((packed));
	uint8_t reserved[64];
} __attribute__((packed));

/* Injectable AdminQ wait operations for host tests and the driver. */
struct gve_adminq_wait_ops {
	uint32_t (*event_count)(void *arg);
	int (*expired)(void *arg);
	int (*timeout)(void *arg);
};

/*
 * Wait for the event counter to reach target. A completed command wins
 * over a deadline that expired in the same iteration. A timeout invokes
 * the recovery callback once and returns -ETIMEDOUT.
 */
static inline int gve_adminq_wait(uint32_t target,
				  const struct gve_adminq_wait_ops *ops,
				  void *arg)
{
	if (!ops || !ops->event_count || !ops->expired)
		return -EINVAL;
	for (;;) {
		if (ops->event_count(arg) == target)
			return 0;
		if (ops->expired(arg)) {
			if (ops->timeout)
				(void)ops->timeout(arg);
			return -ETIMEDOUT;
		}
	}
}

/* GQI datapath descriptors (big-endian fields) */
#define GVE_TXF_STD		0x00U
#define GVE_TXD_STD		GVE_TXF_STD
#define GVE_TXF_L4CSUM		(1U << 0)

struct gve_tx_pkt_desc {
	uint8_t type_flags;
	uint8_t l4_csum_offset;
	uint8_t l4_hdr_offset;
	uint8_t desc_cnt;
	uint16_t len;
	uint16_t seg_len;
	uint64_t addr;
} __attribute__((packed));

struct gve_tx_mtd_desc {
	uint8_t type_flags;
	uint8_t path_state;
	uint16_t reserved0;
	uint32_t path_hash;
	uint64_t reserved1;
} __attribute__((packed));

struct gve_tx_seg_desc {
	uint8_t type_flags;
	uint8_t l3_offset;
	uint16_t reserved;
	uint16_t mss;
	uint16_t seg_len;
	uint64_t addr;
} __attribute__((packed));

union gve_tx_desc {
	struct gve_tx_pkt_desc pkt;
	struct gve_tx_mtd_desc mtd;
	struct gve_tx_seg_desc seg;
} __attribute__((packed));

union gve_rx_data_slot {
	uint64_t qpl_offset;
	uint64_t addr;
} __attribute__((packed));

#define GVE_RXF_FRAG		(1U << 3)
#define GVE_RXF_IPV4		(1U << 4)
#define GVE_RXF_IPV6		(1U << 5)
#define GVE_RXF_TCP		(1U << 6)
#define GVE_RXF_UDP		(1U << 7)
#define GVE_RXF_ERR		(1U << 11)
/*
 * flags_seq holds the RX flags and the sequence number in
 * big-endian byte order. GVE_RXFLG() byteswaps the whole word so
 * the host-bit GVE_RXF_* masks above can be applied directly. The
 * macro performs no other transformation. GVE_SEQNO() extracts the
 * low three bits from the same swapped word.
 */
#define GVE_RXFLG(x)		__builtin_bswap16(x)
#define GVE_SEQNO(x)		((uint8_t)(__builtin_bswap16(x) & 0x7U))

static inline uint8_t gve_next_seqno(uint8_t seq)
{
	return (seq + 1U == 8U) ? 1U : (uint8_t)(seq + 1U);
}

struct gve_rx_desc {
	uint8_t padding[48];
	uint32_t rss_hash;
	uint16_t mss;
	uint16_t reserved;
	uint8_t hdr_len;
	uint8_t hdr_off;
	uint16_t csum;
	uint16_t len;
	uint16_t flags_seq;
} __attribute__((packed, aligned(64)));

/* DQO datapath descriptors (little-endian fields) */
#define GVE_TX_PKT_DESC_DTYPE_DQO		0xcU
#define GVE_TX_GENERAL_CTX_DESC_DTYPE_DQO	0x4U

#define GVE_COMPL_TYPE_DQO_PKT			0x2U
#define GVE_COMPL_TYPE_DQO_DESC			0x4U
#define GVE_COMPL_TYPE_DQO_MISS			0x1U
#define GVE_COMPL_TYPE_DQO_REINJECTION		0x3U

struct gve_tx_pkt_desc_dqo {
	uint64_t buf_addr;
	uint8_t dtype:5;
	uint8_t end_of_packet:1;
	uint8_t checksum_offload_enable:1;
	uint8_t report_event:1;
	uint8_t reserved0;
	uint16_t reserved1;
	uint16_t compl_tag;
	uint16_t buf_size:14;
	uint16_t reserved2:2;
} __attribute__((packed));

struct gve_tx_context_cmd_dtype {
	uint8_t dtype:5;
	uint8_t tso:1;
	uint8_t reserved1:2;
	uint8_t reserved2;
} __attribute__((packed));

struct gve_tx_general_context_desc_dqo {
	uint8_t flex4;
	uint8_t flex5;
	uint8_t flex6;
	uint8_t flex7;
	uint8_t flex8;
	uint8_t flex9;
	uint8_t flex10;
	uint8_t flex11;
	struct gve_tx_context_cmd_dtype cmd_dtype;
	uint16_t reserved;
	uint8_t flex0;
	uint8_t flex1;
	uint8_t flex2;
	uint8_t flex3;
} __attribute__((packed));

union gve_tx_desc_dqo {
	struct gve_tx_pkt_desc_dqo pkt;
	struct gve_tx_general_context_desc_dqo general_ctx;
} __attribute__((packed));

/*
 * DQO TX completion descriptor. Little-endian bitfields, matching
 * struct gve_tx_compl_desc in the Linux gve driver. In the first
 * 16-bit word the TX queue id sits at bits 10:0, the completion
 * type at bits 13:11, and the generation bit at bit 15. Bit 14 is
 * reserved by the device. The id field names the queue, not a ring
 * slot. A DESC-type completion reports the device TX head in
 * tx_head: the ring slot after the last descriptor the device
 * fetched. The field is __le16 in Linux, so a plain read is correct
 * on x86. The driver reclaims all ring slots below that index.
 */
struct gve_tx_compl_desc {
	uint16_t id:11;
	uint16_t type:3;
	uint16_t reserved0:1;
	uint16_t generation:1;
	union {
		uint16_t completion_tag;	/* PKT-type, le16 */
		uint16_t tx_head;			/* DESC-type, le16 */
	};
	uint32_t reserved1;
} __attribute__((packed));

struct gve_rx_desc_dqo {
	uint16_t buf_id;
	uint16_t reserved0;
	uint32_t reserved1;
	uint64_t buf_addr;
	uint64_t header_buf_addr;
	uint64_t reserved2;
} __attribute__((packed, aligned(32)));

struct gve_rx_compl_desc_dqo {
	uint8_t rxdid:4;                  /* Offset 0 [3:0] */
	uint8_t reserved0:4;              /* Offset 0 [7:4] */
	uint8_t loopback:1;               /* Offset 1 [0] */
	uint8_t ipv6_ex_add:1;            /* Offset 1 [1] */
	uint8_t rx_error:1;               /* Offset 1 [2] */
	uint8_t reserved1:5;              /* Offset 1 [7:3] */
	uint16_t packet_type:10;          /* Offset 2..3 [9:0] */
	uint16_t ip_hdr_err:1;            /* Offset 2..3 [10] */
	uint16_t udp_len_err:1;           /* Offset 2..3 [11] */
	uint16_t raw_cs_invalid:1;        /* Offset 2..3 [12] */
	uint16_t reserved2:3;             /* Offset 2..3 [15:13] */
	uint16_t packet_len:14;           /* Offset 4..5 [13:0] */
	uint16_t generation:1;            /* Offset 4..5 [14] */
	uint16_t buffer_queue_id:1;       /* Offset 4..5 [15] */
	uint16_t header_len:10;           /* Offset 6..7 [9:0] */
	uint16_t rsc:1;                   /* Offset 6..7 [10] */
	uint16_t split_header:1;          /* Offset 6..7 [11] */
	uint16_t reserved3:4;             /* Offset 6..7 [15:12] */
	uint8_t descriptor_done:1;        /* Offset 8 [0] */
	uint8_t end_of_packet:1;          /* Offset 8 [1] */
	uint8_t header_buffer_overflow:1;/* Offset 8 [2] */
	uint8_t l3_l4_processed:1;        /* Offset 8 [3] */
	uint8_t csum_ip_err:1;            /* Offset 8 [4] */
	uint8_t csum_l4_err:1;            /* Offset 8 [5] */
	uint8_t csum_external_ip_err:1;   /* Offset 8 [6] */
	uint8_t csum_external_udp_err:1;  /* Offset 8 [7] */
	uint8_t status_error1;            /* Offset 9 */
	uint8_t reserved5;                /* Offset 10 */
	uint8_t ts_sub_nsecs_low;         /* Offset 11 */
	uint16_t buf_id;                  /* Offset 12..13 */
	union {
		uint16_t raw_cs;              /* Offset 14..15 */
		uint16_t rsc_seg_len;
	};
	uint32_t hash;                    /* Offset 16..19 */
	uint32_t reserved6;               /* Offset 20..23 */
	uint32_t reserved7;               /* Offset 24..27 */
	uint32_t ts;                      /* Offset 28..31 */
} __attribute__((packed, aligned(32)));

_Static_assert(offsetof(struct gve_registers, device_status) == 0,
	       "device_status offset");
_Static_assert(offsetof(struct gve_registers, driver_status) == 4,
	       "driver_status offset");
_Static_assert(offsetof(struct gve_registers, max_tx_queues) == 8,
	       "max_tx_queues offset");
_Static_assert(offsetof(struct gve_registers, max_rx_queues) == 12,
	       "max_rx_queues offset");
_Static_assert(offsetof(struct gve_registers, adminq_pfn) == 16,
	       "adminq_pfn offset");
_Static_assert(offsetof(struct gve_registers, adminq_doorbell) == 20,
	       "adminq_doorbell offset");
_Static_assert(offsetof(struct gve_registers, adminq_event_counter) == 24,
	       "adminq_event_counter offset");
_Static_assert(offsetof(struct gve_registers, driver_version) == 31,
	       "driver_version offset");	/* BAR0 + 0x1f */
_Static_assert(offsetof(struct gve_registers, adminq_base_address_hi) == 32,
	       "adminq_base_address_hi offset");
_Static_assert(offsetof(struct gve_registers, adminq_base_address_lo) == 36,
	       "adminq_base_address_lo offset");
_Static_assert(offsetof(struct gve_registers, adminq_length) == 40,
	       "adminq_length offset");
_Static_assert(sizeof(struct gve_driver_info) == 304, "gve_driver_info size");
_Static_assert(sizeof(struct gve_device_descriptor) == 40, "gve_device_descriptor size");
_Static_assert(sizeof(struct gve_device_option) == 8, "gve_device_option size");
_Static_assert(sizeof(struct gve_device_option_rss_config) == 8, "gve_device_option_rss_config size");
_Static_assert(sizeof(struct gve_irq_db) == 64, "gve_irq_db size");
_Static_assert(sizeof(struct gve_queue_resources) == 64, "gve_queue_resources size");
_Static_assert(sizeof(struct gve_ptype_lut) == 2048, "gve_ptype_lut size");
_Static_assert(sizeof(struct gve_adminq_configure_device_resources) == 40, "configure_device_resources size");
_Static_assert(sizeof(struct gve_adminq_register_page_list) == 24, "register_page_list size");
_Static_assert(sizeof(struct gve_adminq_create_tx_queue) == 48, "create_tx_queue size");
_Static_assert(sizeof(struct gve_adminq_create_rx_queue) == 56, "create_rx_queue size");
_Static_assert(sizeof(struct gve_adminq_configure_rss) == 24, "configure_rss size");
_Static_assert(sizeof(struct gve_adminq_get_ptype_map) == 16, "get_ptype_map size");
_Static_assert(sizeof(struct gve_adminq_report_stats) == 24, "report_stats size");
_Static_assert(sizeof(struct gve_adminq_report_link_speed) == 8, "report_link_speed size");
_Static_assert(sizeof(struct gve_stats_entry) == 16, "stats entry size");
_Static_assert(sizeof(struct gve_stats_report) == 8, "stats report header size");
_Static_assert(sizeof(union gve_adminq_command) == 64, "gve_adminq_command size");
_Static_assert(sizeof(union gve_tx_desc) == 16, "gve_tx_desc size");
_Static_assert(sizeof(union gve_rx_data_slot) == 8, "gve_rx_data_slot size");
_Static_assert(sizeof(struct gve_rx_desc) == 64, "gve_rx_desc size");
_Static_assert(sizeof(struct gve_tx_pkt_desc_dqo) == 16, "gve_tx_pkt_desc_dqo size");
_Static_assert(sizeof(struct gve_tx_general_context_desc_dqo) == 16, "gve_tx_general_context_desc_dqo size");
_Static_assert(sizeof(union gve_tx_desc_dqo) == 16, "union gve_tx_desc_dqo size");
_Static_assert(sizeof(struct gve_tx_compl_desc) == 8, "gve_tx_compl_desc size");
_Static_assert(sizeof(struct gve_rx_desc_dqo) == 32, "gve_rx_desc_dqo size");
_Static_assert(sizeof(struct gve_rx_compl_desc_dqo) == 32, "gve_rx_compl_desc_dqo size");

static inline void gve_adminq_fill_configure_resources(
	union gve_adminq_command *cmd,
	uint64_t counter_array_paddr,
	uint64_t irq_db_paddr,
	uint32_t num_counters,
	uint32_t num_irq_dbs,
	uint8_t queue_format)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_CONFIGURE_DEVICE_RESOURCES);
	cmd->configure_device_resources.counter_array =
		__builtin_bswap64(counter_array_paddr);
	cmd->configure_device_resources.irq_db_addr =
		__builtin_bswap64(irq_db_paddr);
	cmd->configure_device_resources.num_counters =
		__builtin_bswap32(num_counters);
	cmd->configure_device_resources.num_irq_dbs =
		__builtin_bswap32(num_irq_dbs);
	cmd->configure_device_resources.irq_db_stride =
		__builtin_bswap32(sizeof(struct gve_irq_db));
	cmd->configure_device_resources.ntfy_blk_msix_base_idx =
		__builtin_bswap32(0);
	cmd->configure_device_resources.queue_format = queue_format;
}

static inline void gve_adminq_fill_create_tx_queue(
	union gve_adminq_command *cmd,
	uint32_t queue_id,
	uint64_t q_res_paddr,
	uint64_t tx_ring_paddr,
	uint32_t qpl_id,
	uint32_t ntfy_id,
	uint64_t tx_comp_ring_paddr,
	uint16_t tx_ring_size,
	uint16_t tx_comp_ring_size)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_CREATE_TX_QUEUE);
	cmd->create_tx_queue.queue_id = __builtin_bswap32(queue_id);
	cmd->create_tx_queue.queue_resources_addr =
		__builtin_bswap64(q_res_paddr);
	cmd->create_tx_queue.tx_ring_addr =
		__builtin_bswap64(tx_ring_paddr);
	cmd->create_tx_queue.queue_page_list_id =
		__builtin_bswap32(qpl_id);
	cmd->create_tx_queue.ntfy_id = __builtin_bswap32(ntfy_id);
	cmd->create_tx_queue.tx_comp_ring_addr =
		__builtin_bswap64(tx_comp_ring_paddr);
	cmd->create_tx_queue.tx_ring_size =
		__builtin_bswap16(tx_ring_size);
	cmd->create_tx_queue.tx_comp_ring_size =
		__builtin_bswap16(tx_comp_ring_size);
}

static inline void gve_adminq_fill_create_rx_queue(
	union gve_adminq_command *cmd,
	uint32_t queue_id,
	uint32_t index,
	uint32_t ntfy_id,
	uint64_t q_res_paddr,
	uint64_t rx_desc_ring_paddr,
	uint64_t rx_data_ring_paddr,
	uint32_t qpl_id,
	uint16_t rx_ring_size,
	uint16_t packet_buf_size,
	uint16_t rx_buff_ring_size)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_CREATE_RX_QUEUE);
	cmd->create_rx_queue.queue_id = __builtin_bswap32(queue_id);
	cmd->create_rx_queue.index = __builtin_bswap32(index);
	cmd->create_rx_queue.ntfy_id = __builtin_bswap32(ntfy_id);
	cmd->create_rx_queue.queue_resources_addr =
		__builtin_bswap64(q_res_paddr);
	cmd->create_rx_queue.rx_desc_ring_addr =
		__builtin_bswap64(rx_desc_ring_paddr);
	cmd->create_rx_queue.rx_data_ring_addr =
		__builtin_bswap64(rx_data_ring_paddr);
	cmd->create_rx_queue.queue_page_list_id =
		__builtin_bswap32(qpl_id);
	cmd->create_rx_queue.rx_ring_size =
		__builtin_bswap16(rx_ring_size);
	cmd->create_rx_queue.packet_buffer_size =
		__builtin_bswap16(packet_buf_size);
	cmd->create_rx_queue.rx_buff_ring_size =
		__builtin_bswap16(rx_buff_ring_size);
	cmd->create_rx_queue.enable_rsc = 0;
}

static inline void gve_adminq_fill_report_stats(
	union gve_adminq_command *cmd,
	uint64_t stats_report_len,
	uint64_t stats_report_addr,
	uint64_t interval)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_REPORT_STATS);
	cmd->report_stats.stats_report_len = __builtin_bswap64(stats_report_len);
	cmd->report_stats.stats_report_addr = __builtin_bswap64(stats_report_addr);
	cmd->report_stats.interval = __builtin_bswap64(interval);
}

static inline void gve_adminq_fill_report_link_speed(
	union gve_adminq_command *cmd,
	uint64_t link_speed_address)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_REPORT_LINK_SPEED);
	cmd->report_link_speed.link_speed_address =
		__builtin_bswap64(link_speed_address);
}

/*
 * Fill a CONFIGURE_RSS command. Zero-valued key or LUT arguments
 * store zero sizes and zero addresses, which instructs the device to
 * keep the current value for that field, exactly as the Linux gve
 * driver documents. paddr arguments are physical addresses: this
 * unikernel runs identity-mapped, so the virtual address is the
 * physical one.
 */
static inline void gve_adminq_fill_configure_rss(
	union gve_adminq_command *cmd,
	uint16_t hash_types,
	uint8_t hash_alg,
	uint64_t key_paddr, uint16_t key_size,
	uint64_t lut_paddr, uint16_t lut_size)
{
	__builtin_memset(cmd, 0, sizeof(*cmd));
	cmd->opcode = __builtin_bswap32(GVE_ADMINQ_CONFIGURE_RSS);
	cmd->configure_rss.hash_types = __builtin_bswap16(hash_types);
	cmd->configure_rss.hash_alg = hash_alg;
	if (key_paddr != 0 && key_size != 0) {
		cmd->configure_rss.hash_key_size = __builtin_bswap16(key_size);
		cmd->configure_rss.hash_key_addr =
			__builtin_bswap64(key_paddr);
	}
	if (lut_paddr != 0 && lut_size != 0) {
		cmd->configure_rss.hash_lut_size = __builtin_bswap16(lut_size);
		cmd->configure_rss.hash_lut_addr =
			__builtin_bswap64(lut_paddr);
	}
}

/*
 * Write the default RSS indirection table: entry i selects RX queue
 * i % num_queues, big-endian, like the table Linux sends. With zero
 * queues every entry selects queue 0.
 */
static inline void gve_rss_fill_lut(uint32_t *lut, uint32_t lut_size,
				    uint32_t num_queues)
{
	uint32_t i;

	for (i = 0; i < lut_size; i++) {
		uint32_t qid = (num_queues != 0) ? (i % num_queues) : 0U;

		lut[i] = __builtin_bswap32(qid);
	}
}

/*
 * Write a deterministic Toeplitz key: repeating descending bytes.
 * The device accepts any key of the advertised size. A fixed key makes
 * a flow land on the same RX queue in every run, so gate results stay
 * reproducible.
 */
static inline void gve_rss_fill_key(uint8_t *key, uint32_t key_size)
{
	uint32_t i;

	for (i = 0; i < key_size; i++)
		key[i] = (uint8_t)(0xffU - (i % 64U));
}

/*
 * Queue-pair budget. Each pair needs one TX and one RX notification
 * block, and one event counter backs each block, so the pair count is
 * bounded by the smaller queue-max and half the event counters.
 * Ticket a9b1936640.
 */
static inline uint32_t gve_queue_pairs_budget(uint32_t max_tx,
					      uint32_t max_rx,
					      uint32_t counters)
{
	uint32_t pairs = (max_tx < max_rx) ? max_tx : max_rx;
	uint32_t by_counters = counters / 2U;

	return (pairs < by_counters) ? pairs : by_counters;
}

static inline void gve_dqo_fill_tx_general_ctx_desc(
	struct gve_tx_general_context_desc_dqo *desc)
{
	__builtin_memset(desc, 0, sizeof(*desc));
	desc->cmd_dtype.dtype = GVE_TX_GENERAL_CTX_DESC_DTYPE_DQO;
}

static inline void gve_dqo_fill_tx_pkt_desc(
	struct gve_tx_pkt_desc_dqo *desc,
	uint64_t buf_addr,
	uint16_t compl_tag,
	uint16_t buf_size)
{
	__builtin_memset(desc, 0, sizeof(*desc));
	desc->buf_addr = buf_addr;
	desc->dtype = GVE_TX_PKT_DESC_DTYPE_DQO;
	desc->end_of_packet = 1;
	desc->checksum_offload_enable = 0;
	desc->report_event = ((compl_tag & 31U) == 1U) ? 1U : 0U;
	desc->compl_tag = compl_tag;
	desc->buf_size = buf_size & 0x3fffU;
}

static inline void gve_dqo_fill_tx_pkt_desc_ex(
	struct gve_tx_pkt_desc_dqo *desc,
	uint64_t buf_addr,
	uint16_t compl_tag,
	uint16_t buf_size,
	int csum_enable)
{
	gve_dqo_fill_tx_pkt_desc(desc, buf_addr, compl_tag, buf_size);
	desc->checksum_offload_enable = csum_enable ? 1U : 0U;
}

static inline void gve_gqi_fill_tx_pkt_desc(
	union gve_tx_desc *desc,
	uint64_t addr,
	uint16_t len)
{
	__builtin_memset(desc, 0, sizeof(*desc));
	desc->pkt.type_flags = GVE_TXD_STD;
	desc->pkt.desc_cnt = 1;
	desc->pkt.len = __builtin_bswap16(len);
	desc->pkt.seg_len = __builtin_bswap16(len);
	desc->pkt.addr = __builtin_bswap64(addr);
}

static inline void gve_gqi_fill_tx_pkt_desc_ex(
	union gve_tx_desc *desc,
	uint64_t addr,
	uint16_t len,
	int csum_enable,
	uint16_t csum_start,
	uint16_t csum_offset)
{
	gve_gqi_fill_tx_pkt_desc(desc, addr, len);
	if (csum_enable) {
		desc->pkt.type_flags |= GVE_TXF_L4CSUM;
		/* GQI stores both offsets in 16-bit words. */
		desc->pkt.l4_hdr_offset = (uint8_t)(csum_start >> 1);
		desc->pkt.l4_csum_offset = (uint8_t)(csum_offset >> 1);
	}
}

/* Ethernet header length without VLAN tags. */
#define GVE_ETH_HLEN			14U

/*
 * Checksum geometry for one contiguous packet. l4_hdr_off is the
 * transport header offset from the Ethernet frame start. l4_csum_off
 * is the checksum field offset from the transport header start.
 */
struct gve_tx_csum_geom {
	uint16_t l4_hdr_off;
	uint16_t l4_csum_off;
};

static inline int gve_csum_geometry_ipv4(const uint8_t *data, uint32_t len,
					 uint32_t l3_off,
					 struct gve_tx_csum_geom *geom)
{
	uint32_t ihl, total_len, l4_off, l4_end, field_off, min_len;
	uint16_t frag;
	uint8_t proto;

	if (len < l3_off + 20U || (data[l3_off] >> 4) != 4U)
		return 0;
	frag = (uint16_t)(((uint16_t)data[l3_off + 6U] << 8) |
			  data[l3_off + 7U]);
	if ((frag & 0x3fffU) != 0U)
		return 0;
	ihl = (uint32_t)(data[l3_off] & 0x0fU) * 4U;
	if (ihl < 20U || ihl > len - l3_off)
		return 0;
	total_len = ((uint32_t)data[l3_off + 2U] << 8) |
		    data[l3_off + 3U];
	if (total_len < ihl || total_len > len - l3_off)
		return 0;

	proto = data[l3_off + 9U];
	l4_off = l3_off + ihl;
	l4_end = l3_off + total_len;
	if (proto == 6U) {
		field_off = 16U;
		min_len = 20U;
	} else if (proto == 17U) {
		field_off = 6U;
		min_len = 8U;
	} else if (proto == 1U) {
		field_off = 2U;
		min_len = 8U;
	} else {
		return 0;
	}
	if (l4_end < l4_off + min_len ||
	    l4_off + field_off + 1U >= l4_end)
		return 0;

	geom->l4_hdr_off = (uint16_t)l4_off;
	geom->l4_csum_off = (uint16_t)field_off;
	return 1;
}

static inline int gve_csum_geometry_ipv6(const uint8_t *data, uint32_t len,
					 uint32_t l3_off,
					 struct gve_tx_csum_geom *geom)
{
	uint32_t payload_len, l4_off, l4_end, field_off, min_len;
	uint8_t proto;

	if (len < l3_off + 40U || (data[l3_off] >> 4) != 6U)
		return 0;
	payload_len = ((uint32_t)data[l3_off + 4U] << 8) |
		      data[l3_off + 5U];
	if (payload_len > len - l3_off - 40U)
		return 0;

	/* Extension headers and fragments need a separate geometry walk. */
	proto = data[l3_off + 6U];
	l4_off = l3_off + 40U;
	l4_end = l4_off + payload_len;
	if (proto == 6U) {
		field_off = 16U;
		min_len = 20U;
	} else if (proto == 17U) {
		field_off = 6U;
		min_len = 8U;
	} else if (proto == 58U) {
		field_off = 2U;
		min_len = 8U;
	} else {
		return 0;
	}
	if (l4_end < l4_off + min_len ||
	    l4_off + field_off + 1U >= l4_end)
		return 0;

	geom->l4_hdr_off = (uint16_t)l4_off;
	geom->l4_csum_off = (uint16_t)field_off;
	return 1;
}

/*
 * Parse Ethernet, VLAN, IPv4, and base IPv6 headers. The function
 * returns 1 only for a complete TCP, UDP, ICMP, or ICMPv6 checksum
 * field inside the packet. Unsupported or malformed packets return 0.
 */
static inline int gve_packet_csum_geometry(const uint8_t *data, uint32_t len,
					   struct gve_tx_csum_geom *geom)
{
	uint32_t l3_off = GVE_ETH_HLEN;
	uint32_t vlans = 0;
	uint16_t type;

	if (!data || !geom || len < GVE_ETH_HLEN)
		return 0;
	type = (uint16_t)(((uint16_t)data[12] << 8) | data[13]);
	while (type == 0x8100U || type == 0x88a8U || type == 0x9100U) {
		if (vlans >= 2U || len < l3_off + 4U)
			return 0;
		type = (uint16_t)(((uint16_t)data[l3_off + 2U] << 8) |
				  data[l3_off + 3U]);
		l3_off += 4U;
		vlans++;
	}
	if (type == 0x0800U)
		return gve_csum_geometry_ipv4(data, len, l3_off, geom);
	if (type == 0x86ddU)
		return gve_csum_geometry_ipv6(data, len, l3_off, geom);
	return 0;
}

/* GQI supplies a partial checksum for an unfragmented IP packet. */
static inline int gve_gqi_rx_data_valid(uint16_t flags_seq, uint16_t csum,
					const uint8_t *data, uint32_t len)
{
	uint16_t flags = GVE_RXFLG(flags_seq);
	struct gve_tx_csum_geom geom;

	if (csum == 0U ||
	    (flags & (GVE_RXF_ERR | GVE_RXF_FRAG)) != 0U ||
	    (flags & (GVE_RXF_IPV4 | GVE_RXF_IPV6)) == 0U)
		return 0;
	return gve_packet_csum_geometry(data, len, &geom);
}

/* DQO supplies protocol types and checksum status in its completion. */
static inline int gve_dqo_rx_data_valid(
	const struct gve_rx_compl_desc_dqo *desc,
	const struct gve_ptype_lut *lut)
{
	const struct gve_ptype_entry *ptype;

	if (!desc || !lut || !desc->l3_l4_processed || desc->rx_error ||
	    desc->ip_hdr_err || desc->udp_len_err || desc->raw_cs_invalid ||
	    desc->csum_l4_err || desc->csum_external_ip_err ||
	    desc->csum_external_udp_err)
		return 0;

	ptype = &lut->ptypes[desc->packet_type];
	if (ptype->l3_type == GVE_L3_TYPE_IPV4) {
		if (desc->csum_ip_err)
			return 0;
	} else if (ptype->l3_type == GVE_L3_TYPE_IPV6) {
		if (desc->ipv6_ex_add)
			return 0;
	} else {
		return 0;
	}

	switch (ptype->l4_type) {
	case GVE_L4_TYPE_TCP:
	case GVE_L4_TYPE_UDP:
	case GVE_L4_TYPE_ICMP:
		return 1;
	default:
		return 0;
	}
}

/*
 * Shared datapath logic helpers. Both the driver and the host unit
 * tests use these pure functions. Keep them free of device, memory,
 * and MMIO access.
 */

/*
 * Check a device-reported ring size. The driver masks every ring
 * index with cnt - 1, so cnt must be a non-zero power of two.
 * Return 1 when the size is usable and 0 otherwise.
 */
static inline int gve_ring_size_valid(uint16_t cnt)
{
	return (cnt != 0U) && (((uint32_t)cnt & ((uint32_t)cnt - 1U)) == 0U);
}

/*
 * Cap the advertised maximum MTU to what one receive buffer can
 * carry. The receive path delivers only frames that fit a single
 * buffer, so the payload bound is the buffer size minus the
 * Ethernet header. Jumbo advertisements above the cap must not
 * reach the stack, or oversized frames arrive as bogus packets
 * once a peer sends them. VLAN tags eat four more bytes from the
 * margin. Return the smaller of advertised and the cap.
 */
static inline uint16_t gve_max_mtu_capped(uint32_t advertised,
					  uint32_t rx_buf)
{
	uint32_t cap = (rx_buf > GVE_ETH_HLEN) ? (rx_buf - GVE_ETH_HLEN) : 0U;

	return (uint16_t)((advertised < cap) ? advertised : cap);
}

/*
 * Bound check for one TLV header inside the device-descriptor region.
 * off is the byte offset from the start of the descriptor buffer.
 * region is the usable byte count. hdr_sz is the TLV header size.
 * Return 1 when the whole header is inside the region.
 */
static inline int gve_tlv_hdr_fits(uint32_t off, uint32_t region,
				   uint32_t hdr_sz)
{
	return (off <= region) && ((region - off) >= hdr_sz);
}

/*
 * Bound check for the bytes a parser reads from one TLV body. The
 * parser reads struct_sz bytes, so require body_len to cover them
 * and require struct_sz to stay inside the region. A body_len that
 * reaches past the region still allows the read: the bytes the
 * parser touches stay inside the region, and the walk stops when it
 * advances past the region.
 */
static inline int gve_tlv_body_fits(uint32_t off, uint32_t body_len,
				    uint32_t struct_sz, uint32_t region)
{
	return (body_len >= struct_sz) &&
	       gve_tlv_hdr_fits(off, region, struct_sz);
}

/*
 * Check a caller queue-size request against the driver policy.
 * The driver creates each ring at the size the device descriptor
 * reports, and queue_info_get advertises that size as both nb_min
 * and nb_max. nb_desc 0 asks for the driver default. Return 1 when
 * the request is 0 or the fixed size, and 0 for anything else.
 */
static inline int gve_ring_request_ok(uint32_t nb_desc, uint32_t fixed)
{
	return (nb_desc == 0U) || (nb_desc == fixed);
}

/*
 * Report whether the producer may write need more ring entries.
 * head and tail are free-running entry counters. capacity is the
 * largest number of entries that may be outstanding. Callers must
 * keep capacity at or below UINT32_MAX / 2. The uint32 subtraction
 * stays correct when the counters wrap at 2^32.
 */
static inline int gve_ring_has_space(uint32_t head, uint32_t tail,
				     uint32_t need, uint32_t capacity)
{
	return (tail + need - head) <= capacity;
}

/*
 * Producer reserve for one DQO send: two ring entries for the
 * context and packet descriptor pair, plus a gap between device
 * head and driver tail. The gap mirrors GVE_TX_MIN_DESC_PREVENT_
 * CACHE_OVERLAP in the Linux gve driver: the device fetches
 * descriptors a few entries ahead of its reported head.
 */
#define GVE_TX_DQO_CACHE_GAP		4U
#define GVE_TX_DQO_WRITE_RESERVE	(2U + GVE_TX_DQO_CACHE_GAP)

/*
 * Move the TX head toward the ring index that the device reports.
 * new_idx is the absolute ring slot index from a DESC completion
 * tx_head field. The helper picks the free-running counter
 * congruent to new_idx between head and tail. It never moves head
 * past tail. A report congruent with the current head advances
 * nothing, so an ambiguous full-ring report keeps the driver on the
 * safe side.
 */
static inline uint32_t gve_ring_advance_head(uint32_t head, uint32_t tail,
					     uint16_t cnt, uint32_t new_idx)
{
	uint32_t mask = (uint32_t)cnt - 1U;
	uint32_t adv = (new_idx - (head & mask)) & mask;
	uint32_t inflight = tail - head;

	if (adv > inflight)
		return tail;
	return head + adv;
}

/*
 * Chain length accumulator with a hard bound. The total stays in
 * uint32 space, so a chain cannot wrap past a 16-bit bound check.
 */
struct gve_chain_acc {
	uint32_t total;
	uint32_t max;
};

static inline void gve_chain_acc_init(struct gve_chain_acc *acc, uint32_t max)
{
	acc->total = 0U;
	acc->max = max;
}

/*
 * Add one segment length to the chain total. Reject a zero segment,
 * a segment larger than max, and a total larger than max. Return 0
 * on success and -1 on rejection. On rejection the total is unchanged.
 */
static inline int gve_chain_acc_add(struct gve_chain_acc *acc, uint32_t seg_len)
{
	if (seg_len == 0U || seg_len > acc->max)
		return -1;
	if (acc->total + seg_len > acc->max)
		return -1;
	acc->total += seg_len;
	return 0;
}

/*
 * Return the maximum number of GQI TX packets that may be in
 * flight. One descriptor uses one ring slot. In QPL mode the pages
 * repeat every nqp slots when nqp is a power of two, so the smaller
 * bound wins. When nqp is zero or not a power of two the driver
 * cannot bound page aliasing cheaply, so it serializes sends.
 */
static inline uint32_t gve_gqi_tx_capacity(uint32_t cnt, uint32_t nqp,
					   int qpl)
{
	if (!qpl)
		return cnt;
	if (nqp == 0U || (nqp & (nqp - 1U)) != 0U)
		return 1U;
	return (nqp < cnt) ? nqp : cnt;
}

/* Ethernet minimum frame length. The driver pads short TX frames up. */
#define GVE_TX_MIN_FRAME_LEN		60U

/* Return the transmit length after minimum-frame padding. */
static inline uint32_t gve_tx_pad_len(uint32_t total)
{
	return (total < GVE_TX_MIN_FRAME_LEN) ? GVE_TX_MIN_FRAME_LEN : total;
}

/*
 * Decide whether a received frame fits the netbuf data area.
 * pkt_len is the frame length. cap is the writable space from the
 * netbuf data pointer to the end of the buffer: buflen minus
 * headroom. Do not pass uk_netbuf_tailroom() here. The lwIP glue
 * presets len to the whole receive area (lwip_alloc_netbuf), so
 * tailroom is always 0 on an RX netbuf and would drop every frame.
 * Return 1 when the copy is safe and 0 when the driver must drop
 * the frame.
 */
static inline int gve_rx_fits_netbuf(uint32_t pkt_len, uint32_t cap)
{
	return (pkt_len > 0U) && (pkt_len <= cap);
}

/*
 * Decide whether to ring the DQO RX buffer refill doorbell.
 * unnotified counts reposts since the last doorbell. Ring when the
 * count reaches the threshold. The caller also rings once per
 * receive call when unnotified reposts remain.
 */
static inline int gve_rx_refill_should_ring(uint32_t unnotified,
					    uint32_t thresh)
{
	return unnotified >= thresh;
}

/*
 * Decide whether the device reports an established link. Pass the
 * host-endian value of the big-endian BAR0 device_status register.
 * Passing cloud runs read device_status = 0x00000004 with the link
 * up, so bit GVE_DEVICE_STATUS_LINK_STATUS_MASK is the link bit on
 * this device. Return 1 when the link is up and 0 when down.
 */
static inline int gve_link_is_up(uint32_t dev_status)
{
	return (dev_status & GVE_DEVICE_STATUS_LINK_STATUS_MASK) != 0U;
}

#define GVE_TX_STATS_PER_QUEUE		6U
#define GVE_RX_STATS_PER_QUEUE		6U
#define GVE_STATS_REPORT_INTERVAL_MS	20000ULL

/* Return the DMA region size for the driver and NIC statistics. */
static inline size_t gve_stats_report_size(uint32_t max_queues)
{
	return sizeof(struct gve_stats_report) +
	       (size_t)max_queues *
	       (GVE_TX_STATS_PER_QUEUE + GVE_RX_STATS_PER_QUEUE) *
	       sizeof(struct gve_stats_entry);
}

/*
 * Decide whether one QPL registration stays inside the device page
 * budget. max_registered_pages comes from the device descriptor. A
 * device that reports 0 sets no limit, so the check passes. total is
 * the page count the driver already registered. Return 1 when the
 * registration fits and 0 when the driver must refuse it.
 */
static inline int gve_qpl_within_limit(uint64_t total, uint64_t num_pages,
				       uint64_t max_pages)
{
	if (max_pages == 0ULL)
		return 1;
	return (total + num_pages) <= max_pages;
}

/*
 * Decide whether one page-table translation result can be a device
 * DMA address for a driver buffer. uk_paging_virt_to_phys() reports
 * an unmapped address through an assert in debug builds. A release
 * build reads whatever the entry holds: a missing mapping comes back
 * as the page offset alone, and an all-ones entry comes back as the
 * all-ones word. A unikraft heap frame is never physical page 0, so
 * both values indicate a failed translation. Return 1 when the
 * caller may use the address. Ticket dd5b22a059.
 */
static inline int gve_dma_paddr_is_valid(uint64_t paddr)
{
	return (paddr >= GVE_PAGE_SIZE) && (paddr != ~0ULL);
}

/*
 * Decide whether two neighboring virtual pages are neighboring
 * physical frames. prev is the device address of one page start,
 * next the device address of the page immediately after it. The
 * driver may describe a buffer with one DMA address only when every
 * page of the buffer follows the previous one with no gap. That is
 * the rule the core uksglist code applies when it counts segments.
 * The unsigned subtraction wraps on a reversed pair, so a bogus
 * next value fails. Return 1 when the frames are adjacent. Ticket
 * dd5b22a059.
 */
static inline int gve_dma_pages_adjacent(uint64_t prev, uint64_t next)
{
	return (next - prev) == GVE_PAGE_SIZE;
}

#define GVE_BAR_WINDOW_SIZE	(1ULL << 30)	/* one 1 GiB PDPT window */

/*
 * Decide whether one BAR fits the driver's single-window mapping.
 * gve_map_bar maps one 1 GiB-aligned physical window per BAR slot.
 * The map therefore only works when the BAR is present, at most
 * 1 GiB large, and fully inside one 1 GiB-aligned window. A BAR
 * that crosses a window boundary would land only partly in the map,
 * so the driver must refuse such a device. Return 1 when the window
 * covers the whole BAR and 0 otherwise. Ticket ad4bd33ab8.
 */
static inline int gve_bar_fits_window(uint64_t base, uint64_t size)
{
	if (base == 0ULL || size == 0ULL)
		return 0;
	if (size > GVE_BAR_WINDOW_SIZE)
		return 0;
	if ((base >> 30) != ((base + size - 1ULL) >> 30))
		return 0;
	return 1;
}

/*
 * Decode a memory BAR size from the config-space size probe. The
 * probe writes all ones to the BAR and reads the decode mask back.
 * For a memory BAR the low four bits carry the type; the address
 * bits hold the inverse size mask. A BAR that is not implemented
 * reads back all ones and decodes to 16 bytes, which no caller
 * accepts because the smallest register layout is larger. Return
 * the size in bytes. Ticket ad4bd33ab8.
 */
static inline uint64_t gve_bar_size_from_mask(uint32_t mask)
{
	uint64_t bits = (uint64_t)(mask & ~0xfU);

	return (~bits & 0xffffffffULL) + 1ULL;
}

/*
 * Decide whether one device-reported doorbell index is safe for a
 * 32-bit write into BAR2. The driver writes db_bar2[db_index], so
 * the last accessed byte must stay inside the BAR2 window.
 *
 * Device truth from cloud runs: GCP gVNIC allocates sparse device
 * indexes far above num_ntfy_blks. Passing runs show RX0 db=132096
 * and TX0 db=133120 with num_ntfy_blks=2. num_ntfy_blks bounds the
 * interrupt notification ids, not the doorbell indexes, so the
 * window bound alone is the correct check: any index inside it
 * cannot write outside the mapped BAR2. Run ukg-1029-010754 proved
 * the earlier num_ntfy bound rejects valid device values. Return 1
 * when the write fits and 0 when the driver must refuse the queue.
 * Ticket 7af135385d.
 */
static inline int gve_doorbell_in_range(uint32_t db_idx, uint64_t bar2_size)
{
	uint64_t last_byte;

	if (bar2_size < 4ULL)
		return 0;
	last_byte = (uint64_t)db_idx * 4ULL + 3ULL;
	return last_byte < bar2_size;
}

/*
 * Cap a requested notification-block count at the number of event
 * counters the device reports. The device may write one irq db index
 * and one counter per notification block, so an advertised count
 * above the counter budget would let device writes run past the two
 * arrays the driver allocates. The driver needs at least two blocks,
 * one TX plus one RX. Return the capped count, or 0 when the device
 * budget cannot support one queue pair. Ticket 0b923396ef.
 */
static inline uint32_t gve_ntfy_cap(uint32_t want, uint32_t counters)
{
	if (counters < 2U || want < 2U)
		return 0;
	return want < counters ? want : counters;
}

/*
 * PCI MSI-X capability (PCI r3.0 section 6.8.2). The gVNIC device
 * raises RX events through MSI-X entries placed in one of its BARs.
 * The driver walks the capability list, programs one entry per RX
 * notification block, and masks every other entry. Ticket eae6a73726.
 *
 * Names carry a GVE_ prefix on purpose: the platform exposes no
 * generic MSI-X helper, so these constants stay driver-private.
 *
 * Capability dword layout, offsets from the capability base:
 *   +0  byte 0: capability id, byte 1: next pointer, word at +2: control
 *   +4  table offset (bits 31:3) and BIR (bits 2:0)
 *   +8  PBA offset (bits 31:3) and BIR (bits 2:0)
 */
#define GVE_PCI_CAP_LIST_PTR		0x34U	/* first capability entry */
#define GVE_PCI_CFG_DWORD_STATUS	0x04U	/* status dword, low word */
#define GVE_PCI_STATUS_CAP_LIST		(1U << 4)
#define GVE_PCI_CAP_ID_MSIX		0x11U
#define GVE_MSIX_DWORD_IDNEXT		0U	/* id, next, control word */
#define GVE_MSIX_DWORD_TBLOFF		4U	/* table offset / BIR */
/* Control word (the high half of the ID/next dword) bit fields. */
#define GVE_MSIX_CTRL_ENABLE		0x8000U	/* bit 15: MSI-X enable */
#define GVE_MSIX_CTRL_MASKALL		0x4000U	/* bit 14: function mask */
#define GVE_MSIX_CTRL_SIZE(cw)		(((cw) & 0x7ffU) + 1U)
#define GVE_MSIX_TBL_BIR(off_reg)	((off_reg) & 0x7U)
#define GVE_MSIX_TBL_OFF(off_reg)	((off_reg) & ~0x7U)
#define GVE_MSIX_ENTRY_SIZE		16U
#define GVE_MSIX_ENTRY_ADDR_LO		0U
#define GVE_MSIX_ENTRY_ADDR_HI		4U
#define GVE_MSIX_ENTRY_DATA		8U
#define GVE_MSIX_ENTRY_CTRL		12U
#define GVE_MSIX_ENTRY_CTRL_MASK	1U
/* MSI message address: xAPIC base, physical destination, fixed mode.
 * Destination APIC id 0 is the boot core, where the netif, its
 * dispatcher thread, and the stack all run in this unikernel.
 */
#define GVE_MSI_ADDR_LO			0xfee00000U
#define GVE_MSIX_XAPIC_ADDR_BASE	0xFEE00000ULL

static inline uint64_t gve_msix_address_from_id(uint64_t apic_id)
{
	return GVE_MSIX_XAPIC_ADDR_BASE | (apic_id << 12);
}

static inline int gve_msix_range_fits(uint32_t off, uint32_t len,
				      uint32_t bar_size)
{
	return off <= bar_size && len <= bar_size - off;
}

/*
 * Build a target map for notification blocks and the final mgmt vector.
 * IO blocks share a target with their queue pair. An empty list uses
 * modulo targeting. A malformed list returns -1.
 */
static inline int gve_msix_targets(uint32_t nvec, const char *lcpu_list,
				   uint32_t ncpus, uint32_t *out_lcpu)
{
	uint32_t targets[GVE_MSIX_MAX_IRQS];
	uint32_t count = 0;
	uint32_t pairs;
	uint32_t q;
	const char *p = lcpu_list;

	if (!out_lcpu || nvec < 3 || (nvec & 1U) == 0 ||
	    nvec > GVE_MSIX_MAX_IRQS)
		return -1;
	if (ncpus < 1)
		ncpus = 1;
	pairs = (nvec - 1U) / 2U;
	out_lcpu[nvec - 1] = 0;
	if (!p || *p == '\0') {
		for (q = 0; q < 2U * pairs; q++)
			out_lcpu[q] = (q % pairs) % ncpus;
		return 0;
	}

	for (;;) {
		uint32_t val = 0;
		int digits = 0;

		while (*p == ' ' || *p == '\t')
			p++;
		while (*p >= '0' && *p <= '9') {
			uint32_t digit = (uint32_t)(*p - '0');

			if (val > (UINT32_MAX - digit) / 10U)
				return -1;
			val = val * 10U + digit;
			p++;
			digits++;
		}
		if (digits == 0 || val >= ncpus || count >= GVE_MSIX_MAX_IRQS)
			return -1;
		targets[count++] = val;
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '\0')
			break;
		if (*p != ',')
			return -1;
		p++;
		if (*p == '\0')
			return -1;
	}
	for (q = 0; q < 2U * pairs; q++)
		out_lcpu[q] = targets[(q % pairs) % count];
	return (int)count;
}

/*
 * Static platform IRQ boundary (ticket d9cdb2c635).
 * IRQs below 17 belong to legacy or platform devices (PIT 0, IPI 13
 * and 14, LAPIC timer 16). The MSI-X pool must skip them.
 */
#define GVE_MSIX_MIN_IRQ		17U
#define GVE_MSIX_MAX_SKIPPED_IRQS	17U

/*
 * MSI-X IRQ reservation logic (ticket d9cdb2c635).
 * Reserve want IRQs, skipping platform static IRQs below GVE_MSIX_MIN_IRQ.
 * Skipped IRQs stay retained in a temporary buffer until the reservation
 * completes or fails. A first-fit allocator then does not loop on the same
 * low IRQ.
 */
static inline int gve_msix_reserve_irqs(uint16_t *pool, uint32_t want,
					int (*alloc_fn)(unsigned int *irq, void *arg),
					void (*free_fn)(unsigned int *irq, void *arg),
					void *arg)
{
	unsigned int skipped[GVE_MSIX_MAX_SKIPPED_IRQS];
	uint32_t num_skipped = 0U;
	uint32_t i, j;
	int rc = 0;

	for (i = 0; i < want; i++) {
		for (;;) {
			unsigned int irq = 0U;

			if (alloc_fn(&irq, arg) != 0) {
				rc = -1;
				goto out_cleanup;
			}
			if (irq >= GVE_MSIX_MIN_IRQ) {
				pool[i] = (uint16_t)(irq + 1U);
				break;
			}
			if (num_skipped >= GVE_MSIX_MAX_SKIPPED_IRQS) {
				free_fn(&irq, arg);
				rc = -1;
				goto out_cleanup;
			}
			skipped[num_skipped++] = irq;
		}
	}

out_cleanup:
	for (j = 0; j < num_skipped; j++)
		free_fn(&skipped[j], arg);

	if (rc != 0) {
		for (j = 0; j < i; j++) {
			unsigned int irq;

			if (pool[j] == 0U)
				continue;
			irq = pool[j] - 1U;
			free_fn(&irq, arg);
			pool[j] = 0U;
		}
	}
	return rc;
}

/*
 * Unwind actions for the MSI-X probe error path (ticket 0005e7ce7e).
 * An entry of the IRQ pool stores irq + 1, and 0 means the entry
 * holds nothing. The enable bit lives in the MSI-X capability
 * control word.
 */
#define GVE_MSIX_UNWIND_IRQS		(1U << 0)	/* free pool irqs */
#define GVE_MSIX_UNWIND_CTRL		(1U << 1)	/* clear the enable bit */

/*
 * Decide what the MSI-X error path must unwind for one device
 * state. The pool array records the held irqs, and ctrl_on says
 * whether the probe wrote the MSI-X enable bit. The reservation
 * path and the teardown path share these flags, so an early stop in
 * the pool loop and the probe error path release exactly what the
 * probe took. Return the flag set.
 */
static inline unsigned int gve_msix_unwind_flags(const uint16_t *pool,
						 uint32_t pool_len,
						 int ctrl_on)
{
	unsigned int flags = 0U;
	uint32_t i;

	for (i = 0; i < pool_len; i++) {
		if (pool[i] != 0U) {
			flags |= GVE_MSIX_UNWIND_IRQS;
			break;
		}
	}
	if (ctrl_on != 0)
		flags |= GVE_MSIX_UNWIND_CTRL;
	return flags;
}

/*
 * Decide whether thread context must report MSI-X RX events. The ISR
 * only counts events: printing from interrupt context can deadlock on
 * the console lock (ticket cc8e850241). The receive path calls this
 * helper with the per-queue event count and the marker flag. Return 1
 * when events arrived and the gate marker has not printed yet. The
 * caller then claims the one-shot print with an atomic exchange.
 */
static inline int gve_msix_marker_due(uint32_t events, uint8_t marker_done)
{
	return (events != 0U) && (marker_done == 0U);
}

/*
 * DQO IRQ doorbell values. The device masks a notification block when
 * it delivers an MSI-X event. Writing the enable bit to the block's
 * IRQ doorbell re-arms it. The NO_UPDATE code keeps the interrupt
 * interval that the first arm programmed. The values match the Linux
 * gve driver. Ticket eae6a73726.
 */
#define GVE_ITR_ENABLE_BIT_DQO		(1U << 0)
#define GVE_ITR_NO_UPDATE_DQO		(3U << 3)
#define GVE_ITR_INTERVAL_DQO_SHIFT	5U
#define GVE_ITR_INTERVAL_DQO_MASK	((1U << 12) - 1U)
#define GVE_ITR_DEFAULT_USEC		8U
#define GVE_ITR_REARM_DQO		(GVE_ITR_NO_UPDATE_DQO | \
					 GVE_ITR_ENABLE_BIT_DQO)

/*
 * Arm value for one interval in microseconds. The interval field has
 * 2 us granularity, so the value shifts after the divide. Pure, so the
 * host test in tests/test_gve.c can check it.
 */
static inline uint32_t gve_itr_arm_value_dqo(uint32_t interval_us)
{
	uint32_t val = GVE_ITR_ENABLE_BIT_DQO;

	val |= ((interval_us >> 1) & GVE_ITR_INTERVAL_DQO_MASK)
	       << GVE_ITR_INTERVAL_DQO_SHIFT;
	return val;
}

#endif /* __UK_DRV_GVE_H__ */
