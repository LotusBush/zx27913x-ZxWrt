/* ZX279131 standalone entry for ZWRT native zte_pon_calibrate_main() */
#include "zte_core.h"
#include "zte_pond.h"
#include <errno.h>
#include <string.h>

/* ZX279131 SKD848 uses OEM GN28L95 ASCII tables in wlan JFFS2, never the
 * ZX279133 BOB binary container path. */
int zte_ponctl_calibrate_bin_run(const char *blob_path, int bus, bool force,
				 struct zte_pon_bin_calib_res *res_out)
{
	(void)blob_path; (void)bus; (void)force;
	if (res_out)
		memset(res_out, 0, sizeof(*res_out));
	return -ENOSYS;
}

int main(int argc, char **argv)
{
	return zte_pon_calibrate_main(argc, argv);
}
