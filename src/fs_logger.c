#include "fs_logger.h"
#include "esp_partition.h"
#include "esp_spiffs.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static const char acLogPath[] = "/spiffs/logger.log";

static bool fMounted;

static esp_err_t mount_storage(void)
{
    esp_vfs_spiffs_conf_t cfgStorage = {
        .base_path = "/spiffs",
        .partition_label = "storage",
        .max_files = 4,
        .format_if_mount_failed = false,
    };
    esp_err_t errMount = esp_vfs_spiffs_register(&cfgStorage);
    if (errMount != ESP_FAIL)
        return errMount;

    // Only initialize an erased partition. Preserve data on other mount failures.
    const esp_partition_t *pPartition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, cfgStorage.partition_label);
    if (!pPartition)
        return ESP_ERR_NOT_FOUND;

    uint8_t au8Block[512];
    for (size_t szOffset = 0; szOffset < pPartition->size; szOffset += sizeof(au8Block))
    {
        esp_err_t errRead = esp_partition_read(pPartition, szOffset, au8Block, sizeof(au8Block));
        if (errRead != ESP_OK)
            return errRead;
        for (size_t szIndex = 0; szIndex < sizeof(au8Block); ++szIndex)
            if (au8Block[szIndex] != 0xff)
                return errMount;
    }
    cfgStorage.format_if_mount_failed = true;
    return esp_vfs_spiffs_register(&cfgStorage);
}

esp_err_t fs_logger_init(void)
{
    if (fMounted)
        return ESP_OK;

    esp_err_t errMount = mount_storage();
    fMounted = errMount == ESP_OK;
    return errMount;
}

esp_err_t fs_logger_append(const char *pcMessage)
{
    if (!fMounted)
        return ESP_ERR_INVALID_STATE;
    if (!pcMessage)
        return ESP_ERR_INVALID_ARG;

    FILE *pFile = fopen(acLogPath, "a");
    if (!pFile)
        return ESP_FAIL;

    bool fWritten = fprintf(pFile, "%s\n", pcMessage) >= 0;
    int iCloseResult = fclose(pFile);
    return fWritten && iCloseResult == 0 ? ESP_OK : ESP_FAIL;
}

static FILE *pReader;
static size_t szRemaining;

void fs_logger_end_read(void)
{
    if (pReader)
        fclose(pReader);
    pReader = NULL;
    szRemaining = 0;
}

esp_err_t fs_logger_begin_read(void)
{
    if (!fMounted || pReader)
        return ESP_ERR_INVALID_STATE;

    pReader = fopen(acLogPath, "r");
    if (!pReader)
        return ESP_FAIL;

    struct stat sInfo;
    if (fstat(fileno(pReader), &sInfo) != 0 || sInfo.st_size < 0)
    {
        fs_logger_end_read();
        return ESP_FAIL;
    }
    szRemaining = (size_t)sInfo.st_size;
    return ESP_OK;
}

esp_err_t fs_logger_read_next(void (*pfLine)(const char *pcLine))
{
    if (!pReader || !pfLine)
        return ESP_ERR_INVALID_STATE;
    if (!szRemaining)
        return ESP_ERR_NOT_FOUND;

    char acLine[257];
    size_t szLimit = szRemaining < sizeof(acLine) ? szRemaining + 1 : sizeof(acLine);
    if (!fgets(acLine, (int)szLimit, pReader))
        return ESP_FAIL;
    size_t szLength = strlen(acLine);
    if (!szLength)
        return ESP_FAIL;
    szRemaining -= szLength;
    acLine[strcspn(acLine, "\r\n")] = '\0';
    pfLine(acLine);
    return ESP_OK;
}
