/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef __UK_DRV_GVE_RECOVERY_H__
#define __UK_DRV_GVE_RECOVERY_H__

#include <errno.h>
#include <stdint.h>

struct gve_device;

struct gve_recovery_ops {
	int (*save)(struct gve_device *gdev);
	int (*reset_wait)(struct gve_device *gdev);
	int (*free_resources)(struct gve_device *gdev);
	int (*reinit)(struct gve_device *gdev);
	int (*configure)(struct gve_device *gdev);
	int (*msix_probe)(struct gve_device *gdev);
	int (*msix_configure)(struct gve_device *gdev);
	int (*recreate)(struct gve_device *gdev);
	int (*start)(struct gve_device *gdev);
};

static inline int gve_recovery_enter(int *active)
{
	if (*active)
		return 1;
	*active = 1;
	return 0;
}

static inline void gve_recovery_exit(int *active)
{
	*active = 0;
}

static inline int gve_recovery_generation_changed(uint32_t before,
						 uint32_t after)
{
	return before != after;
}

/*
 * Run one recovery pass. The operations are injectable so host tests can
 * inject a reset failure and verify ordering without MMIO or a device.
 */
static inline int gve_recovery_run(const struct gve_recovery_ops *ops,
				   struct gve_device *gdev, int *active,
				   uint32_t *generation, int *recovery_rc,
				   int was_running)
{
	int rc;

	if (!ops || !gdev || !active || !generation || !recovery_rc ||
	    !ops->save || !ops->reset_wait || !ops->free_resources ||
	    !ops->reinit || !ops->configure || !ops->msix_probe ||
	    !ops->msix_configure || !ops->recreate)
		return -EINVAL;
	if (gve_recovery_enter(active) != 0)
		return -EBUSY;
	*recovery_rc = -EIO;

	rc = ops->save(gdev);
	if (rc == 0)
		rc = ops->reset_wait(gdev);
	if (rc == 0) {
		(*generation)++;
		rc = ops->free_resources(gdev);
	}
	if (rc == 0)
		rc = ops->reinit(gdev);
	if (rc == 0)
		rc = ops->configure(gdev);
	if (rc == 0)
		rc = ops->msix_probe(gdev);
	if (rc == 0)
		rc = ops->msix_configure(gdev);
	if (rc == 0)
		rc = ops->recreate(gdev);
	if (rc == 0 && was_running && ops->start)
		rc = ops->start(gdev);

	*recovery_rc = rc;
	gve_recovery_exit(active);
	return rc;
}

#endif
