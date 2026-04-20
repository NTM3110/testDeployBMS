/*
 * modbus_rtu_scan_range_debug_regs_1_3.c
 *
 * Defaults: 9600 N 8 1
 * Custom scan range: slave_start..slave_end
 *
 * Reads: Holding Registers 01..03 (1-based) => addresses 0..2 (0-based), quantity = 3
 *
 * Shows request/response frames using libmodbus debug output (printed to stderr).
 *
 * Build:
 *   sudo apt-get install -y libmodbus-dev
 *   gcc -O2 -Wall -Wextra -o modbus_scan_dbg modbus_rtu_scan_range_debug_regs_1_3.c -lmodbus
 *
 * Run:
 *   ./modbus_scan_dbg /dev/ttyS7 1 110
 *
 * Tip (save frames to a file):
 *   ./modbus_scan_dbg /dev/ttyS7 1 110 2>frames.log
 */

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <modbus/modbus.h>
#include <unistd.h>     // For usleep
			//
static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s <serial_port> <slave_start> <slave_end>\n"
        "Example: %s /dev/ttyS7 1 110\n",
        prog, prog
    );
}

static int parse_int(const char *s, int *out) {
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') return 0;
    if (v < -2147483648L || v > 2147483647L) return 0;
    *out = (int)v;
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        usage(argv[0]);
        return 2;
    }

    const char *port = argv[1];
    int start_id = 0, end_id = 0;

    if (!parse_int(argv[2], &start_id) || !parse_int(argv[3], &end_id)) {
        fprintf(stderr, "Error: slave_start and slave_end must be integers.\n");
        return 2;
    }

    if (start_id < 1 || start_id > 247 || end_id < 1 || end_id > 247) {
        fprintf(stderr, "Error: slave IDs must be in range 1..247.\n");
        return 2;
    }

    if (start_id > end_id) {
        int tmp = start_id;
        start_id = end_id;
        end_id = tmp;
    }

    // Fixed defaults: 9600 N 8 1
    const int baud = 9600;
    const char parity = 'N';
    const int data_bits = 8;
    const int stop_bits = 1;

    modbus_t *ctx = modbus_new_rtu(port, baud, parity, data_bits, stop_bits);
    if (!ctx) {
        fprintf(stderr, "modbus_new_rtu failed\n");
        return 1;
    }

    // Enable request/response frame dump (prints to stderr)
    modbus_set_debug(ctx, 1);

    // Scan-friendly timeout
    struct timeval resp_to;
    resp_to.tv_sec = 0;
    resp_to.tv_usec = 500000; // 300 ms
    modbus_set_response_timeout(ctx, resp_to.tv_sec, resp_to.tv_usec);

    if (modbus_connect(ctx) == -1) {
        fprintf(stderr, "modbus_connect failed: %s\n", modbus_strerror(errno));
        modbus_free(ctx);
        return 1;
    }

    printf("Scanning %s (9600 N81) slave IDs %d..%d\n", port, start_id, end_id);
    printf("Reading: Holding Registers 01..03 (addresses 0..2), qty=3\n");
    printf("Raw frames are printed by libmodbus to stderr.\n\n");

    int found = 0;

    for (int slave = start_id; slave <= end_id; slave++) {
        fprintf(stderr, "\n===== SLAVE %d =====\n", slave);
	  usleep(50000); 

        // --- FIX 2: Flush the buffer to discard "ghost" data from previous timeouts ---
        modbus_flush(ctx);

        if (modbus_set_slave(ctx, slave) == -1) {
            fprintf(stderr, "Slave %d: set_slave failed: %s\n", slave, modbus_strerror(errno));
            continue;
        }

        uint16_t regs[3] = {0};
        // Regs 01..03 (1-based) => start addr 0, count 3
        int rc = modbus_read_registers(ctx, 0, 3, regs);

        if (rc == 3) {
            printf("Slave %3d: OK  R01=%5u (0x%04X)  R02=%5u (0x%04X)  R03=%5u (0x%04X)\n",
                   slave,
                   regs[0], regs[0],
                   regs[1], regs[1],
                   regs[2], regs[2]);
            found++;
        } else {
            printf("Slave %3d: NO RESPONSE / ERROR (%s)\n", slave, modbus_strerror(errno));
        }
    }

    printf("\nDone. Found %d responding slave(s).\n", found);

    modbus_close(ctx);
    modbus_free(ctx);
    return 0;
}
