/* SPDX-License-Identifier: GPL-2.0-only
 * zx279131-pon-calibrate.c - SKD848 GN28L95 BOSA optical calibration.
 *
 * Derived verbatim from ZWRT native zte-core/src/pon_calibrate.c
 * program_gn28l95_ascii() + bosa_unlock_ff() + load_ascii_reg_table(),
 * standalone so zx279131 (no NPU / no /dev/zte-pon) can use the exact
 * same proven OEM calibration sequence from the retained wlan JFFS2.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static void calib_usleep(unsigned int us)
{
	struct timespec ts = { .tv_sec = us / 1000000U,
			       .tv_nsec = (long)(us % 1000000U) * 1000L };
	nanosleep(&ts, NULL);
}

static int bosa_read(int fd, uint8_t addr, uint8_t reg,
		     uint8_t *out, uint16_t len)
{
	struct i2c_msg msgs[2] = {
		{ .addr = addr, .flags = 0, .len = 1, .buf = &reg },
		{ .addr = addr, .flags = I2C_M_RD, .len = len, .buf = out },
	};
	struct i2c_rdwr_ioctl_data rdwr = { .msgs = msgs, .nmsgs = 2 };
	return ioctl(fd, I2C_RDWR, &rdwr) < 0 ? -errno : 0;
}

static int bosa_write_delay(int fd, uint8_t addr, uint8_t reg,
			    uint8_t val, unsigned int delay_us,
			    uint32_t *wrote_cnt)
{
	uint8_t buf[2] = { reg, val };
	struct i2c_msg msg = { .addr = addr, .flags = 0, .len = 2, .buf = buf };
	struct i2c_rdwr_ioctl_data rdwr = { .msgs = &msg, .nmsgs = 1 };
	int rc = -EIO;

	for (int t = 0; t < 3; t++) {
		if (ioctl(fd, I2C_RDWR, &rdwr) >= 0) {
			rc = 0;
			break;
		}
		rc = -errno;
		calib_usleep(1000);
	}
	if (rc == 0) {
		if (wrote_cnt)
			(*wrote_cnt)++;
		if (delay_us > 0)
			calib_usleep(delay_us);
	}
	return rc;
}

static int bosa_select_page(int fd, uint8_t page, unsigned int delay_us)
{
	return bosa_write_delay(fd, 0x51U, 0x7fU, page, delay_us, NULL);
}

static int bosa_unlock_ff(int fd)
{
	int rc = 0;
	for (int r = 0x7b; r <= 0x7e && !rc; r++)
		rc = bosa_write_delay(fd, 0x51U, (uint8_t)r, 0xffU, 3000U, NULL);
	return rc;
}

static bool parse_hex_token_byte(const char *tok, uint8_t *out)
{
	if (!tok || !*tok)
		return false;
	while (*tok && isspace((unsigned char)*tok))
		tok++;
	if (*tok == '"' || *tok == '\'')
		tok++;
	if (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X'))
		tok += 2;
	if (!isxdigit((unsigned char)tok[0]))
		return false;
	char *end = NULL;
	unsigned long v = strtoul(tok, &end, 16);
	if (!end || v > 0xffUL)
		return false;
	while (*end && isspace((unsigned char)*end))
		end++;
	if (*end == '"' || *end == '\'')
		end++;
	while (*end && isspace((unsigned char)*end))
		end++;
	if (*end != '\0' && *end != ',' && *end != ';' && *end != '#')
		return false;
	*out = (uint8_t)v;
	return true;
}

static int load_ascii_reg_table(const char *path, uint8_t start_reg,
				uint8_t end_reg,
				uint8_t vals[256], bool present[256])
{
	FILE *fp = fopen(path, "r");
	char line[256];
	unsigned int seq_idx = 0;
	unsigned int max_len = (unsigned int)end_reg - (unsigned int)start_reg + 1U;

	memset(vals, 0, 256);
	memset(present, 0, 256 * sizeof(bool));
	if (!fp)
		return -errno;

	while (fgets(line, sizeof(line), fp)) {
		char *p = line;
		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p || *p == '#' || *p == ';' || *p == '/' || *p == '[')
			continue;

		char *save = NULL;
		char *t1 = strtok_r(p, " \t:=\r\n", &save);
		char *t2 = strtok_r(NULL, " \t:=\r\n", &save);
		if (!t1)
			continue;

		unsigned int reg_u = 0;
		uint8_t val = 0;
		if (t2) {
			if (!parse_hex_token_byte(t2, &val))
				continue;
			if (seq_idx >= max_len)
				continue;
			reg_u = (unsigned int)start_reg + seq_idx;
			seq_idx++;
		} else if (parse_hex_token_byte(t1, &val)) {
			if (seq_idx >= max_len)
				continue;
			reg_u = (unsigned int)start_reg + seq_idx;
			seq_idx++;
		} else {
			continue;
		}
		vals[reg_u] = val;
		present[reg_u] = true;
	}
	fclose(fp);
	return 0;
}

static int file_exists_nonempty(const char *dir, const char *name,
				char *out, size_t out_sz)
{
	char p[768];
	if (snprintf(p, sizeof(p), "%s/%s", dir, name) >= (int)sizeof(p))
		return 0;
	FILE *fp = fopen(p, "r");
	if (!fp)
		return 0;
	int ch = fgetc(fp);
	fclose(fp);
	if (ch == EOF)
		return 0;
	if (snprintf(out, out_sz, "%s", p) >= (int)out_sz)
		return 0;
	return 1;
}

/* Program Semtech GN28L95 from 5 OEM ASCII files per bobtest
 * `write_all_datas_to_GN28L95 @ 0x11664..0x117f8`:
 *  Page 0x00 A2_Lower.txt (0x00..0x7a, full 123B incl. 0x6e control) ->
 *  Page 0x04 Bias_LUT.txt (0x80..0xff) ->
 *  Page 0x05 Modualtion_LUT.txt (0x80..0xff) ->
 *  Page 0x06 APD_LUT.txt (0xc0..0xff) ->
 *  Page 0x02 A2_Table_2.txt (0x80..0xff) -> 0x7f = 0x02.
 */
static int program_gn28l95_ascii(int fd, const char *base_dir,
				 uint32_t *wrote_out)
{
	int rc = bosa_unlock_ff(fd);

	static const struct {
		uint8_t page;
		uint8_t start_reg;
		uint8_t end_reg;
		const char *c1;
		const char *c2;
	} tbls[] = {
		{ 0x00U, 0x00U, 0x7aU, "A2_Lower.txt",       NULL },
		{ 0x04U, 0x80U, 0xffU, "Bias_LUT.txt",       NULL },
		{ 0x05U, 0x80U, 0xffU, "Modualtion_LUT.txt", "Modulation_LUT.txt" },
		{ 0x06U, 0xc0U, 0xffU, "APD_LUT.txt",        "apd_LUT.txt" },
		{ 0x02U, 0x80U, 0xffU, "A2_Table_2.txt",     "Table_02.txt" },
	};

	for (size_t i = 0; i < sizeof(tbls) / sizeof(tbls[0]) && !rc; i++) {
		char fp[768];
		if (!file_exists_nonempty(base_dir, tbls[i].c1, fp, sizeof(fp)) &&
		    (!tbls[i].c2 ||
		     !file_exists_nonempty(base_dir, tbls[i].c2, fp, sizeof(fp))))
			continue;
		uint8_t vals[256];
		bool pres[256];
		if (load_ascii_reg_table(fp, tbls[i].start_reg, tbls[i].end_reg,
					 vals, pres) < 0)
			continue;
		rc = bosa_select_page(fd, tbls[i].page, 5000U);
		for (int r = tbls[i].start_reg; r <= tbls[i].end_reg && !rc; r++) {
			if (!pres[r])
				continue;
			rc = bosa_write_delay(fd, 0x51U, (uint8_t)r, vals[r],
					      3000U, wrote_out);
		}
	}

	if (!rc && *wrote_out == 0U) {
		fprintf(stderr, "zx279131-pon-calibrate: GN28L95 parsed 0 bytes from %s\n",
			base_dir);
		return -ENODATA;
	}

	if (!rc) {
		(void)bosa_select_page(fd, 0x02U, 20000U);
		uint8_t a2_60[10];
		(void)bosa_read(fd, 0x51U, 0x60U, a2_60, 10U);
	}
	return rc;
}

int main(int argc, char **argv)
{
	const char *dir = "/tmp/zx279131-pon-calib/GN28L95_datas";
	int bus = 0;
	int fd;
	uint32_t wrote = 0;
	int rc;

	if (argc > 1)
		dir = argv[1];
	if (argc > 2)
		bus = atoi(argv[2]);

	char dev[32];
	snprintf(dev, sizeof(dev), "/dev/i2c-%d", bus);
	fd = open(dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "zx279131-pon-calibrate: open %s: %s\n", dev, strerror(errno));
		return 1;
	}
	if (ioctl(fd, I2C_SLAVE, 0x51) < 0) {
		fprintf(stderr, "zx279131-pon-calibrate: I2C_SLAVE 0x51: %s\n", strerror(errno));
		close(fd);
		return 1;
	}

	rc = program_gn28l95_ascii(fd, dir, &wrote);
	close(fd);
	if (rc) {
		fprintf(stderr, "zx279131-pon-calibrate: failed (%d), wrote %u bytes\n", rc, wrote);
		return 1;
	}
	printf("zx279131-pon-calibrate: GN28L95 calibrated %u bytes from %s\n", wrote, dir);
	return 0;
}
