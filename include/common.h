#pragma once

#define ERR_CHECK_RETURN(x) do { if (x != ESP_OK) { return x; } } while(0);