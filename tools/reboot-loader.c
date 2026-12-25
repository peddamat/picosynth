// Restarts a running board into its USB download mode, so that it can be flashed without the BOOT button.
// BusyBox's reboot cannot pass the "loader" argument to the kernel. Steps: image/README.md.
//
//   arm-linux-gnueabihf-gcc -static -Os -s -o reboot-loader tools/reboot-loader.c
//
// Stop the groovebox and unmount the card first: nothing is shut down here.
#include <linux/reboot.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(void) {
    sync();
    syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_RESTART2, "loader");
    perror("reboot");
    return 1;
}
