#include "button.h"

void run_time(void)
{
    QueueHandle_t queueEdges = init_button(true);
    if (queueEdges == NULL) {
        return;
    }
    uint32_t u32Presses = 0;
    uint64_t u64Edge = 0;
    uint64_t u64Previous = 0;
    bool fSeen = false;
    for (;;) {
        xQueueReceive(queueEdges, &u64Edge, portMAX_DELAY);
        const bool fAccept = !fSeen || u64Edge - u64Previous >= u32TimeFilterUs;
        fSeen = true;
        u64Previous = u64Edge;
        if (!fAccept) {
            continue;
        }
        printf("count=%" PRIu32 " edge_us=%" PRIu64 "\n", ++u32Presses, u64Edge);
    }
}
