#include "usr_ipc.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int finish_file(FILE *file) {
    int result = 0;
    if (fflush(file) != 0) result = -1;
    if (fclose(file) != 0) result = -1;
    return result;
}

static int write_packet(const char *tmp_path, const char *final_path,
                        const void *packet, size_t packet_size) {
    FILE *file = fopen(tmp_path, "wb");
    if (file == NULL) return -1;

    int result = 0;
    if (fwrite(packet, 1, packet_size, file) != packet_size) result = -1;
    if (finish_file(file) != 0) result = -1;
    if (result != 0) {
        (void)unlink(tmp_path);
        return -1;
    }
    if (rename(tmp_path, final_path) != 0) {
        (void)unlink(tmp_path);
        return -1;
    }
    return 0;
}

int usr_ipc_init(void) {
    if (mkdir(USR_IPC_DIR, 0777) == 0 || errno == EEXIST) return 0;
    return -1;
}

int usr_ipc_write_state(const usr_ipc_state_t *state) {
    if (state == NULL) return -1;
    usr_ipc_state_t copy = *state;
    copy.magic = USR_IPC_MAGIC;
    return write_packet(USR_IPC_STATE_FILE ".tmp", USR_IPC_STATE_FILE,
                        &copy, sizeof(copy));
}

int usr_ipc_read_state(usr_ipc_state_t *state) {
    if (state == NULL) return -1;
    FILE *file = fopen(USR_IPC_STATE_FILE, "rb");
    if (file == NULL) return -1;

    usr_ipc_state_t temp;
    size_t count = fread(&temp, 1, sizeof(temp), file);
    int extra = fgetc(file);
    int read_error = ferror(file);
    int close_result = fclose(file);
    if (count != sizeof(temp) || extra != EOF || read_error || close_result != 0 ||
        temp.magic != USR_IPC_MAGIC) return -1;

    temp.current_file[sizeof(temp.current_file) - 1] = '\0';
    *state = temp;
    return 0;
}

int usr_ipc_send_command(usr_ipc_cmd_t cmd) {
    if (cmd < USR_CMD_START || cmd > USR_CMD_TOGGLE) return -1;
    usr_ipc_command_packet_t packet;
    packet.magic = USR_IPC_MAGIC;
    packet.command = (uint32_t)cmd;
    return write_packet(USR_IPC_CMD_FILE ".tmp", USR_IPC_CMD_FILE,
                        &packet, sizeof(packet));
}

usr_ipc_cmd_t usr_ipc_poll_command(void) {
    FILE *file = fopen(USR_IPC_CMD_FILE, "rb");
    if (file == NULL) return USR_CMD_NONE;

    usr_ipc_command_packet_t packet;
    size_t count = fread(&packet, 1, sizeof(packet), file);
    int extra = fgetc(file);
    int read_error = ferror(file);
    int close_result = fclose(file);
    (void)unlink(USR_IPC_CMD_FILE);

    if (count != sizeof(packet) || extra != EOF || read_error || close_result != 0 ||
        packet.magic != USR_IPC_MAGIC || packet.command < USR_CMD_START ||
        packet.command > USR_CMD_TOGGLE) return USR_CMD_NONE;
    return (usr_ipc_cmd_t)packet.command;
}
