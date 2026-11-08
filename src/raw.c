#include "button.h"

void run_raw(void)
{
    QueueHandle_t queueEdges = init_button(true);
    if (queueEdges == NULL) {
        return;
    }
    uint32_t u32Presses = 0;
    uint64_t u64Edge = 0;
    for (;;) {
        xQueueReceive(queueEdges, &u64Edge, portMAX_DELAY);
        printf("count=%" PRIu32 " edge_us=%" PRIu64 "\n", ++u32Presses, u64Edge);
    }
}
