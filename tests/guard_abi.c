#include "../include/c_agent_abi.h"
#include <stdio.h>

int main(void) {
    printf("ABI_OK version=%u hdr=%zu limits=%zu\n",
           C_AGENT_ABI_VERSION,
           sizeof(c_agent_frame_hdr_t),
           sizeof(c_agent_limits_t));
    return 0;
}
